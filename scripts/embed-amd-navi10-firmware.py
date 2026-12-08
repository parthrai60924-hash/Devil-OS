#!/usr/bin/env python3
"""Embed byte-exact Navi10 firmware from a fixed linux-firmware revision.
Trust anchor is the upstream HTTPS Gitiles revision, not an AMD signature.
Verify each Git blob object ID against the revision's tree listing.
"""
import base64
import hashlib
import json
import pathlib
import struct
import sys
import urllib.request
REV = "ecdc272bb71f60080c1f79c5a5c11da1ebc747e6"
ROOT = "https://kernel.googlesource.com/pub/scm/linux/kernel/git/firmware/linux-firmware.git/+/" + REV + "/"
NAMES = ("navi10_pfp.bin", "navi10_me.bin", "navi10_ce.bin")
LIMIT = 16 * 1024 * 1024
def get(path, fmt):
    with urllib.request.urlopen(ROOT + path + "?format=" + fmt, timeout=90) as r:
        data = r.read(24 * 1024 * 1024 + 1)
    if len(data) > 24 * 1024 * 1024:
        raise ValueError("oversized response")
    return data
def listing(path):
    data = get(path, "JSON")
    return {e["name"]: e for e in json.loads(data.split(b"\n", 1)[1])["entries"]}
def blob(path, entry):
    if entry["type"] != "blob" or entry["mode"] != 33188:
        raise ValueError("not an ordinary blob: " + path)
    data = base64.b64decode(b"".join(get(path, "TEXT").split()), validate=True)
    oid = hashlib.sha1(("blob %d\0" % len(data)).encode() + data).hexdigest()
    if oid != entry["id"]:
        raise ValueError("Git object mismatch: " + path)
    return data
def check(data):
    if not 44 <= len(data) <= LIMIT:
        raise ValueError("bad firmware length")
    size, hdr, version, ip, _, length, offset, _, _, jt, count = struct.unpack_from("<11I", data)
    if (size != len(data) or hdr < 44 or hdr > offset or offset > size or
        version != 1 or ip != 0x1000a or offset % 4 or not length or length % 4 or
        length > size - offset or jt > length // 4 or count > length // 4 - jt):
        raise ValueError("unsupported GFX10.1 firmware header")
def array(name, data):
    lines = [",".join("0x%02x" % b for b in data[i:i+24]) for i in range(0, len(data), 24)]
    return "static const uint8_t " + name + "[] = {\n" + ",\n".join(lines) + "\n};\n"
def main():
    out = pathlib.Path(sys.argv[1])
    entries = listing("amdgpu/")
    root = listing("")
    license_data = blob("LICENSE.amdgpu", root["LICENSE.amdgpu"])
    lines = ["/* Generated from pinned upstream Git blobs. */\n"]
    for i, name in enumerate(NAMES):
        data = blob("amdgpu/" + name, entries[name])
        check(data)
        lines += [array("amd_fw_%d" % i, data), array("amd_digest_%d" % i, hashlib.sha256(data).digest())]
    lines.append("static const amd_navi10_fw_blob amd_embedded_fw[AMD_UCODE_COUNT] = {\n")
    for i in range(3):
        lines.append("{amd_fw_%d,sizeof amd_fw_%d,amd_digest_%d},\n" % (i,i,i))
    lines.append("};\n")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.with_name("LICENSE.amdgpu").write_bytes(license_data)
    tmp = out.with_suffix(".tmp")
    tmp.write_text("".join(lines))
    tmp.replace(out)
if __name__ == "__main__":
    main()
