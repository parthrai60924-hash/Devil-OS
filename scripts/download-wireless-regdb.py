#!/usr/bin/env python3
"""Fetch a pinned upstream regulatory database and verify it before publishing.
Requires an independently provisioned trusted signer certificate.
"""
import argparse
import base64
import pathlib
import subprocess
import sys
import tempfile
import urllib.request
import os

UPSTREAM = "https://kernel.googlesource.com/pub/scm/linux/kernel/git/wens/wireless-regdb/+/389b9b702cf9018e9a9078ccc4fa8eaae2e054e3/"

def fetch(name, maximum):
    with urllib.request.urlopen(UPSTREAM + name + "?format=TEXT", timeout=30) as response:
        raw = response.read(maximum * 2 + 1)
    if len(raw) > maximum * 2:
        raise ValueError("oversized upstream response")
    data = base64.b64decode(b"".join(raw.split()), validate=True)
    if not data or len(data) > maximum:
        raise ValueError("invalid upstream file size")
    return data

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--certificate", required=True, type=pathlib.Path)
    p.add_argument("--output", required=True, type=pathlib.Path)
    a = p.parse_args()
    cert = a.certificate.resolve(strict=True)
    importer = pathlib.Path(__file__).resolve().with_name("import-wireless-regdb.py")
    a.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=a.output) as temp:
        d = pathlib.Path(temp)
        for name, maximum in (("regulatory.db",1048576),("regulatory.db.p7s",65536),("LICENSE",65536)):
            (d/name).write_bytes(fetch(name,maximum))
        subprocess.run([sys.executable,str(importer),str(d/"regulatory.db"),
                        str(d/"regulatory.db.p7s"),str(cert),str(d/"verified_regdb.h")],check=True)
        for name in ("regulatory.db","regulatory.db.p7s","LICENSE"):
            os.replace(d/name,a.output/name)
    print("Authenticated upstream database downloaded.")

if __name__ == "__main__":
    main()
