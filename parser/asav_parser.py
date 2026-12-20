"""Read-only parser for GTA 6 PC (VODKA v0.8.1) Xbox Connected Storage & ASAV v2 saves.

Verified binary layout against live VODKA v0.8.1 saves:
- Container directory files:
    - `manifest`: 4 length-prefixed UTF-8 strings (containerName, displayName, blob0Name, blob1Name)
    - `blobs`: uint32 blob count (2)
    - `1` (Save Game Header, 296 bytes):
        +0x00 uint32 header_version (6)
        +0x04 uint32 blob0_size
        +0x08 uint64 header_hash
        +0x10 uint64 unix_timestamp
        +0x18 uint32 progress_flags
        +0x1C uint32 compressed_size
        +0x20 uint32 uncompressed_size
        +0x24 UTF-16LE title (256 bytes)
    - `0` (Save Game Data, `ASAV` v2):
        +0x00 char[4] magic = b"ASAV"
        +0x04 uint32 format_version (2)
        +0x08 uint32 save_type (1=Story Save, 2=Profile Settings, 3=Player)
        +0x0C uint32 flags (bit 0=present, bit 1=compressed/encrypted)
        +0x10 uint32 payload_aligned_offset (0x180)
        +0x14 uint32 header_size (0x170)
        +0x18 uint32 compressed_size
        +0x1C uint32 uncompressed_size
        +0x20 uint64 unix_timestamp
        +0x28 UTF-16LE display_title (256 bytes, e.g. "Buck Me", "(Autosave) Buck Me")
        +0x128 ASCII container_slot_name (40 bytes, e.g. "SARC0000", "SARC0015")
        +0x150 uint32 autosave_flags (0x00010000 => autosave)
        +0x154 uint32 progress_flags
        +0x158 float32 completion_pct (e.g. 13.86%)
        +0x15C uint32 slot_index (0..14 manual, 15 autosave)
        +0x160 uint32 internal_checksum
        +0x168 uint64 total_file_size
        +0x170 payload (high-entropy encrypted/compressed RAGE payload on v0.8.1 retail,
               OR optional plaintext JSON/struct block on decrypted/mock builds)
"""
from __future__ import annotations

import json
import math
import struct
from datetime import datetime, timezone
from pathlib import Path
from typing import List, Optional, Tuple

from parser.interface import ISaveParser, SaveInfoSnapshot

SAVE_TYPE_NAMES = {
    1: "Story Save",
    2: "Profile Settings",
    3: "Player Profile",
}


def _decode_utf16_z(buf: bytes) -> str:
    try:
        return buf.decode("utf-16-le", errors="ignore").split("\x00", 1)[0].strip()
    except Exception:
        return ""


def _decode_ascii_z(buf: bytes) -> str:
    try:
        return buf.split(b"\x00", 1)[0].decode("ascii", errors="ignore").strip()
    except Exception:
        return ""


def _parse_manifest(manifest_path: Path) -> List[str]:
    strings: List[str] = []
    if not manifest_path.is_file():
        return strings
    data = manifest_path.read_bytes()
    off = 0
    while off + 4 <= len(data):
        slen = struct.unpack_from("<I", data, off)[0]
        off += 4
        if slen == 0 or off + slen > len(data):
            break
        strings.append(data[off : off + slen].decode("utf-8", errors="ignore"))
        off += slen
    return strings


def _shannon_entropy(sample: bytes) -> float:
    if not sample:
        return 0.0
    counts = [0] * 256
    for b in sample:
        counts[b] += 1
    n = len(sample)
    return -sum((c / n) * math.log2(c / n) for c in counts if c)


