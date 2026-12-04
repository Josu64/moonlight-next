"""Compare the two software-timed Cedar passes from Moonlight Benchmark."""
import argparse
from pathlib import Path
import re
from statistics import median


def read_pass(path, upload, label):
    lines = path.read_text(errors="replace").splitlines()

    def find(prefix):
        matches = [line.removeprefix(prefix) for line in lines if line.startswith(prefix)]
        if len(matches) != 1:
            raise ValueError(f"{path}: expected one {prefix.strip()} record")
        return matches[0]

    def stage(prefix):
        metrics = dict(field.split("=", 1) for field in find(prefix).split())
        if int(metrics["count"]) == 0:
            raise ValueError(f"{path}: {prefix.strip()} has no samples")
        return f'{metrics["mean_ms"]} / {metrics["p95_bucket_ms"]}'

    required = (
        f"NV12 benchmark upload={upload} duration=60",
        f"Cedar texture upload: {label}",
        "Video decoder: Cedar H.264 (low delay)",
        "Video delivery: queued",
        "SDL VSync: hint=0 renderer_flag=0 swap_interval=0",
        "Benchmark finished.",
    )
    if any(record not in lines for record in required) or any(
        "Falling back to FFmpeg" in line for line in lines
    ):
        raise ValueError(f"{path}: expected a complete {label} pass on queued Cedar with VSync off")

    totals = dict(field.split("=", 1) for field in find("Video summary: ").split())
    if float(totals["duration"].removesuffix("s")) < 59:
        raise ValueError(f"{path}: the 60-second window ended early")
    wall_time = float(find("real "))
    cpu_time = float(find("user ")) + float(find("sys "))
    if wall_time <= 0:
        raise ValueError(f"{path}: invalid process elapsed time")
    windows = []
    for line in lines:
        if line.startswith("Video window: "):
            window = dict(field.split("=", 1) for field in line[len("Video window: "):].split())
            if float(window["duration"].removesuffix("s")) >= 5:
                windows.append(window)
    measured = windows[2:]
    if not measured:
        raise ValueError(f"{path}: no complete windows after the first 10 seconds")

    engine = find("Benchmark engine SHA-256: ").split()[0]
    if not re.fullmatch(r"[0-9a-f]{64}", engine):
        raise ValueError(f"{path}: invalid engine hash")
    metrics = {
        "Client CPU (% of one core, full process)": f"{100 * cpu_time / wall_time:.1f}",
        "Decode callback mean / p95 bucket (ms)": stage("Decode callback: "),
        "Texture upload mean / p95 bucket (ms)": stage("SDL texture upload: "),
        "Draw and present mean / p95 bucket (ms)": stage("SDL render copy and present: "),
        "Incoming FPS (median after 10 s)": f"{median(float(w['incoming_fps']) for w in measured):.2f}",
        "Presented FPS (median after 10 s)": f"{median(float(w['presented_fps']) for w in measured):.2f}",
        "Full windows after 10 s at 58+ incoming FPS": (
            f"{sum(float(w['incoming_fps']) >= 58 for w in measured)}/{len(measured)}"
        ),
        "Decoded frames dropped": totals["dropped"],
        "Queue overflows": totals["queue_overflows"],
        "Sequence gaps": totals["sequence_gaps"],
        "Render errors": totals["render_errors"],
    }
    return engine, find("SDL video: "), metrics


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("planar_log", type=Path)
    parser.add_argument("nv12_log", type=Path)
    args = parser.parse_args()
    try:
        planar_engine, planar_renderer, planar = read_pass(args.planar_log, "planar", "planar YUV420")
        nv12_engine, nv12_renderer, nv12 = read_pass(args.nv12_log, "nv12", "NV12")
        if (planar_engine, planar_renderer) != (nv12_engine, nv12_renderer):
            raise ValueError("The passes used different engine binaries or renderers")
    except (OSError, ValueError, KeyError, IndexError) as error:
        parser.error(str(error))

    print("| Metric | Planar | NV12 |")
    print("| --- | ---: | ---: |")
    for name, planar_value in planar.items():
        print(f"| {name} | {planar_value} | {nv12[name]} |")


if __name__ == "__main__":
    main()
