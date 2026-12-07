#!/usr/bin/env python3
import hashlib
import json
import pathlib
import sys
from importlib import import_module
profile = import_module("fetch-nvidia-firmware")
root = pathlib.Path(sys.argv[1])
manifest = json.loads((root / "manifest.json").read_text())
assert manifest["revision"] == profile.REV
assert manifest["version"] == profile.VERSION
assert set(manifest["files"]) == set(profile.FILES)
for path, record in manifest["files"].items():
    data = (root / path).read_bytes()
    assert len(data) == record["bytes"] and len(data) > 0
    assert hashlib.sha256(data).hexdigest() == record["sha256"]
print("NVIDIA ISO firmware inclusion and packaging integrity verified; not GPU authentication")
