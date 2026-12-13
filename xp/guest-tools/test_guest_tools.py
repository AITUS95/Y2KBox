#!/usr/bin/env python3
"""Unit tests for Y2KBox Guest Tools ISO-9660 + Joliet builder."""

from __future__ import annotations

import struct
import tempfile
import unittest
from pathlib import Path

from build_guest_tools_iso import SECTOR_SIZE, build_iso


def parse_directory_entries(sector: bytes, joliet: bool) -> dict[str, tuple[int, int]]:
    """Parse file entries from a 2048-byte ISO-9660 or Joliet directory sector."""
    out: dict[str, tuple[int, int]] = {}
    pos = 0
    while pos < len(sector):
        rec_len = sector[pos]
        if rec_len == 0:
            break
        lba_le = struct.unpack_from("<I", sector, pos + 2)[0]
        lba_be = struct.unpack_from(">I", sector, pos + 6)[0]
        if lba_le != lba_be:
            raise AssertionError("Mismatched both-endian LBA")
        size_le = struct.unpack_from("<I", sector, pos + 10)[0]
        size_be = struct.unpack_from(">I", sector, pos + 14)[0]
        if size_le != size_be:
            raise AssertionError("Mismatched both-endian size")
        flags = sector[pos + 25]
        id_len = sector[pos + 32]
        raw_id = sector[pos + 33 : pos + 33 + id_len]
        if not flags & 0x02:
            name = raw_id.decode("utf-16-be") if joliet else raw_id.decode("ascii")
            out[name] = (lba_le, size_le)
        pos += rec_len
    return out


class TestGuestToolsIso(unittest.TestCase):
    """Verify ISO-9660 and Joliet volume descriptors and file payloads."""

    def _verify_descriptors(self, raw: bytes) -> tuple[int, int]:
        """Validate PVD, Joliet SVD, and terminator sectors; return root LBAs."""
        pvd = raw[16 * SECTOR_SIZE : 17 * SECTOR_SIZE]
        self.assertEqual(pvd[0], 1)
        self.assertEqual(pvd[1:6], b"CD001")

        svd = raw[17 * SECTOR_SIZE : 18 * SECTOR_SIZE]
        self.assertEqual(svd[0], 2)
        self.assertEqual(svd[1:6], b"CD001")
        self.assertEqual(svd[88:91], b"%/E")

        term = raw[18 * SECTOR_SIZE : 19 * SECTOR_SIZE]
        self.assertEqual(term[0], 255)
        self.assertEqual(term[1:6], b"CD001")

        pvd_root_lba = struct.unpack_from("<I", pvd, 156 + 2)[0]
        svd_root_lba = struct.unpack_from("<I", svd, 156 + 2)[0]
        return pvd_root_lba, svd_root_lba

    def test_iso_and_joliet_roundtrip(self) -> None:
        """Build a sample Guest Tools ISO and verify every file round-trips cleanly."""
        payloads = [
            ("Y2KBoxTools.exe", b"MZ" + bytes(range(256)) * 20),
            ("y2kbox_gpu.dll", b"MZ" + b"\x90\x8b\xff" * 900),
            ("AUTORUN.INF", b"[AutoRun]\r\nopen=Y2KBoxTools.exe\r\n"),
            ("README.txt", b"Y2KBox Guest Tools test readme\r\n"),
        ]
        with tempfile.TemporaryDirectory() as tmp:
            iso_path = Path(tmp) / "y2kbox-tools.iso"
            build_iso(payloads, iso_path, volume_id="Y2KBOX_TOOLS")
            raw = iso_path.read_bytes()

        self.assertEqual(len(raw) % SECTOR_SIZE, 0)
        self.assertGreaterEqual(len(raw), 32 * SECTOR_SIZE)

        pvd_root_lba, svd_root_lba = self._verify_descriptors(raw)
        iso_dir = parse_directory_entries(
            raw[pvd_root_lba * SECTOR_SIZE : (pvd_root_lba + 1) * SECTOR_SIZE],
            joliet=False,
        )
        jol_dir = parse_directory_entries(
            raw[svd_root_lba * SECTOR_SIZE : (svd_root_lba + 1) * SECTOR_SIZE],
            joliet=True,
        )

        self.assertEqual(len(iso_dir), len(payloads))
        self.assertEqual(len(jol_dir), len(payloads))

        for name, expected in payloads:
            key = f"{name};1"
            self.assertIn(key, jol_dir)
            lba, size = jol_dir[key]
            self.assertEqual(size, len(expected))
            self.assertEqual(raw[lba * SECTOR_SIZE : lba * SECTOR_SIZE + size], expected)


if __name__ == "__main__":
    unittest.main()
