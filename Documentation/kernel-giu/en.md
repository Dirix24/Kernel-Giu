# Kernel-Giu development

## Upstream and verification

Linux 6.18.67 was released on 6 December 2026. Linux 6.18 was the newest maintained LTS generation at selection time, with projected end of life in December 2028. It provides a recent driver and interface baseline and PREEMPT_RT where supported. [Active Linux releases](https://www.kernel.org/category/releases.html)

- Official `upstream` remote: `https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git`.
- Signed annotated tag `v6.18.67`: `3d3634ad614a2264fa413e9b361fc997164a3a19`.
- Upstream commit: `18432203ad73e7a43af5a25973d8c8f0746a8121`.
- Upstream tree: `e54dfec17cac3f50213b82f6fffecdaa90c75cc6`.
- Greg Kroah-Hartman's key fingerprint `647F28654894E3BD457199BE38DBBDC86092693E` was retrieved over kernel.org WKD and matched against the official published fingerprint. `git verify-tag --raw v6.18.67` returned `VALIDSIG` for that fingerprint. `git fsck --full --strict` validated the downloaded objects.
- The initial fetch was shallow at depth 1. It retains the authentic commit, full source tree, original tag and authorship. Restore earlier history with `git fetch --unshallow upstream`. On a complete clone, use `git fetch upstream`. [Official signature instructions](https://www.kernel.org/signature.html)

Consult `COPYING`, `LICENSES/` and file-level SPDX identifiers for licensing.

## Build and boot the smoke profile

Use a Linux development VM or AMD64 container with GCC, binutils, Make, BC, Flex, Bison, CPIO, gzip and the development files for libc, libelf and OpenSSL. On Debian or Ubuntu, use the development machine's package manager.

```bash
sudo apt-get install build-essential bc bison flex cpio gzip libelf-dev libssl-dev qemu-system-x86
tools/kernel-giu/smoke.sh amd64 ../test-amd64
(cd ../test-amd64 && sha256sum -c SHA256SUMS)
```

For ARM64 add `gcc-aarch64-linux-gnu libc6-dev-arm64-cross qemu-system-arm` and run `tools/kernel-giu/smoke.sh arm64 ../test-arm64`. For 64-bit RISC-V add `gcc-riscv64-linux-gnu libc6-dev-riscv64-cross` and the package providing `qemu-system-riscv64` for your distribution release. Run `tools/kernel-giu/smoke.sh riscv64 ../test-riscv64`.

Use a fresh output directory and set `JOBS` to suit your host. QEMU TCG starts two virtual CPUs and 256 MiB nominal RAM. Its guest reads the sentinel from a generated read-only 1 MiB VirtIO test disk, sends and receives UDP on loopback, loads and unloads an out-of-tree module, and powers off. The test checks the serial markers and host QEMU exit. It records source SHA, tool versions, configuration, logs and SHA256 hashes. Compare hashes only when inputs and tool versions match.

For the upstream comparison, pass a separate Linux checkout of `v6.18.67` as the third script argument and provide a new output directory. Compare `kernel.config`, the kernel image, and the `GIU SYSTEM` serial output under the same test profile.

[GitHub Actions](https://github.com/Dirix24/Kernel-Giu/actions) defines the build and smoke matrix. See the delivery report for observed results. Other upstream architectures under `arch/` retain their source and are untested. Physical validation remains pending for the matrix architectures.

## Local validation

| Architecture | Build | QEMU TCG and functional checks |
| --- | --- | --- |
| AMD64 | GCC 14.2.0 | Passed, including the UART demonstration |
| ARM64 | Cross GCC 14.2.0 | Passed |
| 64-bit RISC-V | Cross GCC 14.2.0 | Passed after profile fixes |

QEMU 10.0.13 ran `/init` on all three architectures. Each guest reported two vCPUs and available memory, verified a VirtIO read and UDP loopback, loaded and unloaded the module and powered off. An independent build from the pristine Linux AMD64 tree produced byte-identical kernel, initramfs and configuration files and passed the same functional checks.

**Resolved issues.** The first AMD64 configuration omitted VirtIO's `BLK_DEV` prerequisite. RISC-V needed `SERIAL_OF_PLATFORM` for the QEMU console and `FPU` for the static libc's LP64D ABI. QEMU 8.2 uses the legacy `riscv,isa` Device Tree property and requires the `riscv_isa_fallback` boot parameter in the test. Logs cover the failed attempts and the fixes. The minimum profile targets test VMs, with diagnostics and module policy suited to that setting. Use an appropriate security profile for deployments.

## AMD64 UART demonstration

```bash
python3 tools/kernel-giu/uart-demo.py ../test-amd64/bzImage ../test-uart
```

QEMU emulates a second 16550 UART exposed to the guest as `/dev/ttyS1`. A userspace program sends the simulated reading `SENSOR 42` over UART, and a host-side verifier acts as the controller. The virtual actuator starts at 0. An out-of-range command and an oversized command must each receive `REJECT 0`. The valid command must receive `APPLIED 65`. Inspect `uart.log` and `serial.log`. Frames are newline-delimited ASCII. Invalid frames preserve the previous setting. The host verifier bounds the runtime for this isolated guest protocol. Physical safety, authentication and critical stops require separate validation.

## Start contributing

1. Learn userspace C, Git and shell. Practice pointer lifetimes, binary representations, system call errors and concurrency. Reproduce the QEMU boot from a clean output directory.
2. Read `Documentation/kbuild/` for Kconfig, Makefiles and cross compilation. Make one change on a temporary branch from `develop`, describe its dependencies and attach before-and-after evidence. Keep `main` for verified integration.
3. Study the driver model in `Documentation/driver-api/` and the bindings in `Documentation/devicetree/bindings/`. Use the subsystem APIs and account for lifetimes, locking, atomic context, input validation and error paths. Learn GDB with QEMU, ftrace and Linux self-tests. Check `Documentation/rust/` for architecture, toolchain and subsystem abstraction requirements.
4. Learn voltage, current, common ground, logic levels, pull-up resistors, protection and how to read datasheets. Start with a documented low-voltage input on a breadboard. Check the exact model's pinout and electrical limits first.
5. On Raspberry Pi, identify the board, device tree and external lab boot method. Take an initial reading using `libgpiod` or I²C. Treat Arduino or ESP32 as a microcontroller with separate firmware. Start with UART, bounded messages and timeouts. For FPGA, simulate the HDL, validate clocks and resets and test a small register map before writing a driver.
6. Read `Documentation/process/submitting-patches.rst`. Keep changes small, record their rationale and regression tests, and submit a PR against `develop`. Integrate into `main` after review and passing checks. Use `MAINTAINERS` and `git format-patch` for changes that should go upstream.

## Security and recovery

Report suspected vulnerabilities through a private channel agreed with the maintainer. See `Documentation/process/security-bugs.rst` for upstream Linux issues. Include the revision, configuration, impact and minimal evidence. Keep known-good guest images and the complete failing serial log. Test board-specific recovery separately before using custom builds on physical devices. Keep private keys and private hardware data outside Git. Test module policy, verified updates and rollback on a disposable guest first.

## Roadmap and acceptance tests

| Area | Next measurable test |
| --- | --- |
| Giu Core | Rebuild in a recorded environment, compare with upstream and retain per-architecture logs and hashes. |
| Giu Electronics | Exchange data over an existing Linux UAPI on an emulated bus. Record the device, wiring and observed failures before testing physical GPIO, I²C, SPI, UART, CAN and USB. |
| Giu Robotics | Publish readings and commands through ROS 2 in userspace and test link loss and out-of-range commands. |
| Giu RealTime | Compare PREEMPT_RT and the regular profile at equivalent load. Measure percentile and maximum latency with `cyclictest` on specified hardware. |
| Giu AI | Run inference in userspace, measure runtime, memory and accelerator errors where available, and validate outputs at the controller boundary. |
| Giu Adaptive | Compare PSI and cgroups v2 policy with a fixed policy under a repeatable CPU, memory and I/O workload. |
| Giu Secure | Verify module restrictions, isolation, updates and rollback on a disposable guest. |
| Giu Recovery | Inject a controlled QEMU failure, capture traces and confirm a return to the last known-good image. |
| Giu Distributed | Connect two guests with repeatable timeout, retry and disconnection tests. |
| Giu Lite / Energy | Measure footprint and memory under a fixed load. Measure energy per task when suitable instruments are available. |
| Giu Resilient / Compute / Interactive | Measure recovery, throughput and interactive latency against defined loads and budgets. |

Kernel drivers, userspace middleware and microcontroller firmware develop at separate layers. Physical critical stops require hardware and firmware independent of inference. Start the first original kernel change with a measured gap in an existing Linux interface, an isolated branch and explicit regression criteria.
