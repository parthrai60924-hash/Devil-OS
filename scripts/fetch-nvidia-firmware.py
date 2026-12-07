#!/usr/bin/env python3
"""Fetch unmodified NVIDIA GSP firmware for selected chips from a fixed upstream revision."""
import base64
import hashlib
import json
import pathlib
import sys
import urllib.request

REV = "e2c1b151087b2983249e106868877bd19761b976"
VERSION = "535.113.01"
ROOT = "https://kernel.googlesource.com/pub/scm/linux/kernel/git/firmware/linux-firmware.git/+/" + REV + "/"
FILES = ["LICENCE.nvidia"]
for chip in ("tu102", "ga102", "ad102"):
    for name in ("bootloader", "booter_load", "booter_unload", "gsp"):
        FILES.append(f"nvidia/{chip}/gsp/{name}-{VERSION}.bin")

def fetch(path):
    # Upstream WHENCE identifies the Ada GSP image as a link to GA102.
    source = path.replace("ad102/gsp/gsp-", "ga102/gsp/gsp-")
    with urllib.request.urlopen(ROOT + source + "?format=TEXT", timeout=120) as response:
        raw = response.read(96 * 1024 * 1024 + 1)
    if len(raw) > 96 * 1024 * 1024:
        raise ValueError("firmware response too large")
    data = base64.b64decode(b"".join(raw.split()), validate=True)
    if not data or (path.endswith(".bin") and len(data) < 256):
        raise ValueError("empty or unexpectedly small firmware: " + path)
    return data

def main():
    dest = pathlib.Path(sys.argv[1])
    dest.mkdir(parents=True, exist_ok=True)
    records = {}
    cache = {}
    for path in FILES:
        source = path.replace("ad102/gsp/gsp-", "ga102/gsp/gsp-")
        if source not in cache:
            cache[source] = fetch(path)
        data = cache[source]
        target = dest / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        records[path] = {"bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}
    (dest / "manifest.json").write_text(json.dumps({"revision": REV, "version": VERSION, "files": records}, indent=2) + "\n")
    print("Packaged", len(FILES)-1, "NVIDIA firmware files; not GPU-authenticated")

if __name__ == "__main__":
    main()
