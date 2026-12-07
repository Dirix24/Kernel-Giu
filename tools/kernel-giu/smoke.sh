#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail

if (( $# < 2 || $# > 3 )); then
    echo "Usage: $0 {amd64|i386|arm64|riscv64} NEW_OUTPUT_DIR [LINUX_SOURCE]" >&2
    exit 2
fi
mode=${GIU_PROFILE:-smoke}
case "$mode" in
    smoke|stage2|realtime) ;;
    *) echo "Unsupported GIU_PROFILE: $mode" >&2; exit 2 ;;
esac
if [[ $mode != smoke && $1 != amd64 ]]; then
    echo 'The stage2 and realtime laboratory profiles currently require AMD64' >&2
    exit 2
fi
kit=$(cd -- "$(dirname -- "$0")" && pwd)
source_tree=$(realpath -- "${3:-$kit/../..}")
out=$(realpath -m -- "$2")
case "$out/" in "$source_tree/"*) echo 'Use an output directory outside Linux source' >&2; exit 2;; esac
case "$1" in
    amd64) arch=x86; triple=""; target=bzImage; image=arch/x86/boot/bzImage
           qemu=qemu-system-x86_64; machine=q35; console=ttyS0; bus=pci; cpu=max ;;
    i386) arch=x86; triple=i686-linux-gnu-; target=bzImage; image=arch/x86/boot/bzImage
          qemu=qemu-system-x86_64; machine=q35; console=ttyS0; bus=pci; cpu=max ;;
    arm64) arch=arm64; triple=aarch64-linux-gnu-; target=Image; image=arch/arm64/boot/Image
           qemu=qemu-system-aarch64; machine=virt; console=ttyAMA0; bus=device; cpu=cortex-a57 ;;
    riscv64) arch=riscv; triple=riscv64-linux-gnu-; target=Image; image=arch/riscv/boot/Image
             qemu=qemu-system-riscv64; machine=virt; console=ttyS0; bus=device; cpu=rv64 ;;
    *) echo "Unsupported smoke-test architecture: $1" >&2; exit 2 ;;
esac
mkdir -- "$out"
exec > >(tee "$out/run.log") 2>&1
export LC_ALL=C TZ=UTC KBUILD_BUILD_USER=kernel-giu KBUILD_BUILD_HOST=ci KBUILD_BUILD_VERSION=1 LOCALVERSION=
SOURCE_DATE_EPOCH=$(git -C "$source_tree" log -1 --format=%ct v6.18.67)
KBUILD_BUILD_TIMESTAMP=$(date -u -d "@$SOURCE_DATE_EPOCH" '+%Y-%m-%d %H:%M:%S UTC')
export SOURCE_DATE_EPOCH KBUILD_BUILD_TIMESTAMP
compiler=${triple}gcc
printf 'Source commit: %s\n' "$(git -C "$source_tree" rev-parse HEAD)"
"$compiler" --version
"${triple}ld" --version
make --version
bison --version
flex --version
"$qemu" --version

mkdir "$out/build" "$out/module" "$out/root"
cp "$kit/probe.c" "$out/module/"
printf 'obj-m := probe.o\n' > "$out/module/Makefile"
kmake=(make -C "$source_tree" O="$out/build" ARCH="$arch" CROSS_COMPILE="$triple")
profile="$kit/smoke.config"
boot_args="console=$console rdinit=/init loglevel=7 panic=1"
required=(MODULES MODULE_UNLOAD BLK_DEV_INITRD RD_GZIP BINFMT_ELF INET DEVTMPFS PROC_FS VIRTIO_BLK)
if [[ $1 == i386 ]]; then
    sed 's/^CONFIG_64BIT=y$/CONFIG_64BIT=n/' "$profile" > "$out/smoke.config"
    profile="$out/smoke.config"
    required+=(X86_32)
fi
if [[ $arch == riscv ]]; then
    cat "$profile" "$kit/riscv64.config" > "$out/smoke.config"
    profile="$out/smoke.config"
    boot_args="earlycon riscv_isa_fallback $boot_args"
    required+=(SERIAL_OF_PLATFORM FPU)
