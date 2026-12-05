#!/usr/bin/env python3
import argparse
import os
import struct
import sys

MAGIC = 0x474B5044
VERSION = 1
HEADER = struct.Struct("<7I64s16s")
SECTOR = 512

REGION_SECTORS = 595
SLOT_COUNT = 4
SLOT_SECTORS = 128
MAX_PAYLOAD = (SLOT_SECTORS - 1) * SECTOR

def fnv(data):
    h = 2166136261
    for b in data:
        h ^= b
        h = (h * 16777619) & 0xffffffff
    return h

def make_header(name, version, payload, flags=0):
    nb = name.encode("ascii")
    vb = version.encode("ascii")

    if not nb or len(nb) > 63 or len(vb) > 15:
        raise ValueError("Name must be 1-63 ASCII bytes; version 1-15")

    allowed = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_."
    if any(c not in allowed for c in name):
        raise ValueError("Package name may contain only letters, digits, dot, dash and underscore")

    raw = HEADER.pack(
        MAGIC, VERSION, HEADER.size, len(payload),
        fnv(payload), flags, 0,
        nb + b"\0" * (64-len(nb)),
        vb + b"\0" * (16-len(vb))
    )

    checksum = fnv(raw[:24] + raw[28:])
    raw = HEADER.pack(
        MAGIC, VERSION, HEADER.size, len(payload),
        fnv(payload), flags, checksum,
        nb + b"\0" * (64-len(nb)),
        vb + b"\0" * (16-len(vb))
    )

    return raw + b"\0" * (SECTOR-len(raw))

def parse_package(path):
    with open(path, "rb") as f:
        raw = f.read()

    if len(raw) < SECTOR:
        raise ValueError("Package is shorter than its header sector")

    fields = HEADER.unpack(raw[:HEADER.size])
    magic, version, hsize, length, phash, flags, checksum, name, appver = fields

    if magic != MAGIC or version != VERSION or hsize != HEADER.size:
        raise ValueError("Unsupported or invalid DEVIL package header")

    if length == 0 or length > MAX_PAYLOAD:
        raise ValueError("Payload must be between 1 byte and %d bytes" % MAX_PAYLOAD)

    if len(raw) < SECTOR + length:
        raise ValueError("Package payload is incomplete")

    payload = raw[SECTOR:SECTOR+length]

    if fnv(payload) != phash:
        raise ValueError("Payload checksum mismatch")

    if fnv(raw[:24] + raw[28:HEADER.size]) != checksum:
        raise ValueError("Header checksum mismatch")

    return raw, fields

def disk_layout(disk):
    disk.seek(0, os.SEEK_END)
    size = disk.tell()

    if size % SECTOR:
        raise ValueError("Disk image size is not sector-aligned")

    sectors = size // SECTOR
    if sectors <= REGION_SECTORS:
        raise ValueError("Disk image is too small")

    return sectors - REGION_SECTORS

def read_disk_slot(disk, base, slot):
    lba = base + slot * SLOT_SECTORS
    disk.seek(lba * SECTOR)
    sector = disk.read(SECTOR)

    if len(sector) != SECTOR:
        return "invalid", None

    if sector == b"\0" * SECTOR:
        return "empty", None

    if len(sector) < HEADER.size:
        return "invalid", None

    fields = HEADER.unpack(sector[:HEADER.size])
    magic, version, hsize, length, phash, flags, checksum, name, appver = fields

    if magic != MAGIC:
        return "occupied", None

    if version != VERSION or hsize != HEADER.size:
        return "invalid", None

    if length == 0 or length > MAX_PAYLOAD:
        return "invalid", None

    if fnv(sector[:24] + sector[28:HEADER.size]) != checksum:
        return "invalid", None

    name_text = name.split(b"\0", 1)[0].decode("ascii", "replace")
    version_text = appver.split(b"\0", 1)[0].decode("ascii", "replace")

    disk.seek((lba + 1) * SECTOR)
    payload = disk.read(length)

    if len(payload) != length or fnv(payload) != phash:
        return "invalid", None

    return "valid", {
        "name": name_text,
        "version": version_text,
        "length": length,
        "flags": flags,
        "lba": lba
    }

