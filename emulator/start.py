#!/usr/bin/env python3
"""Start the emulator page: collects the firmware (local build and releases), serves it on localhost."""
import argparse
import http.server
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import webbrowser
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
RUN = HERE / ".build/run"
FW = ROOT / "firmware/.pio/build/sanduhr"


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      ".js": "text/javascript", ".mjs": "text/javascript", ".wasm": "application/wasm"}

    def __init__(self, *args, **kw):
        super().__init__(*args, directory=str(HERE), **kw)

    def end_headers(self):
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()

    def log_message(self, *args):
        pass


def collect():
    """Copy the firmware files and the 3D model to where the page finds them."""
    if not (RUN / "esp32sim.wasm").exists():
        subprocess.run([sys.executable, str(HERE / "build.py")], check=True)
    if not (FW / "firmware.bin").exists():
        pio = os.environ.get("PIO", str(Path.home() / ".platformio/penv/bin/pio"))
        subprocess.run([pio, "run", "-e", "sanduhr"], cwd=ROOT / "firmware", check=True)
    (RUN / "fw").mkdir(parents=True, exist_ok=True)
    for name in ("bootloader.bin", "partitions.bin"):
        shutil.copy(FW / name, RUN)
    shutil.copy(FW / "firmware.bin", RUN / "fw/lokal.bin")
    for f in (ROOT / "build").glob("sanduhr-*.bin"):
        shutil.copy(f, RUN / "fw")
    model = ROOT / "gehaeuse/ausgabe/modell.js"
    (RUN / "modell.js").write_bytes(model.read_bytes() if model.exists() else b"")
    found = (re.fullmatch(r"sanduhr-(\d+(?:\.\d+)*)\.bin", f.name) for f in (RUN / "fw").iterdir())
    versions = sorted((m[1] for m in found if m), key=lambda v: [int(x) for x in v.split(".")], reverse=True)
    (RUN / "versionen.json").write_text(json.dumps(versions))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("port", nargs="?", type=int, default=8790)
    ap.add_argument("--no-browser", action="store_true", help="do not open the page")
    args = ap.parse_args()
    collect()
    url = f"http://127.0.0.1:{args.port}/"
    with http.server.ThreadingHTTPServer(("127.0.0.1", args.port), Handler) as server:
        print(f"Flipper-Emulator: {url}  (Ende mit Strg+C)", flush=True)
        if not args.no_browser:
            threading.Thread(target=webbrowser.open, args=(url,), daemon=True).start()
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            print()


if __name__ == "__main__":
    main()