fi
guest_flags=()
if [[ $mode != smoke ]]; then
    cat "$profile" "$kit/stage2.config" > "$out/smoke.config"
    profile="$out/smoke.config"
    required+=(IIO_GIU_RANGE_SIM HIGH_RES_TIMERS MULTIUSER PSI CGROUP_SCHED CFS_BANDWIDTH)
    guest_flags+=(-DGIU_STAGE2)
fi
if [[ $mode == realtime ]]; then
    cat "$kit/realtime.config" >> "$profile"
    required+=(PREEMPT_RT)
fi
"${kmake[@]}" KCONFIG_ALLCONFIG="$profile" allnoconfig
for symbol in "${required[@]}"; do
    if ! grep -qx "CONFIG_$symbol=y" "$out/build/.config"; then
        echo "Smoke profile requires CONFIG_$symbol=y" >&2
        exit 1
    fi
done
"${kmake[@]}" -j"${JOBS:-$(nproc)}" "$target" modules
"${kmake[@]}" -j"${JOBS:-$(nproc)}" M="$out/module" modules
"$compiler" -static -O2 -Wall -Wextra -Werror "${guest_flags[@]}" "$kit/guest.c" -o "$out/root/init"
cp "$out/module/probe.ko" "$out/root/"
mkdir "$out/root/proc" "$out/root/dev"
if [[ $mode != smoke ]]; then
    mkdir "$out/root/sys" "$out/root/cgroup"
    for program in robot latency adaptive; do
        "$compiler" -static -O2 -Wall -Wextra -Werror "$kit/robot/$program.c" -o "$out/root/$program"
    done
    cp "$kit/models/range-linear.txt" "$out/root/"
    printf 'GIU_LINEAR_V1\ninvalid\n0\n' > "$out/root/invalid-model.txt"
fi
find "$out/root" -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
(cd "$out/root" && find . -print0 | sort -z |
    cpio --null -o --format=newc --reproducible --owner=0:0) | gzip -n > "$out/initramfs.cpio.gz"
truncate -s 1M "$out/test.raw"
printf GIU-DISK | dd of="$out/test.raw" conv=notrunc status=none
cp "$out/build/$image" "$out/$target"
cp "$out/build/.config" "$out/kernel.config"
(cd "$out" && sha256sum "$target" initramfs.cpio.gz kernel.config > SHA256SUMS)
# Set QEMU firmware/data options with a launcher in PATH if locally unpacked.
timeout --kill-after=5s 120s "$qemu" -machine "$machine,accel=tcg" -cpu "$cpu" \
    -smp 2 -m 256M -display none -monitor none -serial stdio -no-reboot -nic none \
    -kernel "$out/$target" -initrd "$out/initramfs.cpio.gz" \
    -append "$boot_args" \
    -drive "if=none,id=test,file=$out/test.raw,format=raw,readonly=on" \
    -device "virtio-blk-$bus,drive=test" | tee "$out/serial.log"
grep -q 'GIU SYSTEM .* cpus=2 memory=' "$out/serial.log"
grep -q '^GIU STORAGE virtio sentinel verified' "$out/serial.log"
grep -q '^GIU NETWORK UDP loopback verified' "$out/serial.log"
grep -q 'GIU MODULE loaded' "$out/serial.log"
grep -q 'GIU MODULE unloaded' "$out/serial.log"
if [[ $mode != smoke ]]; then
    grep -q '^GIU ROBOT PASS' "$out/serial.log"
    grep -q '^GIU LATENCY PASS' "$out/serial.log"
    grep -q '^GIU ADAPTIVE PASS' "$out/serial.log"
fi
grep -q '^GIU PASS' "$out/serial.log"
grep -q 'Power down' "$out/serial.log"
if grep -Eq 'GIU FAIL|Kernel panic' "$out/serial.log"; then
    exit 1
fi
