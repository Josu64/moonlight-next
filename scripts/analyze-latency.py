"""Summarize manually scored frames from a fixed-rate high-speed recording."""

import argparse
from collections import defaultdict
import csv
import math
from pathlib import Path
from statistics import median


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("samples", type=Path, help="CSV columns: backend,press_frame,flash_frame")
    parser.add_argument("--camera-fps", required=True, type=float, help="Capture rate of the recording")
    args = parser.parse_args()
    if not math.isfinite(args.camera_fps) or args.camera_fps <= 0:
        parser.error("camera FPS must be positive and finite")

    frame_ms = 1000 / args.camera_fps
    latencies = defaultdict(list)
    with args.samples.open(newline="", encoding="utf-8-sig") as source:
        rows = csv.DictReader(source)
        if rows.fieldnames != ["backend", "press_frame", "flash_frame"]:
            parser.error("expected CSV columns backend,press_frame,flash_frame")
        for row in rows:
            backend = row["backend"].strip() if row["backend"] else ""
            if not backend or None in row:
                parser.error(f"line {rows.line_num} needs one backend and two frame indices")
            try:
                press = int(row["press_frame"])
                flash = int(row["flash_frame"])
            except (TypeError, ValueError):
                parser.error(f"line {rows.line_num} has an invalid frame index")
            if press < 0 or flash < press:
                parser.error(f"line {rows.line_num} has a flash before the press or a negative frame index")
            latencies[backend].append((flash - press) * frame_ms)

    if not latencies:
        parser.error("no trials found")
    print(f"Camera frame period {frame_ms:.2f} ms at {args.camera_fps:g} FPS")
    for backend, values in latencies.items():
        values.sort()
        p95 = values[math.ceil(0.95 * len(values)) - 1]
        print(f"{backend:8} n={len(values):3} median={median(values):6.2f} ms  "
              f"p95={p95:6.2f} ms  min={values[0]:6.2f} ms  max={values[-1]:6.2f} ms")


if __name__ == "__main__":
    main()
