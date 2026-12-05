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

META_MAGIC = 0x324D5044
META_VERSION = 1
CATEGORIES = ("System", "Applications", "Games", "Utilities")
META = struct.Struct("<5I48s160s128s")
META_OFFSET = HEADER.size

def fnv(data):
    h = 2166136261
    for b in data:
        h ^= b
        h = (h * 16777619) & 0xffffffff
    return h

def fixed_ascii(value, limit, label):
    raw = value.encode("ascii")
    if len(raw) >= limit:
        raise ValueError("%s must be shorter than %d ASCII bytes" % (label, limit))
    return raw + b"\0" * (limit - len(raw))

def parse_dependencies(values):
    result = []
    for value in values or []:
        for name in value.split(","):
            name = name.strip()
            if not name:
                continue
            fixed_ascii(name, 32, "Dependency name")
            if name.lower() not in [x.lower() for x in result]:
                result.append(name)
    if len(result) > 4:
        raise ValueError("A package can declare at most four dependencies")
    return result

def make_metadata(category, author, description, dependencies):
    if category not in CATEGORIES:
        raise ValueError("Unknown package category")
    deps = parse_dependencies(dependencies)
    dep_bytes = b"".join(fixed_ascii(x, 32, "Dependency name") for x in deps)
    dep_bytes += b"\0" * (128 - len(dep_bytes))
    raw = META.pack(
        META_MAGIC, META_VERSION, 0, CATEGORIES.index(category), len(deps),
        fixed_ascii(author, 48, "Author"),
        fixed_ascii(description, 160, "Description"),
        dep_bytes
    )
    checksum = fnv(raw[:8] + raw[12:])
    return META.pack(
        META_MAGIC, META_VERSION, checksum, CATEGORIES.index(category), len(deps),
        fixed_ascii(author, 48, "Author"),
        fixed_ascii(description, 160, "Description"),
        dep_bytes
    )

def parse_metadata(sector):
    raw = sector[META_OFFSET:META_OFFSET + META.size]
    if len(raw) != META.size:
        raise ValueError("Metadata sector is incomplete")
    fields = META.unpack(raw)
    magic, version, checksum, category, dep_count, author, description, deps = fields

    if magic != META_MAGIC:
        return {
            "category": "Applications",
            "author": "Unknown",
            "description": "Legacy package without extended metadata",
            "dependencies": []
        }

    if version != META_VERSION or category >= len(CATEGORIES) or dep_count > 4:
        raise ValueError("Invalid package metadata")

    if fnv(raw[:8] + raw[12:]) != checksum:
        raise ValueError("Metadata checksum mismatch")

    dep_list = []
    for i in range(dep_count):
        item = deps[i * 32:(i + 1) * 32].split(b"\0", 1)[0]
        if not item:
            raise ValueError("Empty dependency name")
        dep_list.append(item.decode("ascii"))

    return {
        "category": CATEGORIES[category],
        "author": author.split(b"\0", 1)[0].decode("ascii"),
        "description": description.split(b"\0", 1)[0].decode("ascii"),
        "dependencies": dep_list
    }

def make_header(name, version, payload, flags=0, metadata=None):
    nb = fixed_ascii(name, 64, "Package name")
    vb = fixed_ascii(version, 16, "Package version")

    allowed = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_."
    if not name or any(c not in allowed for c in name):
        raise ValueError("Package name may contain only letters, digits, dot, dash and underscore")

    raw = HEADER.pack(
        MAGIC, VERSION, HEADER.size, len(payload),
        fnv(payload), flags, 0, nb, vb
    )
    checksum = fnv(raw[:24] + raw[28:])
    raw = HEADER.pack(
        MAGIC, VERSION, HEADER.size, len(payload),
        fnv(payload), flags, checksum, nb, vb
    )

    sector = bytearray(SECTOR)
    sector[:HEADER.size] = raw
    if metadata:
        sector[META_OFFSET:META_OFFSET + META.size] = metadata
    return bytes(sector)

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
    if fnv(raw[SECTOR:SECTOR + length]) != phash:
        raise ValueError("Payload checksum mismatch")
    if fnv(raw[:24] + raw[28:HEADER.size]) != checksum:
        raise ValueError("Header checksum mismatch")

    metadata = parse_metadata(raw[:SECTOR])
    return raw, fields, metadata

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

    try:
        metadata = parse_metadata(sector)
    except Exception:
        return "invalid", None

    disk.seek((lba + 1) * SECTOR)
    payload = disk.read(length)
    if len(payload) != length or fnv(payload) != phash:
        return "invalid", None

    return "valid", {
        "name": name.split(b"\0", 1)[0].decode("ascii", "replace"),
        "version": appver.split(b"\0", 1)[0].decode("ascii", "replace"),
        "length": length,
        "flags": flags,
        "lba": lba,
        **metadata
    }

