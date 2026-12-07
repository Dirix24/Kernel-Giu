#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Fit an ordinary least-squares speed predictor to synthetic examples."""
from fractions import Fraction

SAMPLES = ((1000, 20), (2000, 40), (3000, 60), (4000, 80))
x_mean = Fraction(sum(x for x, _ in SAMPLES), len(SAMPLES))
y_mean = Fraction(sum(y for _, y in SAMPLES), len(SAMPLES))
slope = (sum((x - x_mean) * (y - y_mean) for x, y in SAMPLES)
         / sum((x - x_mean) ** 2 for x, _ in SAMPLES))
offset = y_mean - slope * x_mean
assert (slope * 1000).denominator == offset.denominator == 1
print(f"GIU_LINEAR_V1\n{int(slope * 1000)}\n{int(offset)}")