def create(args):
    with open(args.payload, "rb") as f:
        payload = f.read()

    if not payload or len(payload) > MAX_PAYLOAD:
        raise ValueError("Payload must be between 1 and %d bytes" % MAX_PAYLOAD)

    header = make_header(args.name, args.version, payload)

    with open(args.output, "wb") as f:
        f.write(header)
        f.write(payload)

    print("Created:", args.output)
    print("Package:", args.name)
    print("Version:", args.version)
    print("Payload bytes:", len(payload))

def inspect(args):
    raw, fields = parse_package(args.package)

    print("DEVIL PACKAGE")
    print("Name:", fields[7].split(b"\0", 1)[0].decode("ascii"))
    print("Version:", fields[8].split(b"\0", 1)[0].decode("ascii"))
    print("Payload bytes:", fields[3])
    print("Payload checksum: VALID")
    print("Header checksum: VALID")

def list_disk(args):
    with open(args.disk, "rb") as disk:
        base = disk_layout(disk)
        print("DEVIL OS PACKAGE STORE")
        print("Package region base LBA:", base)

        for slot in range(SLOT_COUNT):
            status, info = read_disk_slot(disk, base, slot)

            if status == "valid":
                installed = "INSTALLED" if info["flags"] & 1 else "AVAILABLE"
                print("Slot %d: %s, version %s, %s, %d bytes" %
                      (slot, info["name"], info["version"], installed, info["length"]))
            elif status == "empty":
                print("Slot %d: EMPTY" % slot)
            else:
                print("Slot %d: OCCUPIED OR INVALID - WILL NOT OVERWRITE" % slot)

def import_package(args):
    raw, fields = parse_package(args.package)
    package_name = fields[7].split(b"\0", 1)[0].decode("ascii")

    with open(args.disk, "r+b") as disk:
        base = disk_layout(disk)
        empty_slot = None

        for slot in range(SLOT_COUNT):
            status, info = read_disk_slot(disk, base, slot)

            if status == "valid" and info["name"].lower() == package_name.lower():
                raise ValueError("A package with this name already exists in slot %d" % slot)

            if status == "empty" and empty_slot is None:
                empty_slot = slot

        if empty_slot is None:
            raise ValueError("No empty package slots. Existing data was not changed.")

        lba = base + empty_slot * SLOT_SECTORS
        payload = raw[SECTOR:SECTOR+fields[3]]
        padded = payload + b"\0" * ((-len(payload)) % SECTOR)

        if len(padded) > (SLOT_SECTORS - 1) * SECTOR:
            raise ValueError("Package does not fit in one slot")

        # Write and flush payload first. Write the valid header last.
        disk.seek((lba + 1) * SECTOR)
        disk.write(padded)
        disk.flush()
        os.fsync(disk.fileno())

        disk.seek(lba * SECTOR)
        disk.write(raw[:SECTOR])
        disk.flush()
        os.fsync(disk.fileno())

    print("Imported package successfully.")
    print("Package:", package_name)
    print("Slot:", empty_slot)
    print("Storage LBA:", lba)
    print("Payload bytes:", fields[3])
    print("Existing package slots were preserved.")
    print("IMPORTANT: Keep QEMU stopped while importing.")

parser = argparse.ArgumentParser(description="DEVIL OS Alpha 2.4 package utility")
sub = parser.add_subparsers(dest="command", required=True)

p = sub.add_parser("create")
p.add_argument("output")
p.add_argument("name")
p.add_argument("version")
p.add_argument("payload")
p.set_defaults(func=create)

p = sub.add_parser("inspect")
p.add_argument("package")
p.set_defaults(func=inspect)

p = sub.add_parser("list")
p.add_argument("disk")
p.set_defaults(func=list_disk)

p = sub.add_parser("import")
p.add_argument("disk")
p.add_argument("package")
p.set_defaults(func=import_package)

args = parser.parse_args()

try:
    args.func(args)
except Exception as e:
    print("ERROR:", e, file=sys.stderr)
    sys.exit(1)
