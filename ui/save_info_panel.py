"""Persistent Extended Save Info side panel (Phase 2 Read-Only Parser View)."""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk
from typing import Callable, Dict, Optional

from core.models import ChecksumStatus, DEFAULT_TAG_COLORS, SaveRecord
from parser.interface import UNAVAILABLE_LABEL, SaveInfoSnapshot
from ui.theme import COLORS, FONTS


def _fmt_bytes(n: Optional[int]) -> str:
    if n is None:
        return UNAVAILABLE_LABEL
    if n < 1024:
        return f"{n} B"
    if n < 1024 * 1024:
        return f"{n / 1024:.1f} KB"
    return f"{n / (1024 * 1024):.2f} MB"


class SaveInfoPanel(tk.Frame):
    """Persistent right-hand inspector displaying Core Info + Parsed Gameplay Snapshot."""

    def __init__(
        self,
        parent: tk.Misc,
        *,
        on_load: Callable[[str], None],
        on_verify: Callable[[str], None],
        on_favorite: Callable[[str], None],
        on_lock: Callable[[str], None],
        on_edit: Callable[[str], None],
        on_export: Callable[[str], None],
        on_delete: Callable[[str], None],
    ):
        super().__init__(parent, bg=COLORS["surface"], width=395)
        self.pack_propagate(False)

        self._current_id: Optional[str] = None
        self._callbacks = {
            "load": on_load,
            "verify": on_verify,
            "favorite": on_favorite,
            "lock": on_lock,
            "edit": on_edit,
            "export": on_export,
            "delete": on_delete,
        }

        # Header
        hdr = tk.Frame(self, bg=COLORS["surface_alt"], padx=14, pady=10)
        hdr.pack(fill="x")
        tk.Label(hdr, text="EXTENDED SAVE INFO", bg=COLORS["surface_alt"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w")
        self._title_lbl = tk.Label(
            hdr,
            text="Select a save slot",
            bg=COLORS["surface_alt"],
            fg=COLORS["text"],
            font=FONTS["h2"],
            anchor="w",
            wraplength=325,
            justify="left",
        )
        self._title_lbl.pack(fill="x", pady=(2, 0))
        self._badges_frame = tk.Frame(hdr, bg=COLORS["surface_alt"])
        self._badges_frame.pack(fill="x", pady=(6, 0))

        # Action bar
        act = tk.Frame(self, bg=COLORS["surface"], padx=12, pady=8)
        act.pack(fill="x")
        self._btn_load = ttk.Button(act, text="Load / Swap", style="Accent.TButton", command=lambda: self._fire("load"))
        self._btn_load.pack(side="left", fill="x", expand=True, padx=(0, 4))
        self._btn_fav = ttk.Button(act, text="★ Fav", command=lambda: self._fire("favorite"))
        self._btn_fav.pack(side="left", padx=2)
        self._btn_lock = ttk.Button(act, text="🔒 Lock", command=lambda: self._fire("lock"))
        self._btn_lock.pack(side="left", padx=2)

        act2 = tk.Frame(self, bg=COLORS["surface"], padx=12)
        act2.pack(fill="x", pady=(0, 8))
        self._btn_edit = ttk.Button(act2, text="Edit Notes/Tags", command=lambda: self._fire("edit"))
        self._btn_edit.pack(side="left", fill="x", expand=True, padx=(0, 4))
        self._btn_verify = ttk.Button(act2, text="Verify SHA", command=lambda: self._fire("verify"))
        self._btn_verify.pack(side="left", padx=2)
        self._btn_export = ttk.Button(act2, text="Export", command=lambda: self._fire("export"))
        self._btn_export.pack(side="left", padx=2)
        self._btn_del = ttk.Button(act2, text="Del", style="Danger.TButton", command=lambda: self._fire("delete"))
        self._btn_del.pack(side="left", padx=(2, 0))

        ttk.Separator(self, orient="horizontal").pack(fill="x")

        # Scrollable info body
        canvas = tk.Canvas(self, bg=COLORS["surface"], highlightthickness=0)
        sb = ttk.Scrollbar(self, orient="vertical", command=canvas.yview)
        self._scroll_inner = tk.Frame(canvas, bg=COLORS["surface"], padx=14, pady=10)
        self._scroll_inner.bind(
            "<Configure>", lambda _e: canvas.configure(scrollregion=canvas.bbox("all"))
        )
        canvas.create_window((0, 0), window=self._scroll_inner, anchor="nw", width=372)
        canvas.configure(yscrollcommand=sb.set)
        canvas.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")

        self._value_labels: Dict[str, tk.Label] = {}
        self._build_section("CORE METADATA", [
            ("slot", "Slot / Source"),
            ("category", "Category"),
            ("timestamp", "Saved (UTC)"),
            ("size", "Archive Size"),
            ("checksum", "SHA-256 Status"),
            ("digest", "SHA-256 Digest"),
            ("format", "Save Format"),
            ("backup_path", "Archive Path"),
        ])
        self._build_section("GAMEPLAY SNAPSHOT (READ-ONLY)", [
            ("mission", "Chapter / Mission"),
            ("completion", "Completion %"),
            ("money", "Money / Cash"),
            ("location", "Location / Safehouse"),
            ("playtime", "Total Playtime"),
            ("wanted", "Wanted / Status"),
            ("garage", "Garage Vehicles"),
            ("outfit", "Outfit / Loadout"),
            ("uncomp", "Uncompressed Size"),
            ("prog_flags", "Progress Flags"),
            ("internal_crc", "ASAV Checksum"),
        ])

        # Tags section
        tk.Label(
            self._scroll_inner, text="TAGS", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]
        ).pack(anchor="w", pady=(10, 4))
        self._tags_wrap = tk.Frame(self._scroll_inner, bg=COLORS["surface"])
        self._tags_wrap.pack(fill="x", pady=(0, 8))

        # Notes section
        tk.Label(
            self._scroll_inner, text="NOTES", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]
        ).pack(anchor="w", pady=(6, 4))
        self._notes_lbl = tk.Label(
            self._scroll_inner,
            text="No notes attached.",
            bg=COLORS["surface_alt"],
            fg=COLORS["text_muted"],
            font=FONTS["small"],
            anchor="nw",
            justify="left",
            wraplength=310,
            padx=8,
            pady=6,
        )
        self._notes_lbl.pack(fill="x")

        # Parser notice
        self._notice_lbl = tk.Label(
            self._scroll_inner,
            text="",
            bg=COLORS["surface"],
            fg=COLORS["text_dim"],
            font=FONTS["small"],
            anchor="w",
            justify="left",
            wraplength=315,
        )
        self._notice_lbl.pack(fill="x", pady=(10, 4))

        self.clear()

    def _build_section(self, heading: str, rows: list[tuple[str, str]]) -> None:
        tk.Label(
            self._scroll_inner, text=heading, bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]
        ).pack(anchor="w", pady=(8, 4))
        box = tk.Frame(self._scroll_inner, bg=COLORS["surface_alt"], padx=8, pady=6)
        box.pack(fill="x")
        for key, label in rows:
            row = tk.Frame(box, bg=COLORS["surface_alt"])
            row.pack(fill="x", pady=2)
            tk.Label(
                row,
                text=label,
                width=19,
                anchor="w",
                bg=COLORS["surface_alt"],
                fg=COLORS["text_muted"],
                font=FONTS["small"],
            ).pack(side="left", anchor="n")
            val_lbl = tk.Label(
                row,
                text="—",
                anchor="w",
                bg=COLORS["surface_alt"],
                fg=COLORS["text"],
                font=FONTS["small"],
                wraplength=195,
                justify="left",
            )
            val_lbl.pack(side="left", fill="x", expand=True)
            self._value_labels[key] = val_lbl

    def _fire(self, action: str) -> None:
        if self._current_id:
            self._callbacks[action](self._current_id)

    def clear(self) -> None:
        self._current_id = None
        self._title_lbl.configure(text="Select a save slot")
        for w in self._badges_frame.winfo_children():
            w.destroy()
        for lbl in self._value_labels.values():
            lbl.configure(text="—", fg=COLORS["text_muted"])
        for w in self._tags_wrap.winfo_children():
            w.destroy()
        self._notes_lbl.configure(text="Select a save to inspect extended Save Info.")
        self._notice_lbl.configure(text="")
        for btn in (self._btn_load, self._btn_fav, self._btn_lock, self._btn_edit, self._btn_verify, self._btn_export, self._btn_del):
            btn.configure(state="disabled")

    def show_record(self, rec: SaveRecord, info: SaveInfoSnapshot, full_archive_path: str) -> None:
        self._current_id = rec.id
        self._title_lbl.configure(text=f"{rec.slot_label}  {rec.custom_name}")

        # Enable buttons
        for btn in (self._btn_fav, self._btn_lock, self._btn_edit, self._btn_verify, self._btn_export, self._btn_del):
            btn.configure(state="normal")
        self._btn_load.configure(state="disabled" if rec.is_deleted else "normal")
        self._btn_fav.configure(text="★ Unfav" if rec.is_favorite else "☆ Fav")
        self._btn_lock.configure(text="🔓 Unlock" if rec.is_locked else "🔒 Lock")

        # Badges
        for w in self._badges_frame.winfo_children():
            w.destroy()
        if rec.is_favorite:
            tk.Label(self._badges_frame, text="★ FAVORITE", bg="#422006", fg=COLORS["gold"], font=FONTS["small"], padx=6, pady=2).pack(side="left", padx=(0, 4))
        if rec.is_locked:
            tk.Label(self._badges_frame, text="🔒 LOCKED", bg="#1E3A5F", fg=COLORS["cyan"], font=FONTS["small"], padx=6, pady=2).pack(side="left", padx=(0, 4))
        chk_bg = "#14532D" if rec.checksum_status == ChecksumStatus.VERIFIED.value else "#7F1D1D"
        chk_fg = COLORS["green"] if rec.checksum_status == ChecksumStatus.VERIFIED.value else COLORS["red"]
        tk.Label(self._badges_frame, text=f"SHA-256: {rec.checksum_status}", bg=chk_bg, fg=chk_fg, font=FONTS["small"], padx=6, pady=2).pack(side="left")

        def set_val(k: str, text: str, fg: Optional[str] = None) -> None:
            is_unavail = text == UNAVAILABLE_LABEL
            self._value_labels[k].configure(
                text=text,
                fg=fg or (COLORS["text_dim"] if is_unavail else COLORS["text"]),
            )

        ver_str = f" ({rec.container_version})" if rec.container_version else ""
        set_val("slot", f"{rec.slot_label} • {rec.original_slot_id}{ver_str}")
        set_val("category", rec.category)
        set_val("timestamp", rec.save_timestamp)
        set_val("size", f"{_fmt_bytes(rec.size_bytes)} ({len(rec.files)} files)")
        set_val("checksum", rec.checksum_status, chk_fg)
        set_val("digest", rec.bundle_sha256[:20] + "…")
        set_val("format", info.format_label)
        set_val("backup_path", full_archive_path)

        set_val("mission", info.chapter_or_mission or rec.mission_name or UNAVAILABLE_LABEL)
        set_val("completion", info.format_completion(), COLORS["green"] if info.completion_pct is not None else None)
        money_txt = info.format_money()
        mb = info.raw_fields.get("money_breakdown")
        if info.money is not None and isinstance(mb, dict):
            parts = []
            if mb.get("pocket"):
                parts.append(f"Cash ${mb['pocket']:,}")
            if mb.get("bank"):
                parts.append(f"Bank ${mb['bank']:,}")
            if mb.get("stash"):
                parts.append(f"Stash ${mb['stash']:,}")
            if mb.get("savings"):
                parts.append(f"Savings ${mb['savings']:,}")
            if parts:
                money_txt = f"{money_txt} ({', '.join(parts)})"
        set_val("money", money_txt, COLORS["green"] if info.money is not None else None)
        set_val("location", info.in_game_location or rec.in_game_location or UNAVAILABLE_LABEL)
        set_val("playtime", info.format_playtime())
        set_val("wanted", info.wanted_status or UNAVAILABLE_LABEL)
        set_val("garage", info.format_garage())
        set_val("outfit", info.outfit_loadout or UNAVAILABLE_LABEL)
        set_val("uncomp", _fmt_bytes(info.uncompressed_size))
        set_val("prog_flags", info.progress_flags_hex or UNAVAILABLE_LABEL)
        set_val("internal_crc", info.internal_checksum_hex or UNAVAILABLE_LABEL)

        # Tags
        for w in self._tags_wrap.winfo_children():
            w.destroy()
        if rec.tags:
            for tag in rec.tags:
                c = DEFAULT_TAG_COLORS.get(tag, COLORS["cyan"])
                tk.Label(
                    self._tags_wrap,
                    text=tag,
                    bg=COLORS["surface_alt"],
                    fg=c,
                    font=FONTS["small"],
                    padx=7,
                    pady=2,
                    highlightthickness=1,
                    highlightbackground=c,
                ).pack(side="left", padx=(0, 5), pady=2)
        else:
            tk.Label(self._tags_wrap, text="No tags", bg=COLORS["surface"], fg=COLORS["text_dim"], font=FONTS["small"]).pack(anchor="w")

        self._notes_lbl.configure(
            text=rec.notes if rec.notes else "No notes attached.",
            fg=COLORS["text"] if rec.notes else COLORS["text_dim"],
        )

        if info.parse_warnings:
            self._notice_lbl.configure(text="ℹ " + " ".join(info.parse_warnings))
        else:
            self._notice_lbl.configure(text=f"Parsed read-only via {info.parser_name}")
