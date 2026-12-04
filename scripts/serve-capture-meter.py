from datetime import datetime, timezone
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import argparse
import json
from pathlib import Path

parser = argparse.ArgumentParser(description="Serve the motion fixture and record browser frame metrics.")
parser.add_argument("address", help="Mac IPv4 address to bind")
parser.add_argument("client", help="Windows IPv4 address to accept metrics from")
parser.add_argument("--log", type=Path, help="Output JSON Lines file")
args = parser.parse_args()

root = Path(__file__).resolve().parent.parent
fixture = root / "build" / "benchmark" / "moonlight-motion.mp4"
meter = root / "baseline" / "capture-meter.html"
latency_fixture = root / "phase4" / "controller-latency.html"
log = args.log or root / "diagnostics" / "phase2-host-playback.jsonl"
if not fixture.is_file():
    parser.error("generate the clip with make benchmark-fixture first")
log.parent.mkdir(parents=True, exist_ok=True)

class Handler(SimpleHTTPRequestHandler):
    def send_head(self):
        if self.path not in ("/", "/capture.html", "/moonlight-motion.mp4", "/latency.html", "/latency-trace.html",
                             "/latency-calibrated.html"):
            self.send_error(404)
            return None
        return super().send_head()

    def translate_path(self, path):
        if path in ("/latency.html", "/latency-trace.html", "/latency-calibrated.html"):
            return str(latency_fixture)
        return str(fixture if path == "/moonlight-motion.mp4" else meter)

    def end_headers(self):
        if self.path == "/latency.html":
            self.send_header("Content-Disposition", 'attachment; filename="controller-latency.html"')
        elif self.path == "/latency-trace.html":
            self.send_header("Content-Disposition", 'attachment; filename="controller-latency-trace.html"')
        elif self.path == "/latency-calibrated.html":
            self.send_header("Content-Disposition", 'attachment; filename="controller-latency-calibrated.html"')
        super().end_headers()

    def do_POST(self):
        if self.path != "/metrics" or self.client_address[0] != args.client:
            self.send_error(404)
            return
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 0 < size <= 2048:
                raise ValueError()
            sample = json.loads(self.rfile.read(size))
            if not isinstance(sample, dict):
                raise ValueError()
            fields = ("presented_fps", "animation_fps", "dropped", "playback_seconds",
                      "paused", "visible", "fullscreen", "screen_width_css", "screen_height_css",
                      "device_pixel_ratio")
            record = {field: sample[field] for field in fields}
            if not all(isinstance(value, (int, float, bool)) for value in record.values()):
                raise ValueError()
            record["accepted_utc"] = datetime.now(timezone.utc).isoformat()
            with log.open("a") as output:
                output.write(json.dumps(record) + "\n")
        except (KeyError, ValueError, TypeError):
            self.send_error(400)
            return
        self.send_response(204)
        self.end_headers()

    def log_message(self, format, *args):
        if self.command != "POST":
            super().log_message(format, *args)

with ThreadingHTTPServer((args.address, 8766), Handler) as server:
    server.serve_forever()
