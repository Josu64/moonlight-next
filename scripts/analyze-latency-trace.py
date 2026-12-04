#!/usr/bin/env python3
"""Summarize matched input and video records from one Cedar trace session."""

import argparse
from bisect import bisect_right
from collections import defaultdict
import csv
import json
import math
from pathlib import Path
from statistics import median


def read_trace(path):
    inputs = []
    matched_trials = set()
    first_present = {}
    button_watches = defaultdict(list)
    spans = []
    sessions = 0
    with path.open(errors="replace") as source:
        for line in source:
            if line.startswith("Latency trace:"):
                sessions += 1
                continue
            if line.startswith("Latency SDL "):
                kind, payload = line[len("Latency SDL "):].strip().split(": ", 1)
                fields = dict(field.split("=", 1) for field in payload.split())
                if kind == "button":
                    key = tuple(int(fields[name]) for name in ("instance", "ticks", "button"))
                    button_watches[key].append(int(fields["watch_us"]))
                elif kind == "loop":
                    spans.append((int(fields["begin_us"]), int(fields["end_us"]), fields["stage"]))
                elif kind == "summary" and (int(fields["lost_buttons"]) or int(fields["lost_spans"])):
                    raise ValueError("SDL trace overflowed; repeat with a shorter session")
                continue
            for kind in ("input", "match", "frame"):
                prefix = f"Latency {kind}: "
                if line.startswith(prefix):
                    fields = dict(field.split("=", 1) for field in line[len(prefix):].split())
                    event = {name: int(value) for name, value in fields.items()}
                    if kind == "input" and event["status"] == 0:
                        inputs.append(event)
                    elif kind == "match":
                        matched_trials.add(event["trial"])
                    elif kind == "frame":
                        first_present.setdefault(event["trial"], event)
                    break
    if sessions != 1:
        raise ValueError(f"expected one enabled trace session, found {sessions}")
    if any(begin >= end for begin, end, _ in spans) or any(
        current[0] < previous[1] for previous, current in zip(spans, spans[1:])
    ):
        raise ValueError("SDL loop spans are out of order or overlap")
    return inputs, matched_trials, first_present, button_watches, spans


def input_loop_metrics(event, button_watches, spans, span_ends):
    kernel, dispatch = event["kernel_us"], event["dispatch_us"]
    key = (event.get("sdl_instance"), event.get("sdl_ticks"), event["sdl_button"])
    candidates = [time for time in button_watches.get(key, ()) if 0 < kernel <= time <= dispatch]
    watch = candidates[0] if len(candidates) == 1 else None
    metrics = {
        "kernel_to_sdl_watch_ms": (watch - kernel) / 1000 if watch else None,
        "sdl_watch_to_dispatch_ms": (dispatch - watch) / 1000 if watch else None,
    }
    stages = ("wait", "upload", "copy", "present")
    overlap = None
    if spans and 0 < spans[0][0] <= kernel <= dispatch <= span_ends[-1]:
        overlap = dict.fromkeys(stages, 0)
        for index in range(bisect_right(span_ends, kernel), len(spans)):
            begin, end, stage = spans[index]
            if begin >= dispatch:
                break
            overlap[stage] += min(end, dispatch) - max(begin, kernel)
    metrics.update({f"input_overlap_{stage}_ms": overlap[stage] / 1000 if overlap is not None else None
                    for stage in stages})
    metrics["input_overlap_other_ms"] = (dispatch - kernel - sum(overlap.values())) / 1000 if overlap is not None else None
    return metrics


def read_windows_capture(path):
    with path.open(newline="", encoding="utf-8-sig") as source:
        records = list(csv.DictReader(source))
    edges = {record["edge_index"]: record for record in records
             if record["event"] in ("xinput_a_rising", "xinput_b_rising")}
    trials = {}
    for record in records:
        if record["event"] != "wgc_marker" or not record["edge_index"]:
            continue
        trial = int(record["trial_id"])
        edge = edges[record["edge_index"]]
        frequency = int(edge["qpc_hz"])
        tick = int(edge["qpc_ticks"])
        previous_up = int(edge["previous_up_qpc"]) if edge["previous_up_qpc"] else None
        callback = int(record["wgc_callback_qpc"])
        source = record["edge_to_source_ms"]
        input_to_source = float(source) if source else None
        if trial in trials or frequency <= 0 or (input_to_source is not None and not math.isfinite(input_to_source)):
            raise ValueError(f"invalid Windows timing for trial {trial}")
        input_to_callback = (callback - tick) * 1000 / frequency
        trials[trial] = (input_to_source, input_to_callback,
                         (tick - previous_up) * 1000 / frequency if previous_up else None)
    return trials


