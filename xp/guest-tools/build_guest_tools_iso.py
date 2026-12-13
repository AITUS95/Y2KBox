#!/usr/bin/env python3
"""
Pure-Python ISO-9660 + Joliet (Level 3 / UCS-2BE) disc image generator for
Y2KBox Guest Tools (`y2kbox-tools.iso`).

Requires only the Python 3 standard library so Linux and Windows builds produce
identical, reproducible disc images without external genisoimage/xorriso tools.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import os
import struct
import sys
from pathlib import Path

SECTOR_SIZE = 2048
ISO_L_PATH_LBA = 19
ISO_M_PATH_LBA = 20
ISO_ROOT_LBA = 21
JOL_L_PATH_LBA = 22
JOL_M_PATH_LBA = 23
JOL_ROOT_LBA = 24
FIRST_DATA_LBA = 25


@dataclass(frozen=True)
class PreparedFile:
    """File payload with assigned ISO-9660 extent LBA and 8.3 filename."""

    name: str
    name83: str
    data: bytes
    lba: int
    size: int


@dataclass(frozen=True)
class VolumeDescriptorSpec:
    """Parameters needed to serialize an ISO-9660 or Joliet volume descriptor."""

    vol_type: int
    volume_id: str
    total_sectors: int
    path_table_size: int
    l_path_lba: int
    m_path_lba: int
    root_record: bytes
    joliet: bool


def both16(value: int) -> bytes:
    """Encode a 16-bit unsigned integer in ISO-9660 both-byte order."""
    return struct.pack("<H", value) + struct.pack(">H", value)


def both32(value: int) -> bytes:
    """Encode a 32-bit unsigned integer in ISO-9660 both-byte order."""
    return struct.pack("<I", value) + struct.pack(">I", value)


def pad_ascii(text: str, length: int) -> bytes:
    """Encode ASCII text and right-pad with spaces to a fixed byte length."""
    raw = text.encode("ascii", errors="replace")[:length]
    return raw + b" " * (length - len(raw))


def pad_ucs2be(text: str, byte_length: int) -> bytes:
    """Encode UCS-2BE text for Joliet fields and right-pad with spaces."""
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
    """Serialize a single ISO-9660 directory record."""
    rec_date = bytes([126, 1, 1, 0, 0, 0, 0])
    id_len = len(file_id)
    pad = b"\x00" if (id_len % 2 == 0) else b""
    rec_len = 33 + id_len + len(pad)
    if rec_len > 255:
        raise ValueError(f"ISO directory record too long: {rec_len}")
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
    """Generate a unique uppercase ISO-9660 Level 1 (8.3) filename."""
    stem, _, ext = filename.partition(".")
    clean_stem = "".join(c if (c.isalnum() or c == "_") else "_" for c in stem.upper())
    clean_ext = "".join(c if (c.isalnum() or c == "_") else "_" for c in ext.upper())
    base = clean_stem[:8] or "FILE"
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
    """Pack directory records into 2048-byte sector-aligned blocks."""
    buf = bytearray()
    for rec in entries:
        if (len(buf) % SECTOR_SIZE) + len(rec) > SECTOR_SIZE:
            buf.extend(b"\x00" * (SECTOR_SIZE - (len(buf) % SECTOR_SIZE)))
        buf.extend(rec)
    if len(buf) == 0 or (len(buf) % SECTOR_SIZE) != 0:
        buf.extend(b"\x00" * (SECTOR_SIZE - (len(buf) % SECTOR_SIZE)))
    return bytes(buf)


def build_path_table(root_lba: int, big_endian: bool) -> bytes:
    """Build a single-entry root path table (L-table or M-table)."""
    endian = ">" if big_endian else "<"
    return struct.pack(f"{endian}BBIHBB", 1, 0, root_lba, 1, 0, 0)


def build_volume_descriptor(spec: VolumeDescriptorSpec) -> bytes:
    """Serialize a Primary (ISO-9660) or Supplementary (Joliet) Volume Descriptor."""
    if len(spec.root_record) != 34:
        raise ValueError(f"Expected 34-byte root record, got {len(spec.root_record)}")
    sec = bytearray(SECTOR_SIZE)
    sec[0] = spec.vol_type
    sec[1:6] = b"CD001"
    sec[6] = 1

    encode = pad_ucs2be if spec.joliet else pad_ascii
    vol_label = spec.volume_id if spec.joliet else spec.volume_id.upper()
    sec[8:40] = encode("Y2KBOX", 32)
    sec[40:72] = encode(vol_label, 32)
    if spec.joliet:
        sec[88:91] = b"%/E"

    sec[80:88] = both32(spec.total_sectors)
    sec[120:124] = both16(1)
    sec[124:128] = both16(1)
    sec[128:132] = both16(SECTOR_SIZE)
    sec[132:140] = both32(spec.path_table_size)
    sec[140:144] = struct.pack("<I", spec.l_path_lba)
    sec[148:152] = struct.pack(">I", spec.m_path_lba)
    sec[156:190] = spec.root_record

    sec[190:318] = encode("Y2KBOX", 128)
    sec[318:446] = encode("Y2KBOX", 128)
    sec[446:574] = encode("Y2KBOX", 128)
    sec[574:702] = encode("Y2KBOX GUEST TOOLS", 128)

    timestamp = b"2026010100000000\x00"
    sec[813:830] = timestamp
    sec[830:847] = timestamp
    sec[847:864] = b"0000000000000000\x00"
    sec[864:881] = b"0000000000000000\x00"
    sec[881] = 1
    return bytes(sec)


def _prepare_files(files: list[tuple[str, bytes]]) -> tuple[list[PreparedFile], int]:
    """Assign consecutive data sectors and 8.3 names to input files."""
    next_lba = FIRST_DATA_LBA
    used_83: set[str] = set()
    prepared: list[PreparedFile] = []
    for name, data in files:
        sectors = max(1, (len(data) + SECTOR_SIZE - 1) // SECTOR_SIZE)
        prepared.append(
            PreparedFile(
                name=name,
                name83=make_83_name(name, used_83),
                data=data,
                lba=next_lba,
                size=len(data),
            )
        )
        next_lba += sectors
    return prepared, max(next_lba, 32)


def _build_root_directory(
    root_lba: int,
    prepared: list[PreparedFile],
    joliet: bool,
) -> bytes:
    """Serialize the ISO-9660 or Joliet root directory sector."""
    entries = [
        make_dir_record(root_lba, SECTOR_SIZE, 0x02, b"\x00"),
        make_dir_record(root_lba, SECTOR_SIZE, 0x02, b"\x01"),
    ]
    if joliet:
        ordered = sorted(prepared, key=lambda item: f"{item.name};1".encode("utf-16-be"))
    else:
        ordered = sorted(prepared, key=lambda item: item.name83)
    for item in ordered:
        fid = (
            f"{item.name};1".encode("utf-16-be")
            if joliet
            else f"{item.name83};1".encode("ascii")
        )
        entries.append(make_dir_record(item.lba, item.size, 0x00, fid))
    root_bytes = pack_directory(entries)
    if len(root_bytes) != SECTOR_SIZE:
        raise ValueError("Guest Tools root directory exceeded one sector")
    return root_bytes


def _write_sector(image: bytearray, lba: int, payload: bytes) -> None:
    """Write payload bytes into the image buffer starting at the given LBA."""
    start = lba * SECTOR_SIZE
    image[start : start + len(payload)] = payload


def build_iso(
    files: list[tuple[str, bytes]],
    output_path: Path,
    volume_id: str = "Y2KBOX_TOOLS",
) -> None:
    """Build a reproducible ISO-9660 + Joliet image from (name, bytes) pairs."""
    prepared, total_sectors = _prepare_files(files)
    iso_root = _build_root_directory(ISO_ROOT_LBA, prepared, joliet=False)
    jol_root = _build_root_directory(JOL_ROOT_LBA, prepared, joliet=True)

    iso_l_pt = build_path_table(ISO_ROOT_LBA, big_endian=False)
    jol_l_pt = build_path_table(JOL_ROOT_LBA, big_endian=False)

    pvd = build_volume_descriptor(
        VolumeDescriptorSpec(
            vol_type=1,
            volume_id=volume_id,
            total_sectors=total_sectors,
            path_table_size=len(iso_l_pt),
            l_path_lba=ISO_L_PATH_LBA,
            m_path_lba=ISO_M_PATH_LBA,
            root_record=make_dir_record(ISO_ROOT_LBA, len(iso_root), 0x02, b"\x00"),
            joliet=False,
        )
    )
    svd = build_volume_descriptor(
        VolumeDescriptorSpec(
            vol_type=2,
            volume_id=volume_id,
            total_sectors=total_sectors,
            path_table_size=len(jol_l_pt),
            l_path_lba=JOL_L_PATH_LBA,
            m_path_lba=JOL_M_PATH_LBA,
            root_record=make_dir_record(JOL_ROOT_LBA, len(jol_root), 0x02, b"\x00"),
            joliet=True,
        )
    )
    terminator = bytearray(SECTOR_SIZE)
    terminator[0] = 255
    terminator[1:6] = b"CD001"
    terminator[6] = 1

    out = bytearray(total_sectors * SECTOR_SIZE)
    _write_sector(out, 16, pvd)
    _write_sector(out, 17, svd)
    _write_sector(out, 18, bytes(terminator))
    _write_sector(out, ISO_L_PATH_LBA, iso_l_pt)
    _write_sector(out, ISO_M_PATH_LBA, build_path_table(ISO_ROOT_LBA, big_endian=True))
    _write_sector(out, ISO_ROOT_LBA, iso_root)
    _write_sector(out, JOL_L_PATH_LBA, jol_l_pt)
    _write_sector(out, JOL_M_PATH_LBA, build_path_table(JOL_ROOT_LBA, big_endian=True))
    _write_sector(out, JOL_ROOT_LBA, jol_root)
    for item in prepared:
        _write_sector(out, item.lba, item.data)

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_bytes(out)


def main(argv: list[str]) -> int:
    """CLI entry point for building y2kbox-tools.iso."""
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
        file_entries.append((iso_name, Path(src_path).read_bytes()))

    build_iso(file_entries, Path(args.out), volume_id=args.volume_id)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
