# Kernel-Giu stage two

## IIO range simulator

A robot controller needs to distinguish fresh readings, startup without data, and an unavailable sensor. Upstream's IIO dummy driver demonstrates channels, buffers and events. This experiment provides an injectable range reading that expires so the controller can exercise these faults through Linux's existing IIO interface. [IIO core API](https://docs.kernel.org/driver-api/iio/core.html)

Enable `CONFIG_IIO_GIU_RANGE_SIM` in a disposable guest. Find the device named `giu-range-sim`. The demo profile has one IIO device. Write 20–4000 mm to the owner-writable `in_distance_inject_mm`, then read `in_distance_raw` and `in_distance_scale` (0.001 m per count). Reads return `ENODATA` before the first sample and `ETIMEDOUT` after one second of boot time. Rejected writes preserve the sample and its expiry. A mutex serializes access. The legacy smoke profile leaves the driver disabled.

Acceptance covers bounds, malformed text, embedded NUL, unchanged data after rejected writes, expiry and recovery, plus the default smoke checks with the driver disabled.

## Robot and latency

Run `GIU_PROFILE=stage2 tools/kernel-giu/smoke.sh amd64 ../giu-robot`. The guest loads a GPL-2.0-only least-squares model fitted to four synthetic samples declared in `models/train.py`. Its worker runs as UID/GID 65534 with a 16 MiB address-space limit, one CPU second and a 500 ms IPC deadline. The worker verifies that it cannot inject values. The controller admits a proposal only with a fresh sample, range of at least 300 mm and command within 0–80. Tests cover a malformed model, obstacle, missing readings and recovery. The logged inference interval measures the prediction operation and peak RSS covers the worker process.

Run `python3 tools/kernel-giu/uart-demo.py ../giu-robot/bzImage ../giu-pair --pair` for two QEMU guests. The host checks node names on the assigned UARTs, withholds traffic, checks both stops, requests fresh observations, and relays a command derived from each peer reading. This lab link uses newline-delimited ASCII.

The UART test exercises a one-second interruption, stop and resumed control. The synthetic vision check runs on the host. It recognizes a 3×3 bright marker in 16×16 binary PGM frames, ignores isolated noise and rejects a truncated input. Its observations can inform a future controller connection. Voice recognition and external acceleration are pending.

`GIU_PROFILE=realtime` enables PREEMPT_RT. Both profiles record 256 periodic 1 ms wake-ups pinned to guest CPU 0 under `SCHED_OTHER` and `SCHED_FIFO`, with and without a workload cycling through 16 MiB. Logs provide minimum, median, 99th percentile and maximum. Repeat with the same host, QEMU version and load to interpret results. Hardware latency and safety require their own measurements. [Linux real-time documentation](https://docs.kernel.org/core-api/real-time/index.html)

The Adaptive test mounts cgroups v2 inside the guest and observes its CPU PSI total for two workers pinned to one vCPU. It measures 400 ms with an unlimited fixed quota. At 10 ms or more of CPU waiting, it applies a 20 ms quota per 100 ms period and measures again. Logs contain pressure and CPU time. The check requires a quota change and lower group CPU usage. Latency, memory, I/O and energy improvements require separate measurements.

## Architecture and future work

AMD64, ARM64 and 64-bit RISC-V have baseline functional tests. CI also checks cross-built i386. The Linux tree retains Alpha, ARC, ARM, ARM64, C-SKY, Hexagon, LoongArch, m68k, MicroBlaze, MIPS, Nios II, OpenRISC, PA-RISC, PowerPC, RISC-V, s390, SuperH, SPARC, UML, x86 and Xtensa. ARM32, RV32 and the other families await build and boot measurements. Physical validation remains pending for all.

- Start with userspace C, Python, Git and disposable QEMU guests. Learn Kconfig and cross-compilation through `Documentation/kbuild/`. Use GDB and ftrace in the guest. Consult `Documentation/rust/` before using Rust in a supported subsystem.
- Apply `Documentation/driver-api/` to one documented low-voltage device. Raspberry Pi can run Linux on supported boards. Arduino, ESP32 and STM32 run separate firmware. Begin with GPIO, I²C or bounded UART messages. Extend to SPI, CAN, USB, PWM and interrupts only as test hardware becomes available. Simulate FPGA before mapping registers. Use V4L2 for cameras, and supply independent hardware and firmware critical stops before connecting motors.
- Extend the cgroups v2 and PSI comparison to repeatable memory and I/O loads. Extend the two-guest UART relay with an authenticated userspace network protocol and measure restarts and retransmissions.
- Validate module signing, verified boot and rollback in QEMU using disposable keys. Keep known-good builds and complete serial logs. Define a repeatable metric before preparing Lite, Energy, Resilient, Compute or Interactive profiles.
- Add a userspace backend for GPU/NPU inference or ROS 2 middleware when it can be tested independently. Keep model outputs subject to the same controller validation.
