#!/usr/bin/env python3
"""
Pure-Python ISO-9660 + Joliet (Level 3 / UCS-2BE) disc image generator for
Y2KBox Guest Tools (`y2kbox-tools.iso`).

Requires only the Python 3 standard library so Linux and Windows builds produce
identical, reproducible disc images without external genisoimage/xorriso tools.
"""

from __future__ import annotations

import argparse
import os
import struct
import sys
from pathlib import Path

SECTOR_SIZE = 2048


def both16(v: int) -> bytes:
    return struct.pack("<HH", v, 0)[:2] + struct.pack(">H", v)


def both32(v: int) -> bytes:
    return struct.pack("<I", v) + struct.pack(">I", v)


def pad_ascii(text: str, length: int) -> bytes:
    raw = text.encode("ascii", errors="replace")[:length]
    return raw + b" " * (length - len(raw))


def pad_ucs2be(text: str, byte_length: int) -> bytes:
    raw = text.encode("utf-16-be")[:byte_length]
    if len(raw) % 2:
        raw = raw[:-1]
    pad_chars = (byte_length - len(raw)) // 2
    return raw + (b"\x00 " * pad_chars)


def make_dir_record(
    lba: int,
    size: int,
    flags: int,
    file_id: bytes,
) -> bytes:
    # ISO-9660 recording date/time: 2026-01-01 00:00:00 UTC (deterministic)
    rec_date = bytes([126, 1, 1, 0, 0, 0, 0])
    id_len = len(file_id)
    pad = b"\x00" if (id_len % 2 == 0) else b""
    rec_len = 33 + id_len + len(pad)
    assert rec_len <= 255
    return (
        bytes([rec_len, 0])
        + both32(lba)
        + both32(size)
        + rec_date
        + bytes([flags, 0, 0])
        + both16(1)
        + bytes([id_len])
        + file_id
        + pad
    )


def make_83_name(filename: str, used: set[str]) -> str:
    stem, dot, ext = filename.partition(".")
    clean_stem = "".join(c if (c.isalnum() or c == "_") else "_" for c in stem.upper())
    clean_ext = "".join(c if (c.isalnum() or c == "_") else "_" for c in ext.upper())
    base = (clean_stem[:8] or "FILE")
    ext3 = clean_ext[:3]
    candidate = f"{base}.{ext3}" if ext3 else base
    idx = 1
    while candidate in used:
        suffix = f"_{idx}"
        trunc = base[: max(1, 8 - len(suffix))] + suffix
        candidate = f"{trunc}.{ext3}" if ext3 else trunc
        idx += 1
    used.add(candidate)
    return candidate


def pack_directory(entries: list[bytes]) -> bytes:
    buf = bytearray()
    for rec in entries:
        if (len(buf) % SECTOR_SIZE) + len(rec) > SECTOR_SIZE:
            buf.extend(b"\x00" * (SECTOR_SIZE - (len(buf) % SECTOR_SIZE)))
        buf.extend(rec)
    if len(buf) == 0 or (len(buf) % SECTOR_SIZE) != 0:
        buf.extend(b"\x00" * (SECTOR_SIZE - (len(buf) % SECTOR_SIZE)))
    return bytes(buf)


def build_path_table(root_lba: int, big_endian: bool) -> bytes:
    endian = ">" if big_endian else "<"
    # Root directory entry: name_len=1, ext_attr=0, lba, parent=1, name=0x00, pad=0x00
    return struct.pack(f"{endian}BBIHBB", 1, 0, root_lba, 1, 0, 0)


def build_volume_descriptor(
    vol_type: int,
    volume_id: str,
    total_sectors: int,
    path_table_size: int,
    l_path_lba: int,
    m_path_lba: int,
    root_record: bytes,
    joliet: bool,
) -> bytes:
    assert len(root_record) == 34
    sec = bytearray(SECTOR_SIZE)
    sec[0] = vol_type
    sec[1:6] = b"CD001"
    sec[6] = 1  # version

    if joliet:
        sec[8:40] = pad_ucs2be("Y2KBOX", 32)
        sec[40:72] = pad_ucs2be(volume_id, 32)
        sec[88:91] = b"%/E"  # Joliet UCS-2 Level 3 escape sequence
    else:
        sec[8:40] = pad_ascii("Y2KBOX", 32)
        sec[40:72] = pad_ascii(volume_id.upper(), 32)

    sec[80:88] = both32(total_sectors)
    sec[120:124] = both16(1)  # volume set size
    sec[124:128] = both16(1)  # volume sequence number
    sec[128:132] = both16(SECTOR_SIZE)
    sec[132:140] = both32(path_table_size)
    sec[140:144] = struct.pack("<I", l_path_lba)
    sec[148:152] = struct.pack(">I", m_path_lba)
    sec[156:190] = root_record

    if joliet:
        sec[190:318] = pad_ucs2be("Y2KBOX", 128)
        sec[318:446] = pad_ucs2be("Y2KBOX", 128)
        sec[446:574] = pad_ucs2be("Y2KBOX", 128)
        sec[574:702] = pad_ucs2be("Y2KBOX GUEST TOOLS", 128)
    else:
        sec[190:318] = pad_ascii("Y2KBOX", 128)
        sec[318:446] = pad_ascii("Y2KBOX", 128)
        sec[446:574] = pad_ascii("Y2KBOX", 128)
        sec[574:702] = pad_ascii("Y2KBOX GUEST TOOLS", 128)

    # Creation / modification timestamps (YYYYMMDDHHMMSSCC + tz=0)
    ts = b"2026010100000000\x00"
    sec[813:830] = ts
    sec[830:847] = ts
    sec[847:864] = b"0000000000000000\x00"
    sec[864:881] = b"0000000000000000\x00"
    sec[881] = 1  # file structure version
    return bytes(sec)


