"""Synthetic VODKA v0.8.1 Connected Storage & ASAV v2 save fixture generator for safe testing."""
from __future__ import annotations

import json
import os
import struct
import zlib
from pathlib import Path
from typing import Dict, Optional


def _pack_len_str(s: str) -> bytes:
    b = s.encode("utf-8")
    return struct.pack("<I", len(b)) + b


def create_mock_vodka_container(
    save_root: Path,
    *,
    slot_id: str = "SARC0000",
    slot_hash: str = "f3a9b4e1a0576c96",
    version: int = 7,
    title: str = "Buck Me",
    completion_pct: float = 13.86,
    unix_ts: int = 1797700957,
    is_autosave: bool = False,
    slot_index: int = 0,
    progress_flags: int = 0x16480B00,
    payload_bytes: Optional[bytes] = None,
    decrypted_meta: Optional[Dict] = None,
) -> Path:
    """Create a realistic VODKA v0.8.1 Connected Storage container directory on disk."""
    profile_dir = save_root / "0009000000000001" / "00000000-0000-0000-0000-00007952987a"
    ver_dir = profile_dir / f"{slot_id}~{slot_hash}" / f"v{version}"
    ver_dir.mkdir(parents=True, exist_ok=True)

    if decrypted_meta is not None:
        raw_payload = b"GTA6META" + json.dumps(decrypted_meta).encode("utf-8") + b"\x00"
        pad_len = (16 - (len(raw_payload) % 16)) % 16
        payload = raw_payload + (b"\x00" * pad_len)
        flags = 1  # unencrypted fixture
    elif payload_bytes is not None:
        payload = payload_bytes
        flags = 3
    else:
        # High-entropy deterministic pseudo-random payload simulating encrypted ASAV payload
        seed = f"{slot_id}:{version}:{title}:{unix_ts}".encode("utf-8")
        out = bytearray()
        state = zlib.crc32(seed) or 1
        for _ in range(2048):
            state = (1664525 * state + 1013904223) & 0xFFFFFFFF
            out.append((state >> 16) & 0xFF)
        payload = bytes(out)
        flags = 3

    hdr_sz = 0x170
    total_sz = hdr_sz + len(payload)
    comp_sz = len(payload)
    uncomp_sz = len(payload) * 3
    crc = zlib.crc32(payload) & 0xFFFFFFFF

    # Build 0x170-byte ASAV v2 header
    hdr = bytearray(hdr_sz)
    hdr[0:4] = b"ASAV"
    struct.pack_into("<IIIIIII", hdr, 4, 2, 1, flags, 0x180, hdr_sz, comp_sz, uncomp_sz)
    struct.pack_into("<Q", hdr, 0x20, unix_ts)
    title_utf16 = title.encode("utf-16-le")[:254]
    hdr[0x28 : 0x28 + len(title_utf16)] = title_utf16
    slot_ascii = slot_id.encode("ascii")[:39]
    hdr[0x128 : 0x128 + len(slot_ascii)] = slot_ascii
    auto_flag = 0x00010000 if is_autosave else 0
    struct.pack_into("<IIfII", hdr, 0x150, auto_flag, progress_flags, completion_pct, slot_index, crc)
    struct.pack_into("<Q", hdr, 0x168, total_sz)

    blob0 = bytes(hdr) + payload

    # Build 296-byte Blob 1 (Save Game Header)
    blob1 = bytearray(296)
    struct.pack_into("<IIQQIII", blob1, 0, 6, total_sz, 0x4996E71CB779D927, unix_ts, progress_flags, comp_sz, uncomp_sz)
    blob1[36 : 36 + len(title_utf16)] = title_utf16

    manifest = (
        _pack_len_str(slot_id)
        + _pack_len_str(slot_id)
        + _pack_len_str("Save Game Data")
        + _pack_len_str("Save Game Header")
    )

    (ver_dir / "0").write_bytes(blob0)
    (ver_dir / "1").write_bytes(bytes(blob1))
    (ver_dir / "blobs").write_bytes(struct.pack("<I", 2))
    (ver_dir / "manifest").write_bytes(manifest)

    return ver_dir
