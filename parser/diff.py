"""Side-by-side Save Compare / Diff engine for GTA 6 Enhanced Save Manager."""
from __future__ import annotations

from dataclasses import dataclass, field
from datetime import datetime, timezone
from typing import List, Optional

from core.models import SaveRecord
from parser.interface import UNAVAILABLE_LABEL, SaveInfoSnapshot


@dataclass
class SaveDiffRow:
    field_name: str
    left_value: str
    right_value: str
    delta: str
    changed: bool


@dataclass
class SaveDiffSummary:
    left_label: str
    right_label: str
    identical_bytes: bool
    rows: List[SaveDiffRow] = field(default_factory=list)


def _parse_iso(ts: Optional[str]) -> Optional[datetime]:
    if not ts:
        return None
    try:
        dt = datetime.fromisoformat(ts.replace("Z", "+00:00"))
        if dt.tzinfo is None:
            dt = dt.replace(tzinfo=timezone.utc)
        return dt
    except ValueError:
        return None


def _fmt_duration_delta(seconds: int) -> str:
    sign = "+" if seconds >= 0 else "-"
    s = abs(seconds)
    days, rem = divmod(s, 86400)
    hrs, rem = divmod(rem, 3600)
    mins, secs = divmod(rem, 60)
    parts = []
    if days:
        parts.append(f"{days}d")
    if hrs or days:
        parts.append(f"{hrs}h")
    if mins or hrs or days:
        parts.append(f"{mins}m")
    parts.append(f"{secs}s")
    return f"{sign}{' '.join(parts)}"


def _fmt_bytes(n: Optional[int]) -> str:
    if n is None:
        return UNAVAILABLE_LABEL
    if n < 1024:
        return f"{n} B"
    if n < 1024 * 1024:
        return f"{n / 1024:.1f} KB"
    return f"{n / (1024 * 1024):.2f} MB"