def build_iso(
    files: list[tuple[str, bytes]],
    output_path: Path,
    volume_id: str = "Y2KBOX_TOOLS",
) -> None:
    # Fixed sector layout:
    # 0..15  : System area (zeros)
    # 16     : Primary Volume Descriptor (ISO-9660)
    # 17     : Supplementary Volume Descriptor (Joliet)
    # 18     : Volume Descriptor Set Terminator
    # 19     : ISO-9660 L-Path Table
    # 20     : ISO-9660 M-Path Table
    # 21     : ISO-9660 Root Directory (1 sector)
    # 22     : Joliet L-Path Table
    # 23     : Joliet M-Path Table
    # 24     : Joliet Root Directory (1 sector)
    # 25..   : File data extents
    iso_l_path_lba = 19
    iso_m_path_lba = 20
    iso_root_lba = 21
    jol_l_path_lba = 22
    jol_m_path_lba = 23
    jol_root_lba = 24
    next_lba = 25

    used_83: set[str] = set()
    prepared = []
    for name, data in files:
        lba = next_lba
        sectors = max(1, (len(data) + SECTOR_SIZE - 1) // SECTOR_SIZE)
        next_lba += sectors
        name83 = make_83_name(name, used_83)
        prepared.append({
            "name": name,
            "name83": name83,
            "data": data,
            "lba": lba,
            "size": len(data),
            "sectors": sectors,
        })

    # ISO-9660 root directory
    iso_entries = [
        make_dir_record(iso_root_lba, SECTOR_SIZE, 0x02, b"\x00"),
        make_dir_record(iso_root_lba, SECTOR_SIZE, 0x02, b"\x01"),
    ]
    for item in sorted(prepared, key=lambda x: x["name83"]):
        fid = f"{item['name83']};1".encode("ascii")
        iso_entries.append(make_dir_record(item["lba"], item["size"], 0x00, fid))
    iso_root_bytes = pack_directory(iso_entries)
    assert len(iso_root_bytes) == SECTOR_SIZE

    # Joliet root directory
    jol_entries = [
        make_dir_record(jol_root_lba, SECTOR_SIZE, 0x02, b"\x00"),
        make_dir_record(jol_root_lba, SECTOR_SIZE, 0x02, b"\x01"),
    ]
    for item in sorted(prepared, key=lambda x: f"{x['name']};1".encode("utf-16-be")):
        fid = f"{item['name']};1".encode("utf-16-be")
        jol_entries.append(make_dir_record(item["lba"], item["size"], 0x00, fid))
    jol_root_bytes = pack_directory(jol_entries)
    assert len(jol_root_bytes) == SECTOR_SIZE

    # Pad ISO to at least 32 sectors (64 KiB) for legacy CD-ROM drivers
    total_sectors = max(next_lba, 32)

    iso_l_pt = build_path_table(iso_root_lba, big_endian=False)
    iso_m_pt = build_path_table(iso_root_lba, big_endian=True)
    jol_l_pt = build_path_table(jol_root_lba, big_endian=False)
    jol_m_pt = build_path_table(jol_root_lba, big_endian=True)

    pvd = build_volume_descriptor(
        vol_type=1,
        volume_id=volume_id,
        total_sectors=total_sectors,
        path_table_size=len(iso_l_pt),
        l_path_lba=iso_l_path_lba,
        m_path_lba=iso_m_path_lba,
        root_record=make_dir_record(iso_root_lba, len(iso_root_bytes), 0x02, b"\x00"),
        joliet=False,
    )
    svd = build_volume_descriptor(
        vol_type=2,
        volume_id=volume_id,
        total_sectors=total_sectors,
        path_table_size=len(jol_l_pt),
        l_path_lba=jol_l_path_lba,
        m_path_lba=jol_m_path_lba,
        root_record=make_dir_record(jol_root_lba, len(jol_root_bytes), 0x02, b"\x00"),
        joliet=True,
    )
    terminator = bytearray(SECTOR_SIZE)
    terminator[0] = 255
    terminator[1:6] = b"CD001"
    terminator[6] = 1

    out = bytearray(total_sectors * SECTOR_SIZE)

    def write_sector(lba: int, payload: bytes) -> None:
        start = lba * SECTOR_SIZE
        out[start : start + len(payload)] = payload

    write_sector(16, pvd)
    write_sector(17, svd)
    write_sector(18, bytes(terminator))
    write_sector(iso_l_path_lba, iso_l_pt)
    write_sector(iso_m_path_lba, iso_m_pt)
    write_sector(iso_root_lba, iso_root_bytes)
    write_sector(jol_l_path_lba, jol_l_pt)
    write_sector(jol_m_path_lba, jol_m_pt)
    write_sector(jol_root_lba, jol_root_bytes)

    for item in prepared:
        write_sector(item["lba"], item["data"])

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_bytes(out)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="Build Y2KBox Guest Tools ISO image")
    parser.add_argument("--out", required=True, help="Output .iso path")
    parser.add_argument("--volume-id", default="Y2KBOX_TOOLS", help="ISO volume label")
    parser.add_argument(
        "inputs",
        nargs="+",
        help="Input files (PATH or ISO_NAME=PATH)",
    )
    args = parser.parse_args(argv)

    file_entries: list[tuple[str, bytes]] = []
    for spec in args.inputs:
        if "=" in spec:
            iso_name, src_path = spec.split("=", 1)
        else:
            src_path = spec
            iso_name = os.path.basename(src_path)
        data = Path(src_path).read_bytes()
        file_entries.append((iso_name, data))

    build_iso(file_entries, Path(args.out), volume_id=args.volume_id)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
