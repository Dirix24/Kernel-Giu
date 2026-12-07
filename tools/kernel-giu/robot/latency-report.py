#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Extract comparable wake-up observations from Kernel-Giu serial logs."""
import argparse
import csv
import re
import sys
from pathlib import Path

FIELDS = ("policy", "load", "samples", "period_ns", "min_ns",
          "p50_ns", "p99_ns", "max_ns")
RECORD = re.compile(
    r"GIU LATENCY policy=(OTHER|FIFO) load=([01]) samples=(\d+) period_ns=(\d+) "
    r"min_ns=(\d+) p50_ns=(\d+) p99_ns=(\d+) max_ns=(\d+)"
)


def read_results(path):
    rows = {}
    finished = False
    with path.open(encoding="utf-8", errors="replace") as stream:
        for line in stream:
            line = line.rstrip()
            if "Kernel panic" in line or "GIU FAIL" in line:
                raise ValueError(f"{path}: guest failure: {line}")
            if line == "GIU LATENCY PASS":
                finished = True
            match = RECORD.fullmatch(line)
            if match:
                fields = match.groups()
                key = fields[:2]
                if key in rows or list(map(int, fields[4:])) != sorted(map(int, fields[4:])):
                    raise ValueError(f"{path}: duplicate or inconsistent observation")
                rows[key] = fields
    expected = {(policy, load) for policy in ("OTHER", "FIFO") for load in ("0", "1")}
    if not finished or rows.keys() != expected:
        raise ValueError(f"{path}: missing completed observations")
    return [rows[key] for key in sorted(rows)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", nargs="+", type=Path)
    args = parser.parse_args()
    try:
        results = [(str(path), read_results(path)) for path in args.log]
        methods = {row[2:4] for _, rows in results for row in rows}
        if len(methods) != 1:
            raise ValueError("the logs use different sample counts or periods")
    except (OSError, ValueError) as error:
        parser.error(str(error))
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(("log", *FIELDS))
    for label, rows in results:
        writer.writerows((label, *row) for row in rows)


if __name__ == "__main__":
    main()
