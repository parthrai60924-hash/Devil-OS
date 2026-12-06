#!/usr/bin/env python3
"""Authenticate upstream wireless-regdb and generate conservative AR9285 rules.

Use an independently provisioned, trusted upstream signer PEM certificate.
Never use a certificate downloaded alongside an untrusted database as a trust anchor.
The generated header must be incorporated into a trusted build.
"""
import argparse
import pathlib
import struct
import subprocess
import tempfile
import os

def parse(data):
    def read(fmt, offset):
        if offset < 0 or offset + struct.calcsize(fmt) > len(data):
            raise ValueError("truncated database")
        return struct.unpack_from(fmt, data, offset)
    if read(">II", 0) != (0x52474442, 20):
        raise ValueError("unsupported database format")
    countries = {}
    seen = set()
    for off in range(8, len(data), 4):
        code, ptr = read(">2sH", off)
        if not ptr:
            break
        if code in seen:
            raise ValueError("duplicate country")
        seen.add(code)
        pos = ptr * 4
        size, count, dfs = read(">BBB", pos)
        if size < 3 or not count or count > 128:
            raise ValueError("unsupported collection")
        rules = []
        for i in range(count):
            rp = read(">H", pos + ((size + 1) & ~1) + 2*i)[0] * 4
            length, flags, eirp, start, end, bw = read(">BBHIII", rp)
            if length < 16 or rp + length > len(data) or start >= end or not bw:
                raise ValueError("invalid rule")
            if end <= 2402000 or start >= 2482000:
                continue
            # Reject unsupported restrictions rather than silently relaxing them.
            outflags = (4 if flags & 2 else 0) | (2 if flags & 4 else 0)
            if flags & ~0x16 or length != 16:
                outflags |= 1
            rules.append((start, end, bw, min(126, eirp // 50), outflags))
        if len(code)==2 and all(65 <= c <= 90 for c in code) and rules:
            countries[code.decode("ascii")] = rules
    else:
        raise ValueError("missing country terminator")
    if not countries or len(countries) > 256:
        raise ValueError("invalid country count")
    return countries

def generate(countries):
    lines = ["/* Generated from authenticated wireless-regdb. Do not edit. */",
             "#ifndef DEVIL_GENERATED_REGDB_H", "#define DEVIL_GENERATED_REGDB_H",
             '#include "ar9285_regulatory.h"']
    for code, rules in sorted(countries.items()):
        lines.append("static const ar9285_reg_rule reg_" + code + "[] = {")
        lines.extend("    {%du,%du,%du,%d,%du}," % r for r in rules)
        lines.append("};")
    lines.append("static const ar9285_reg_country verified_regdb[] = {")
    for code, rules in sorted(countries.items()):
        lines.append("    {{'%s','%s'},reg_%s,%du}," % (code[0],code[1],code,len(rules)))
    lines.extend(["};", "#define VERIFIED_REGDB_COUNT (sizeof(verified_regdb)/sizeof(verified_regdb[0]))", "#endif", ""])
    return "\n".join(lines)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("database", type=pathlib.Path)
    p.add_argument("signature", type=pathlib.Path)
    p.add_argument("trusted_certificate", type=pathlib.Path)
    p.add_argument("output", type=pathlib.Path)
    a = p.parse_args()
    # Snapshot bytes before verification; parse the identical authenticated bytes.
    data = a.database.read_bytes()
    signature = a.signature.read_bytes()
    if not 8 <= len(data) <= 1048576 or not 1 <= len(signature) <= 65536:
        raise ValueError("invalid input size")
    with tempfile.TemporaryDirectory() as td:
        d = pathlib.Path(td)
        (d/"db").write_bytes(data)
        (d/"sig").write_bytes(signature)
        (d/"cert").write_bytes(a.trusted_certificate.read_bytes())
        subprocess.run(["openssl","cms","-verify","-binary","-inform","DER",
                        "-in",str(d/"sig"),"-content",str(d/"db"),
                        "-certfile",str(d/"cert"),"-nointern","-noverify",
                        "-out",os.devnull],check=True)
        # -noverify omits PKI chain validation; -nointern pins signer lookup
        # to the independently trusted certificate, while CMS verifies signature.
    result = generate(parse(data))
    with tempfile.NamedTemporaryFile(mode="w",dir=a.output.parent,delete=False) as f:
        tmp = f.name
        f.write(result)
    os.replace(tmp,a.output)

if __name__ == "__main__":
    main()
