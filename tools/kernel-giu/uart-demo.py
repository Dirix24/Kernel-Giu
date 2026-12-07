#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only

import argparse
import gzip
import os
import select
import shutil
import subprocess
import tempfile
import time
from pathlib import Path


def read_frame(receiver, timeout):
    deadline = time.monotonic() + timeout
    frame = bytearray()
    while len(frame) < 64 and not frame.endswith(b"\n"):
        remaining = max(0, deadline - time.monotonic())
        if not select.select([receiver], [], [], remaining)[0]:
            raise TimeoutError("UART response timed out")
        frame.extend(receiver.read(1))
    return bytes(frame)


def exchange(path, log):
    # Opening both ends avoids FIFO rendezvous before QEMU initializes.
    with open(f"{path}.out", "r+b", buffering=0) as receiver, open(
        f"{path}.in", "r+b", buffering=0
    ) as sender:
        for command, expected in (
            (None, b"SENSOR 42\n"),
            (b"ACTUATOR 200\n", b"REJECT 0\n"),
            (b"ACTUATOR " + b"9" * 40 + b"\n", b"REJECT 0\n"),
            (b"ACTUATOR 65\n", b"APPLIED 65\n"),
            (None, b"STOP 0\n"),
            (b"ACTUATOR 40\n", b"APPLIED 40\n"),
        ):
            if command:
                log.write(f"host -> guest {command!r}\n")
                sender.write(command)
            received = read_frame(receiver, 120 if expected.startswith(b"SENSOR") else 15)
            log.write(f"guest -> host {received!r}\n")
            if received != expected:
                raise RuntimeError(f"UART response {received!r}, expected {expected!r}")


def main():
    parser = argparse.ArgumentParser(description="Exercise the emulated AMD64 UART")
    parser.add_argument("kernel", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir()
    kit = Path(__file__).resolve().parent

    with tempfile.TemporaryDirectory(prefix="giu-uart-") as directory:
        temp = Path(directory)
        root = temp / "root"
        root.mkdir()
        (root / "dev").mkdir()
        subprocess.run(["gcc", "-static", "-O2", "-Wall", "-Wextra", "-Werror",
                        kit / "uart-demo.c", "-o", root / "init"], check=True)
        archive = subprocess.run(["cpio", "-o", "-H", "newc", "--owner=0:0"],
                                 cwd=root, input=b".\ndev\ninit\n",
                                 stdout=subprocess.PIPE, check=True).stdout
        initrd = args.output.resolve() / "uart-initramfs.cpio.gz"
        with initrd.open("wb") as target, gzip.GzipFile(
            filename="", fileobj=target, mode="wb", mtime=0
        ) as compressed:
            compressed.write(archive)
        uart = temp / "serial"
        os.mkfifo(f"{uart}.in", mode=0o600)
        os.mkfifo(f"{uart}.out", mode=0o600)
        serial = args.output / "serial.log"
        with serial.open("wb") as console, (args.output / "uart.log").open("w") as log:
            command = [
                "qemu-system-x86_64", "-machine", "q35,accel=tcg", "-cpu", "max",
                "-smp", "2", "-m", "256M", "-display", "none", "-monitor", "none",
                "-serial", "stdio", "-serial", f"pipe:{uart}",
                "-no-reboot", "-nic", "none", "-kernel", str(args.kernel.resolve()),
                "-initrd", str(initrd), "-append", "console=ttyS0 rdinit=/init panic=1",
            ]
            if shutil.which(command[0]) is None:
                raise RuntimeError("qemu-system-x86_64 is required")
            with subprocess.Popen(command, stdout=console, stderr=subprocess.STDOUT) as vm:
                try:
                    exchange(uart, log)
                    if vm.wait(timeout=15):
                        raise RuntimeError("QEMU exited with an error")
                finally:
                    if vm.poll() is None:
                        vm.kill()
        output = serial.read_text(errors="replace")
        if "GIU UART PASS" not in output or "Power down" not in output:
            raise RuntimeError(f"UART test did not power off successfully. See {serial}")


if __name__ == "__main__":
    main()
