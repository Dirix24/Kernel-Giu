#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only

import argparse
from contextlib import contextmanager, ExitStack
import gzip
import os
import select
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


def receive(channel, expected, timeout=15):
    receiver, _, log = channel
    received = read_frame(receiver, timeout)
    log.write(f"guest -> relay {received!r}\n")
    if received != expected:
        raise RuntimeError(f"UART response {received!r}, expected {expected!r}")
    return received


def send(channel, command):
    _, sender, log = channel
    log.write(f"relay -> guest {command!r}\n")
    sender.write(command)


@contextmanager
def guest(kernel, output, node=None):
    """Start an AMD64 guest and expose its second UART through named pipes."""
    kit = Path(__file__).resolve().parent
    output.mkdir()
    with tempfile.TemporaryDirectory(prefix="giu-uart-") as directory:
        temp = Path(directory)
        root = temp / "root"
        root.mkdir()
        (root / "dev").mkdir()
        flags = [f'-DGIU_NODE="{node}"'] if node else []
        subprocess.run(["gcc", "-static", "-O2", "-Wall", "-Wextra", "-Werror",
                        *flags, kit / "uart-demo.c", "-o", root / "init"], check=True)
        archive = subprocess.run(["cpio", "-o", "-H", "newc", "--owner=0:0"],
                                 cwd=root, input=b".\ndev\ninit\n",
                                 stdout=subprocess.PIPE, check=True).stdout
        initrd = output.resolve() / "uart-initramfs.cpio.gz"
        with initrd.open("wb") as target, gzip.GzipFile(
            filename="", fileobj=target, mode="wb", mtime=0
        ) as compressed:
            compressed.write(archive)
        uart = temp / "serial"
        os.mkfifo(f"{uart}.in", mode=0o600)
        os.mkfifo(f"{uart}.out", mode=0o600)
        serial = output / "serial.log"
        command = [
            "qemu-system-x86_64", "-machine", "q35,accel=tcg", "-cpu", "max",
            "-smp", "2", "-m", "256M", "-display", "none", "-monitor", "none",
            "-serial", "stdio", "-serial", f"pipe:{uart}",
            "-no-reboot", "-nic", "none", "-kernel", str(kernel.resolve()),
            "-initrd", str(initrd), "-append", "console=ttyS0 rdinit=/init panic=1",
        ]
        # Open FIFOs before launch so early guest output has a reader.
        with ExitStack() as stack:
            receiver = stack.enter_context(open(f"{uart}.out", "r+b", buffering=0))
            sender = stack.enter_context(open(f"{uart}.in", "r+b", buffering=0))
            console = stack.enter_context(serial.open("wb"))
            log = stack.enter_context((output / "uart.log").open("w"))
            vm = stack.enter_context(subprocess.Popen(command, stdout=console,
                                                       stderr=subprocess.STDOUT))
            try:
                yield receiver, sender, log
                if vm.wait(timeout=15):
                    raise RuntimeError(f"QEMU exited with an error. See {serial}")
            finally:
                if vm.poll() is None:
                    vm.kill()
        content = serial.read_text(errors="replace")
        if "GIU UART PASS" not in content or "Power down" not in content:
            raise RuntimeError(f"UART guest did not power off successfully. See {serial}")


def check_loss(channels):
    for frame, expected in (
        (b"ACTUATOR 200\n", b"REJECT 0\n"),
        (b"ACTUATOR " + b"9" * 40 + b"\n", b"REJECT 0\n"),
        (b"ACTUATOR 65\n", b"APPLIED 65\n"),
    ):
        for channel in channels:
            send(channel, frame)
        for channel in channels:
            receive(channel, expected)
    for channel in channels:
        receive(channel, b"STOP 0\n")


def relay_pair(kernel, output):
    output.mkdir()
    with guest(kernel, output / "alpha", "alpha") as alpha, \
         guest(kernel, output / "beta", "beta") as beta:
        receive(alpha, b"SENSOR alpha 42\n", 120)
        receive(beta, b"SENSOR beta 42\n", 120)
        check_loss((alpha, beta))
        send(alpha, b"SAMPLE\n")
        send(beta, b"SAMPLE\n")
        first = receive(alpha, b"SENSOR alpha 42\n")
        second = receive(beta, b"SENSOR beta 42\n")
        for channel, peer in ((alpha, second), (beta, first)):
            reading = int(peer.split()[2])
            command = (reading // 10) * 10
            channel[2].write(f"validated peer observation {peer!r}\n")
            send(channel, f"ACTUATOR {command}\n".encode())
        for channel in (alpha, beta):
            receive(channel, b"APPLIED 40\n")
    print("GIU UART PAIR PASS")


def main():
    parser = argparse.ArgumentParser(description="Exercise the emulated AMD64 UART")
    parser.add_argument("kernel", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--pair", action="store_true", help="relay observations between two guests")
    args = parser.parse_args()
    if args.pair:
        relay_pair(args.kernel, args.output)
        return
    with guest(args.kernel, args.output) as channel:
        receive(channel, b"SENSOR 42\n", 120)
        check_loss((channel,))
        send(channel, b"ACTUATOR 40\n")
        receive(channel, b"APPLIED 40\n")


if __name__ == "__main__":
    main()