def compare_saves(
    left_rec: SaveRecord,
    left_info: SaveInfoSnapshot,
    right_rec: SaveRecord,
    right_info: SaveInfoSnapshot,
) -> SaveDiffSummary:
    """Produce a structured side-by-side comparison between Save A (left) and Save B (right)."""
    rows: List[SaveDiffRow] = []

    def add_row(name: str, lv: str, rv: str, delta: str = "", changed: Optional[bool] = None) -> None:
        is_changed = (lv != rv) if changed is None else changed
        if not delta:
            delta = "Changed" if is_changed else "Same"
        rows.append(SaveDiffRow(name, lv, rv, delta, is_changed))

    # Timestamp delta
    dt_l = _parse_iso(left_rec.save_timestamp)
    dt_r = _parse_iso(right_rec.save_timestamp)
    ts_delta = "—"
    if dt_l and dt_r:
        ts_delta = _fmt_duration_delta(int((dt_r - dt_l).total_seconds()))
    add_row("Save Timestamp (UTC)", left_rec.save_timestamp, right_rec.save_timestamp, ts_delta)

    # Category & Slot
    add_row("Category", left_rec.category, right_rec.category)
    add_row("Source Slot", left_rec.original_slot_id, right_rec.original_slot_id)

    # Mission / Chapter
    m_l = left_info.chapter_or_mission or left_rec.mission_name or UNAVAILABLE_LABEL
    m_r = right_info.chapter_or_mission or right_rec.mission_name or UNAVAILABLE_LABEL
    add_row("Chapter / Last Mission", m_l, m_r, "New Mission" if m_l != m_r else "Same")

    # Completion %
    c_l = left_info.completion_pct if left_info.completion_pct is not None else left_rec.completion_pct
    c_r = right_info.completion_pct if right_info.completion_pct is not None else right_rec.completion_pct
    c_delta = "—"
    if c_l is not None and c_r is not None:
        diff_c = c_r - c_l
        c_delta = f"{diff_c:+.2f}%"
    add_row(
        "Completion %",
        f"{c_l:.2f}%" if c_l is not None else UNAVAILABLE_LABEL,
        f"{c_r:.2f}%" if c_r is not None else UNAVAILABLE_LABEL,
        c_delta,
        changed=(c_l != c_r),
    )

    # Money / Cash
    mon_l = left_info.money if left_info.money is not None else left_rec.money
    mon_r = right_info.money if right_info.money is not None else right_rec.money
    mon_delta = "—"
    if mon_l is not None and mon_r is not None:
        d = mon_r - mon_l
        mon_delta = f"{'+' if d >= 0 else '-'}${abs(d):,}"
    add_row(
        "Money / Cash",
        f"${mon_l:,}" if mon_l is not None else UNAVAILABLE_LABEL,
        f"${mon_r:,}" if mon_r is not None else UNAVAILABLE_LABEL,
        mon_delta,
        changed=(mon_l != mon_r),
    )

    # Playtime
    pt_l = left_info.playtime_seconds if left_info.playtime_seconds is not None else left_rec.playtime_seconds
    pt_r = right_info.playtime_seconds if right_info.playtime_seconds is not None else right_rec.playtime_seconds
    pt_delta = _fmt_duration_delta(pt_r - pt_l) if (pt_l is not None and pt_r is not None) else "—"
    add_row("Playtime", left_info.format_playtime(), right_info.format_playtime(), pt_delta, changed=(pt_l != pt_r))

    # Location / Safehouse
    loc_l = left_info.in_game_location or left_rec.in_game_location or UNAVAILABLE_LABEL
    loc_r = right_info.in_game_location or right_rec.in_game_location or UNAVAILABLE_LABEL
    add_row("Location / Safehouse", loc_l, loc_r)

    # Wanted / Status
    add_row(
        "Wanted / Status",
        left_info.wanted_status or UNAVAILABLE_LABEL,
        right_info.wanted_status or UNAVAILABLE_LABEL,
    )

    # Garage Vehicles
    add_row("Garage Vehicles", left_info.format_garage(), right_info.format_garage())

    # Outfit / Loadout
    add_row(
        "Active Outfit / Loadout",
        left_info.outfit_loadout or UNAVAILABLE_LABEL,
        right_info.outfit_loadout or UNAVAILABLE_LABEL,
    )

    # File size & Uncompressed Payload size
    sz_delta = right_rec.size_bytes - left_rec.size_bytes
    add_row(
        "Archive Size",
        _fmt_bytes(left_rec.size_bytes),
        _fmt_bytes(right_rec.size_bytes),
        f"{sz_delta:+,} B",
        changed=(sz_delta != 0),
    )

    u_l = left_info.uncompressed_size
    u_r = right_info.uncompressed_size
    u_delta = f"{u_r - u_l:+,} B" if (u_l is not None and u_r is not None) else "—"
    add_row(
        "Uncompressed Payload",
        _fmt_bytes(u_l),
        _fmt_bytes(u_r),
        u_delta,
        changed=(u_l != u_r),
    )

    # Progress Flags
    add_row(
        "Progression Flags",
        left_info.progress_flags_hex or UNAVAILABLE_LABEL,
        right_info.progress_flags_hex or UNAVAILABLE_LABEL,
    )

    # Tags & Notes
    add_row(
        "Tags",
        ", ".join(left_rec.tags) or "None",
        ", ".join(right_rec.tags) or "None",
    )
    add_row(
        "SHA-256 Digest",
        left_rec.bundle_sha256[:16] + "...",
        right_rec.bundle_sha256[:16] + "...",
        "Identical" if left_rec.bundle_sha256 == right_rec.bundle_sha256 else "Different",
        changed=(left_rec.bundle_sha256 != right_rec.bundle_sha256),
    )

    return SaveDiffSummary(
        left_label=f"{left_rec.slot_label} — {left_rec.custom_name}",
        right_label=f"{right_rec.slot_label} — {right_rec.custom_name}",
        identical_bytes=(left_rec.bundle_sha256 == right_rec.bundle_sha256),
        rows=rows,
    )