class VodkaAsavParser(ISaveParser):
    """Read-only parser for VODKA v0.8.1 GTA 6 Connected Storage + ASAV v2 saves."""

    @property
    def name(self) -> str:
        return "VODKA v0.8.1 ASAV v2 Parser"

    def _locate_blobs(self, path: Path) -> Tuple[Optional[Path], Optional[Path], Optional[Path]]:
        """Return (blob0_asav, blob1_header, manifest)."""
        if path.is_dir():
            b0 = path / "0"
            b1 = path / "1"
            mf = path / "manifest"
            if b0.is_file():
                return b0, (b1 if b1.is_file() else None), (mf if mf.is_file() else None)
            # Also check if a single .sav/.asav file is inside the folder
            for child in sorted(path.iterdir()):
                if child.is_file() and child.name != "_save_manager_sidecar.json":
                    try:
                        with child.open("rb") as fh:
                            if fh.read(4) == b"ASAV":
                                return child, None, None
                    except OSError:
                        pass
            return None, None, None
        if path.is_file():
            return path, None, None
        return None, None, None

    def can_parse(self, path: Path, source_type: str = "vodka_container") -> bool:
        b0, _, _ = self._locate_blobs(path)
        if b0 is None or not b0.is_file():
            return False
        try:
            with b0.open("rb") as f:
                return f.read(4) == b"ASAV"
        except OSError:
            return False

    def parse(self, path: Path, source_type: str = "vodka_container") -> SaveInfoSnapshot:
        snap = SaveInfoSnapshot(parser_name=self.name)
        b0, b1, mf = self._locate_blobs(path)
        if b0 is None or not b0.is_file():
            snap.parse_warnings.append("ASAV blob not found.")
            return snap

        try:
            data0 = b0.read_bytes()
        except OSError as exc:
            snap.parse_warnings.append(f"Could not read ASAV blob: {exc}")
            return snap

        if len(data0) < 0x170 or data0[:4] != b"ASAV":
            snap.parse_warnings.append("File is too short or missing ASAV magic.")
            return snap

        # Parse ASAV v2 primary header
        ver, save_type, flags, aligned_off, hdr_sz, comp_sz, uncomp_sz = struct.unpack_from(
            "<IIIIIII", data0, 4
        )
        unix_ts = struct.unpack_from("<Q", data0, 0x20)[0]
        raw_title = _decode_utf16_z(data0[0x28:0x128])
        slot_name = _decode_ascii_z(data0[0x128:0x150])
        auto_flags, progress_flags, comp_pct, slot_idx, internal_crc = struct.unpack_from(
            "<IIfII", data0, 0x150
        )
        declared_total_sz = struct.unpack_from("<Q", data0, 0x168)[0]

        snap.asav_version = ver
        snap.save_type_label = SAVE_TYPE_NAMES.get(save_type, f"Type {save_type}")
        snap.format_label = f"ASAV v{ver} ({snap.save_type_label})"
        snap.compressed_size = comp_sz
        snap.uncompressed_size = uncomp_sz
        snap.container_slot_name = slot_name or None
        snap.slot_index = slot_idx
        snap.internal_checksum_hex = f"0x{internal_crc:08X}"
        snap.progress_flags_hex = f"0x{progress_flags:08X}"

        # Autosave detection: header flag 0x00010000, slot 15, or "(Autosave)" title prefix
        is_auto = bool((auto_flags & 0x00010000) or slot_idx == 15 or raw_title.startswith("(Autosave)"))
        snap.is_autosave = is_auto

        if 946684800 <= unix_ts <= 4102444800:  # 2000-01-01 .. 2100-01-01
            snap.save_timestamp = datetime.fromtimestamp(unix_ts, tz=timezone.utc).strftime(
                "%Y-%m-%dT%H:%M:%SZ"
            )

        if raw_title:
            clean_mission = raw_title
            if clean_mission.lower().startswith("(autosave)"):
                clean_mission = clean_mission[len("(autosave)"):].strip()
            snap.mission_name = raw_title
            snap.chapter_or_mission = clean_mission or raw_title

        # Sanity-check completion percentage float (0.0 .. 100.0)
        if not math.isnan(comp_pct) and not math.isinf(comp_pct) and 0.0 <= comp_pct <= 100.0:
            if save_type == 1:
                snap.completion_pct = round(float(comp_pct), 2)

        if declared_total_sz and declared_total_sz != len(data0):
            snap.parse_warnings.append(
                f"Header declared size {declared_total_sz} differs from actual {len(data0)} bytes."
            )

        # Parse companion Blob 1 (Save Game Header, 296 bytes) if present
        if b1 is not None:
            try:
                data1 = b1.read_bytes()
                if len(data1) >= 36:
                    h_ver, h_b0_sz, h_hash, h_ts, h_flags, h_comp, h_uncomp = struct.unpack_from(
                        "<IIQQIII", data1, 0
                    )
                    snap.header_hash_hex = f"0x{h_hash:016X}"
                    snap.raw_fields["blob1_version"] = h_ver
                    snap.raw_fields["blob1_blob0_size"] = h_b0_sz
                    if h_b0_sz != len(data0):
                        snap.parse_warnings.append(
                            f"Header blob1 size ({h_b0_sz}) != blob0 size ({len(data0)})."
                        )
            except OSError:
                pass

        # Parse Connected Storage manifest if present
        if mf is not None:
            mstrings = _parse_manifest(mf)
            if mstrings:
                snap.raw_fields["manifest_entries"] = mstrings

        # Inspect payload after hdr_sz (0x170)
        payload = data0[hdr_sz:] if hdr_sz < len(data0) else b""
        if payload:
            # Support optional plaintext JSON payload (for decrypted builds or unit tests)
            if payload.startswith(b"GTA6META{"):
                try:
                    end_idx = payload.find(b"\x00")
                    raw_json = payload[8:end_idx] if end_idx != -1 else payload[8:]
                    meta = json.loads(raw_json.decode("utf-8"))
                    self._apply_decrypted_gameplay_fields(snap, meta)
                    snap.is_encrypted_payload = False
                    return snap
                except Exception:
                    pass

            ent = _shannon_entropy(payload[:4096])
            snap.raw_fields["payload_entropy_bits"] = round(ent, 4)
            if (flags & 0x2) and ent > 7.5:
                snap.is_encrypted_payload = True
                snap.parse_warnings.append(
                    "ASAV v2 inner gameplay payload is encrypted/compressed on VODKA v0.8.1; "
                    "deep gameplay fields (money, playtime, location, vehicles, outfits) show as Unavailable."
                )

        return snap

    @staticmethod
    def _apply_decrypted_gameplay_fields(snap: SaveInfoSnapshot, meta: dict) -> None:
        if "money" in meta and meta["money"] is not None:
            snap.money = int(meta["money"])
        if "in_game_location" in meta and meta["in_game_location"]:
            snap.in_game_location = str(meta["in_game_location"])
        if "playtime_seconds" in meta and meta["playtime_seconds"] is not None:
            snap.playtime_seconds = int(meta["playtime_seconds"])
        if "wanted_status" in meta and meta["wanted_status"]:
            snap.wanted_status = str(meta["wanted_status"])
        if "garage_vehicles" in meta and isinstance(meta["garage_vehicles"], list):
            snap.garage_vehicles = [str(v) for v in meta["garage_vehicles"]]
        if "outfit_loadout" in meta and meta["outfit_loadout"]:
            snap.outfit_loadout = str(meta["outfit_loadout"])
        if "chapter_or_mission" in meta and meta["chapter_or_mission"]:
            snap.chapter_or_mission = str(meta["chapter_or_mission"])