def create(args):
    with open(args.payload, "rb") as f:
        payload = f.read()
    if not payload or len(payload) > MAX_PAYLOAD:
        raise ValueError("Payload must be between 1 and %d bytes" % MAX_PAYLOAD)

    metadata = make_metadata(
        args.category, args.author, args.description, args.depends
    )
    sector = make_header(
        args.name, args.version, payload, metadata=metadata
    )

    with open(args.output, "wb") as f:
        f.write(sector)
        f.write(payload)

    print("Created:", args.output)
    print("Package:", args.name)
    print("Version:", args.version)
    print("Category:", args.category)
    print("Author:", args.author)
    print("Description:", args.description)
    print("Dependencies:", ", ".join(parse_dependencies(args.depends)) or "None")
    print("Payload bytes:", len(payload))

def inspect(args):
    raw, fields, metadata = parse_package(args.package)
    print("DEVIL PACKAGE")
    print("Name:", fields[7].split(b"\0", 1)[0].decode("ascii"))
    print("Version:", fields[8].split(b"\0", 1)[0].decode("ascii"))
    print("Category:", metadata["category"])
    print("Author:", metadata["author"])
    print("Description:", metadata["description"])
    print("Dependencies:", ", ".join(metadata["dependencies"]) or "None")
    print("Payload bytes:", fields[3])
    print("Payload checksum: VALID")
    print("Header checksum: VALID")
    print("Metadata checksum: VALID OR LEGACY")

def list_disk(args):
    with open(args.disk, "rb") as disk:
        base = disk_layout(disk)
        print("DEVIL OS PACKAGE STORE")
        print("Package region base LBA:", base)

        for slot in range(SLOT_COUNT):
            status, info = read_disk_slot(disk, base, slot)
            if status == "valid":
                installed = "INSTALLED" if info["flags"] & 1 else "AVAILABLE"
                print("Slot %d: %s, %s, %s, %s, %d bytes" % (
                    slot, info["name"], info["version"],
                    info["category"], installed, info["length"]
                ))
            elif status == "empty":
                print("Slot %d: EMPTY" % slot)
            else:
                print("Slot %d: OCCUPIED OR INVALID - WILL NOT OVERWRITE" % slot)

def verify_disk(args):
    with open(args.disk, "rb") as disk:
        base = disk_layout(disk)
        good = bad = empty = 0
        print("DEVIL OS PACKAGE INTEGRITY CHECK")
        for slot in range(SLOT_COUNT):
            status, info = read_disk_slot(disk, base, slot)
            if status == "valid":
                print("Slot %d: VALID - %s" % (slot, info["name"]))
                good += 1
            elif status == "empty":
                print("Slot %d: EMPTY" % slot)
                empty += 1
            else:
                print("Slot %d: FAILED OR OCCUPIED" % slot)
                bad += 1
        print("Verified:", good, "Failed:", bad, "Empty:", empty)

def import_package(args):
    raw, fields, metadata = parse_package(args.package)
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
        payload = raw[SECTOR:SECTOR + fields[3]]
        padded = payload + b"\0" * ((-len(payload)) % SECTOR)

        if len(padded) > (SLOT_SECTORS - 1) * SECTOR:
            raise ValueError("Package does not fit in one slot")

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
    print("Category:", metadata["category"])
    print("Slot:", empty_slot)
    print("Storage LBA:", lba)
    print("Payload bytes:", fields[3])
    print("Existing package slots were preserved.")
    print("Keep QEMU stopped while importing.")

parser = argparse.ArgumentParser(description="DEVIL OS Alpha 2.5 package utility")
sub = parser.add_subparsers(dest="command", required=True)

p = sub.add_parser("create")
p.add_argument("output")
p.add_argument("name")
p.add_argument("version")
p.add_argument("payload")
p.add_argument("--category", choices=CATEGORIES, default="Applications")
p.add_argument("--author", default="Unknown")
p.add_argument("--description", default="No description supplied")
p.add_argument("--depends", action="append", default=[])
p.set_defaults(func=create)

p = sub.add_parser("inspect")
p.add_argument("package")
p.set_defaults(func=inspect)

p = sub.add_parser("list")
p.add_argument("disk")
p.set_defaults(func=list_disk)

p = sub.add_parser("verify")
p.add_argument("disk")
p.set_defaults(func=verify_disk)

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