def score(inputs, first_present, browser, button_watches, spans, windows):
    used = set()
    rows = []
    span_ends = [end for _, end, _ in spans]
    for trial, frame in sorted(first_present.items()):
        if browser is not None and trial not in browser:
            print(f"Trial {trial}: missing from browser export")
            continue
        receive, enqueue, decode, ready, render, upload, present = (
            frame[name] for name in ("receive_us", "enqueue_us", "decode_us", "ready_us",
                                     "render_us", "upload_us", "present_us")
        )
        if not 0 < receive <= enqueue <= decode <= ready <= render <= upload <= present:
            print(f"Trial {trial}: incomplete or inconsistent frame timestamps")
            continue
        candidates = [event for event in inputs if 0 <= receive - event["input_us"] <= 500_000]
        if len(candidates) != 1 or candidates[0]["dispatch_us"] in used:
            print(f"Trial {trial}: no unique preceding handheld press")
            continue
        event = candidates[0]
        used.add(event["dispatch_us"])
        kernel, dispatch, submitted = (event[key] for key in ("kernel_us", "dispatch_us", "input_us"))
        upstream = receive - submitted
        host = frame["host_tenths_ms"] * 100
        row = {
            "trial": trial,
            "frame": frame["seq"],
            "kernel_to_dispatch_ms": (dispatch - kernel) / 1000 if 0 < kernel <= dispatch else None,
            "input_submit_ms": (submitted - dispatch) / 1000,
            "input_to_first_packet_ms": upstream / 1000,
            "reported_host_processing_ms": host / 1000 if host else None,
            "upstream_remainder_ms": (upstream - host) / 1000 if 0 < host <= upstream else None,
            "packet_assembly_ms": (enqueue - receive) / 1000,
            "decode_queue_ms": (decode - enqueue) / 1000,
            "decode_and_copy_ms": (ready - decode) / 1000,
            "ready_to_upload_ms": (render - ready) / 1000,
            "texture_upload_ms": (upload - render) / 1000,
            "render_and_present_call_ms": (present - upload) / 1000,
            "input_to_present_return_ms": (present - submitted) / 1000,
            "kernel_to_present_return_ms": (present - kernel) / 1000 if 0 < kernel <= dispatch else None,
        }
        if button_watches or spans:
            row.update(input_loop_metrics(event, button_watches, spans, span_ends))
        if browser is not None:
            timing = browser[trial]
            row["browser_poll_interval_ms"] = timing["poll_interval_ms"]
            row["browser_poll_to_flash_request_ms"] = timing["flash_requested_ms"] - timing["polled_ms"]
        if windows is not None:
            source, callback, poll = windows.get(trial, (None, None, None))
            row["windows_xinput_to_wgc_source_ms"] = source
            row["windows_xinput_to_wgc_callback_ms"] = callback
            row["windows_wgc_source_to_callback_ms"] = callback - source if source is not None else None
            row["windows_xinput_poll_window_ms"] = poll
        rows.append(row)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("--browser-events", type=Path, help="fixture's Save events JSON from the same run")
    parser.add_argument("--windows-capture", type=Path, help="Windows observer's CSV from the same run")
    parser.add_argument("--csv", type=Path)
    args = parser.parse_args()
    try:
        inputs, decoded, frames, button_watches, spans = read_trace(args.trace)
        browser = None
        if args.browser_events:
            events = json.loads(args.browser_events.read_text())
            if events.get("software_trace") is not True:
                raise ValueError("browser export was not recorded with Software trace enabled")
            browser = {entry["trial"]: entry for entry in events["events"]}
        windows = read_windows_capture(args.windows_capture) if args.windows_capture else None
        rows = score(inputs, frames, browser, button_watches, spans, windows)
    except (OSError, ValueError, KeyError, TypeError) as error:
        parser.error(str(error))

    print(f"{len(inputs)} submitted button presses, {len(decoded)} decoded trial IDs, "
          f"{len(frames)} submitted trial IDs, {len(rows)} matched trials")
    if button_watches or spans:
        print(f"{sum(len(times) for times in button_watches.values())} SDL button events observed, "
              f"{len(spans)} SDL loop spans")
    if windows is not None:
        print(f"{sum(row['trial'] in windows for row in rows)}/{len(rows)} handheld trials also matched on Windows")
    missing = (set(browser) if browser is not None else decoded) - set(frames)
    if missing:
        print(f"No submitted frame for trials {', '.join(map(str, sorted(missing)))}")
    if not rows:
        parser.error("no matching input and video records")
    series = defaultdict(list)
    for row in rows:
        for key, value in row.items():
            if key.endswith("_ms") and value is not None:
                series[key].append(value)
    print("Milliseconds through SDL present return")
    for name, values in series.items():
        values.sort()
        p95 = values[math.ceil(len(values) * 0.95) - 1]
        print(f"{name.removesuffix('_ms'):32} n={len(values):3} median={median(values):7.2f} p95={p95:7.2f}")
    if args.csv:
        with args.csv.open("w", newline="") as target:
            writer = csv.DictWriter(target, fieldnames=list(rows[0]))
            writer.writeheader()
            writer.writerows(rows)


if __name__ == "__main__":
    main()
