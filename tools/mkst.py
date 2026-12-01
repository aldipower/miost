#!/usr/bin/env python3
"""Build a 720 KB Atari ST floppy image (.ST) holding the given files.

Writes the FAT12 layout TOS itself formats (2 sectors per cluster, 5 sectors
per FAT, 112 root entries), so no mtools or loop mount is needed.
"""
import os
import struct
import sys
import time

SECTOR = 512
SECTORS = 1440
SPC = 2
SPF = 5
ROOT_ENTRIES = 112
FIRST_DATA = 1 + 2 * SPF + ROOT_ENTRIES * 32 // SECTOR
CLUSTERS = (SECTORS - FIRST_DATA) // SPC


def boot_sector(serial):
    b = bytearray(SECTOR)
    b[0:2] = b"\x60\x38"
    b[2:8] = b"MIOST "
    b[8:11] = serial
    struct.pack_into("<HBHBHHBHHHH", b, 11, SECTOR, SPC, 1, 2, ROOT_ENTRIES, SECTORS,
                     0xF9, SPF, 9, 2, 0)
    # A boot sector whose big-endian word sum is 0x1234 is executed by TOS.
    if sum(struct.unpack(">256H", b)) & 0xFFFF == 0x1234:
        b[0x1FE] ^= 1
    return b


def dos_name(path):
    base = os.path.basename(path).upper()
    name, _, ext = base.partition(".")
    if not name or len(name) > 8 or len(ext) > 3:
        sys.exit("%s: not an 8.3 file name" % base)
    return name.ljust(8).encode("ascii") + ext.ljust(3).encode("ascii")


def dos_stamp(t):
    lt = time.localtime(t)
    return ((lt.tm_hour << 11) | (lt.tm_min << 5) | (lt.tm_sec // 2),
            ((lt.tm_year - 1980) << 9) | (lt.tm_mon << 5) | lt.tm_mday)


def set_fat(fat, n, v):
    o = n * 3 // 2
    if n & 1:
        fat[o] = (fat[o] & 0x0F) | ((v << 4) & 0xF0)
        fat[o + 1] = (v >> 4) & 0xFF
    else:
        fat[o] = v & 0xFF
        fat[o + 1] = (fat[o + 1] & 0xF0) | ((v >> 8) & 0x0F)


def main():
    if len(sys.argv) < 3:
        sys.exit("usage: mkst.py OUT.ST [-l LABEL] FILE...")
    out, args = sys.argv[1], sys.argv[2:]
    label = None
    if args[:1] == ["-l"]:
        label, args = args[1].upper()[:11], args[2:]
    img = bytearray(SECTORS * SECTOR)
    img[0:SECTOR] = boot_sector(os.urandom(3))
    fat = bytearray(SPF * SECTOR)
    fat[0:3] = b"\xF9\xFF\xFF"
    root = bytearray(ROOT_ENTRIES * 32)
    entry = 0
    now = dos_stamp(time.time())
    if label:
        root[0:11] = label.ljust(11).encode("ascii")
        root[11] = 0x08
        struct.pack_into("<HH", root, 22, *now)
        entry = 1
    cluster = 2
    for path in args:
        data = open(path, "rb").read()
        need = -(-len(data) // (SPC * SECTOR))
        if cluster + need - 2 > CLUSTERS:
            sys.exit("disk full at %s" % path)
        if entry >= ROOT_ENTRIES:
            sys.exit("root directory full")
        for i in range(need):
            set_fat(fat, cluster + i, cluster + i + 1 if i + 1 < need else 0xFFF)
        off = (FIRST_DATA + (cluster - 2) * SPC) * SECTOR
        img[off:off + len(data)] = data
        e = entry * 32
        root[e:e + 11] = dos_name(path)
        root[e + 11] = 0x00
        tm, dt = dos_stamp(os.path.getmtime(path))
        struct.pack_into("<HHHI", root, e + 22, tm, dt, cluster if need else 0, len(data))
        entry += 1
        cluster += need
    for i in range(2):
        o = (1 + i * SPF) * SECTOR
        img[o:o + len(fat)] = fat
    o = (1 + 2 * SPF) * SECTOR
    img[o:o + len(root)] = root
    open(out, "wb").write(img)
    free = (CLUSTERS - (cluster - 2)) * SPC * SECTOR
    print("%s: %d files, %d bytes free" % (out, len(args), free))


if __name__ == "__main__":
    main()
