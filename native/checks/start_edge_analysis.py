"""Compare separator rounding with Start motion in an offline 96 DPI sample.

Usage: python start_edge_analysis.py clip.raw clip-section.csv > errors.csv

Pass the 352 x 48 BGRA strip (.raw) and matching geometry CSV. Each CSV row
contains sec,direct,logo,divider,...,valid where direct is the glass edge,
logo the first blue column and divider the peak column. Use a clip with
mostly settled frames so its median gaps provide the resting reference.
"""
import csv
from pathlib import Path
from statistics import median
import sys


def center(values, first, noise):
    background = sum(values[:2] + values[-2:]) / 4
    weights = [max(0, v - background - noise) for v in values]
    if not sum(weights):
        raise ValueError("No measurable contrast")
    return first + sum(i * w for i, w in enumerate(weights)) / sum(weights)


def measure(frame, logo, divider):
    def profile(left, right, channels):
        if not 0 <= left < right <= 352:
            raise ValueError("Feature outside the strip")
        return [sum(channels(frame, (y * 352 + x) * 4) for y in range(18, 30)) / 12
                for x in range(left, right)]

    blue = profile(logo - 3, logo + 26, lambda p, i: p[i] - p[i + 2])
    light = profile(divider - 3, divider + 4, lambda p, i: sum(p[i:i + 3]) / 3)
    return center(blue, logo - 3, 2), center(light, divider - 3, 1)


def analyze(raw, geometry):
    rows = []
    size = 352 * 48 * 4
    with raw.open("rb") as strip, geometry.open(encoding="utf-8-sig") as table:
        for row in csv.reader(line for line in table if not line.startswith("#")):
            frame = strip.read(size)
            if len(frame) != size or float(row[-1]) != 1:
                raise ValueError(f"Missing or invalid frame {len(rows)}")
            time, edge, logo, peak = map(float, row[:4])
            icon, line = measure(frame, int(logo), int(peak))
            rows.append((time, peak - edge, icon - edge, line - edge))
        if not rows or strip.read(1):
            raise ValueError("Empty clip or unmatched capture lengths")
    peak0, icon0, line0 = (median(r[i] for r in rows) for i in range(1, 4))
    for time, peak, icon, line in rows:
        yield time, peak - peak0, icon - icon0, line - line0


if __name__ == "__main__":
    raw, geometry = map(Path, sys.argv[1:])
    output = csv.writer(sys.stdout, lineterminator="\n")
    output.writerow(["seconds", "peak_error", "icon_error", "divider_error"])
    for row in analyze(raw, geometry):
        output.writerow([round(x, 5) for x in row])
