"""Export the ARM64 dependencies the verified NextUI firmware does not supply."""
import os
from pathlib import Path
import re
import shutil
import subprocess

runtime = Path("/runtime")
libraries = runtime / "lib"
environment = os.environ | {"LC_ALL": "C", "LD_LIBRARY_PATH": str(libraries)}
firmware = {
    "ld-linux-aarch64.so.1", "libc.so.6", "libm.so.6", "libdl.so.2", "libpthread.so.0",
    "librt.so.1", "libresolv.so.2", "libSDL2-2.0.so.0", "libSDL2_ttf-2.0.so.0",
    "libasound.so.2", "libudev.so.1",
    "libgcc_s.so.1", "libstdc++.so.6", "libexpat.so.1", "libz.so.1",
}
readelf = ["readelf", "-W"]
moonlight = runtime / "bin/moonlight"
sources = {}

for binary in (moonlight, runtime / "bin/sdl-check"):
    output = subprocess.check_output(["ldd", str(binary)], text=True, env=environment)
    for line in output.splitlines():
        name, separator, detail = line.strip().partition(" => ")
        if not separator:
            continue
        path = detail.split()[0]
        if path.startswith("/"):
            sources[name] = Path(path)

pending = [moonlight, runtime / "bin/sdl-check"]
visited = set()
licenses = runtime / "licenses"
licenses.mkdir()
report = []

while pending:
    path = pending.pop()
    if path in visited:
        continue
    visited.add(path)
    elf = subprocess.check_output(readelf + ["-h", "-d", "-V", str(path)], text=True)
    versions = [
        (int(major), int(minor))
        for major, minor in re.findall(r"Name: GLIBC_(\d+)\.(\d+)", elf)
    ]
    if not re.search(r"Machine:\s+AArch64", elf) or max(versions, default=(0, 0)) > (2, 35):
        raise RuntimeError(f"Incompatible ELF: {path}")
    for name in re.findall(r"\(NEEDED\).*\[([^\]]+)\]", elf):
        if name in firmware:
            continue
        source = sources[name]
        target = libraries / name
        pending.append(target)
        if not target.exists():
            shutil.copy2(source, target)
            if source.is_relative_to("/usr/local/lib"):
                continue
            resolved = str(source.resolve())
            aliases = (resolved, resolved.removeprefix("/usr"))
            for location in dict.fromkeys(aliases):
                match = subprocess.run(["dpkg-query", "-S", location], text=True, capture_output=True)
                if match.returncode == 0:
                    break
            else:
                raise RuntimeError(f"Could not identify the license for {source}")
            owner = match.stdout.split(": ", 1)[0]
            notice = Path("/usr/share/doc") / owner.split(":", 1)[0] / "copyright"
            if notice.is_file():
                shutil.copyfile(notice, licenses / owner.replace(":", "-"))
    report.append(f"{path.relative_to(runtime)}: GLIBC ceiling {max(versions, default=(0, 0))}")

for name, path in {
    "moonlight-embedded": "/moonlight/LICENSE",
    "moonlight-common-c": "/moonlight/third_party/moonlight-common-c/LICENSE.txt",
    "moonlight-tsp": "/cedar/LICENSE",
    "mdns": "/mdns/LICENSE",
    "h264bitstream": "/moonlight/third_party/h264bitstream/LICENSE",
    "SDL_GameControllerDB": "/moonlight/third_party/SDL_GameControllerDB/LICENSE",
    "enet": "/moonlight/third_party/moonlight-common-c/enet/LICENSE",
    "nanors": "/moonlight/third_party/moonlight-common-c/nanors/LICENSE",
    "FFmpeg": "/ffmpeg/COPYING.LGPLv2.1",
}.items():
    shutil.copyfile(path, licenses / name)

shutil.copytree("/usr/share/common-licenses", licenses / "ubuntu-common-licenses")

(runtime / "elf-report.txt").write_text("\n".join(sorted(report)) + "\n")
with (runtime / "build-packages.txt").open("w") as manifest:
    subprocess.run(["dpkg-query", "-W"], stdout=manifest, check=True)
