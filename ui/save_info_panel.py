"""V3 Redesigned Persistent Extended Save Inspector with KPI tiles, completion progress bar,
clear primary/secondary action hierarchy, tooltips, and supporting text.
"""
from __future__ import annotations

import tkinter as tk
from pathlib import Path
from tkinter import ttk
from typing import Callable, Dict, Optional

from core.models import ChecksumStatus, DEFAULT_TAG_COLORS, SaveRecord
from parser.interface import UNAVAILABLE_LABEL, SaveInfoSnapshot
from ui.theme import COLORS, FONTS, open_in_explorer
from ui.tooltips import add_tooltip, build_kpi_tile


def _fmt_bytes(n: Optional[int]) -> str:
    if n is None:
        return UNAVAILABLE_LABEL
    if n < 1024:
        return f"{n} B"
    if n < 1024 * 1024:
        return f"{n / 1024:.1f} KB"
    return f"{n / (1024 * 1024):.2f} MB"


class SaveInfoPanel(tk.Frame):
    """Right-hand UX Save Inspector organized by visual priority: Hero -> Primary Load -> KPIs -> Details."""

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
        super().__init__(
            parent,
            bg=COLORS["surface"],
            width=408,
            highlightthickness=1,
            highlightbackground=COLORS["border"],
        )
        self.pack_propagate(False)

        self._current_id: Optional[str] = None
        self._current_archive_path: str = ""
        self._callbacks = {
            "load": on_load,
            "verify": on_verify,
            "favorite": on_favorite,
            "lock": on_lock,
            "edit": on_edit,
            "export": on_export,
            "delete": on_delete,
        }

        # --- 1. Hero Header ---
        hdr = tk.Frame(self, bg=COLORS["surface_alt"], padx=14, pady=12)
        hdr.pack(fill="x")
        top_meta = tk.Frame(hdr, bg=COLORS["surface_alt"])
        top_meta.pack(fill="x")
        self._slot_pill = tk.Label(
            top_meta, text="SAVE INSPECTOR", bg="#261B33", fg=COLORS["cyan"], font=("Segoe UI Semibold", 8), padx=7, pady=2
        )
        self._slot_pill.pack(side="left")
        self._sha_pill = tk.Label(
            top_meta, text="", bg=COLORS["surface_alt"], fg=COLORS["text_muted"], font=("Segoe UI Semibold", 8), padx=6, pady=2
        )
        self._sha_pill.pack(side="right")

        self._title_lbl = tk.Label(
            hdr,
            text="Select a save to inspect",
            bg=COLORS["surface_alt"],
            fg=COLORS["text"],
            font=FONTS["h2"],
            anchor="w",
            wraplength=372,
            justify="left",
        )
        self._title_lbl.pack(fill="x", pady=(6, 2))
        self._subtitle_lbl = tk.Label(
            hdr,
            text="Click any save in the library to view decoded gameplay stats, verify SHA-256, or load it safely.",
            bg=COLORS["surface_alt"],
            fg=COLORS["text_muted"],
            font=FONTS["small"],
            anchor="w",
            wraplength=372,
            justify="left",
        )
        self._subtitle_lbl.pack(fill="x")

        # Completion progress bar inside hero
        prog_wrap = tk.Frame(hdr, bg=COLORS["surface_alt"])
        prog_wrap.pack(fill="x", pady=(8, 0))
        self._comp_bar_bg = tk.Frame(prog_wrap, bg=COLORS["bg"], height=7)
        self._comp_bar_bg.pack(fill="x")
        self._comp_bar_fill = tk.Frame(self._comp_bar_bg, bg=COLORS["green"], height=7, width=0)
        self._comp_bar_fill.place(x=0, y=0, relheight=1.0, relwidth=0.0)
        add_tooltip(self._comp_bar_bg, "Story completion percentage decoded directly from the GTA 6 ASAV v2 save header.")

        self._badges_frame = tk.Frame(hdr, bg=COLORS["surface_alt"])
        self._badges_frame.pack(fill="x", pady=(6, 0))

        # --- 2. Primary CTA + Secondary Action Strip ---
        cta_box = tk.Frame(self, bg=COLORS["surface"], padx=14, pady=10)
        cta_box.pack(fill="x")

        self._btn_load = ttk.Button(
            cta_box,
            text="▶  Load Into Game (Safe Atomic Swap)",
            style="Accent.TButton",
            command=lambda: self._fire("load"),
        )
        self._btn_load.pack(fill="x")
        add_tooltip(
            self._btn_load,
            "Safely activates this archived save inside GTA 6. Automatically backs up your currently active live save with SHA-256 first, verifies staged files, and swaps atomically. You can undo anytime with 'Undo Last Load'.",
        )
        tk.Label(
            cta_box,
            text="Auto-backs up your current live save first • Undo available after swap",
            bg=COLORS["surface"],
            fg=COLORS["text_dim"],
            font=("Segoe UI", 7),
        ).pack(anchor="center", pady=(3, 8))

        row_a = tk.Frame(cta_box, bg=COLORS["surface"])
        row_a.pack(fill="x", pady=(0, 4))
        self._btn_fav = ttk.Button(row_a, text="☆ Favorite", command=lambda: self._fire("favorite"))
        self._btn_fav.pack(side="left", fill="x", expand=True, padx=(0, 4))
        add_tooltip(self._btn_fav, "Pin this save to Favorites and lock it against autosave rotation or accidental deletion.")

        self._btn_lock = ttk.Button(row_a, text="🔒 Lock", command=lambda: self._fire("lock"))
        self._btn_lock.pack(side="left", fill="x", expand=True, padx=(0, 4))
        add_tooltip(self._btn_lock, "Prevent this save from being evicted by rotating autosaves or deleted without unlocking.")

        self._btn_edit = ttk.Button(row_a, text="✎ Notes/Tags", command=lambda: self._fire("edit"))
        self._btn_edit.pack(side="left", fill="x", expand=True)
        add_tooltip(self._btn_edit, "Rename this save, change its category, attach notes, or add color-coded tags (stored in sidecar DB only; raw save bytes are never touched).")

        row_b = tk.Frame(cta_box, bg=COLORS["surface"])
        row_b.pack(fill="x")
        self._btn_verify = ttk.Button(row_b, text="✓ Verify", command=lambda: self._fire("verify"))
        self._btn_verify.pack(side="left", fill="x", expand=True, padx=(0, 4))
        add_tooltip(self._btn_verify, "Recompute SHA-256 checksums for every file in this archive to confirm zero bit-rot or corruption.")

        self._btn_export = ttk.Button(row_b, text="⬇ Export .zip", command=lambda: self._fire("export"))
        self._btn_export.pack(side="left", fill="x", expand=True, padx=(0, 4))
        add_tooltip(self._btn_export, "Export this save and its metadata into a portable, SHA-256 verified .zip bundle.")

        self._btn_open_dir = ttk.Button(row_b, text="📂 Folder", command=self._open_archive_folder)
        self._btn_open_dir.pack(side="left", fill="x", expand=True, padx=(0, 4))
        add_tooltip(self._btn_open_dir, "Open this save's archive folder directly in Windows File Explorer.")

        self._btn_del = ttk.Button(row_b, text="🗑", width=4, style="Danger.TButton", command=lambda: self._fire("delete"))
        self._btn_del.pack(side="left")
        add_tooltip(self._btn_del, "Move this save to the Restore Bin (requires confirmation; kept up to 30 days / last 20 deletes).")

        ttk.Separator(self, orient="horizontal").pack(fill="x")

        # --- 3. Scrollable Inspector Content ---
        canvas = tk.Canvas(self, bg=COLORS["surface"], highlightthickness=0)
        sb = ttk.Scrollbar(self, orient="vertical", command=canvas.yview)
        self._scroll_inner = tk.Frame(canvas, bg=COLORS["surface"], padx=14, pady=10)
        self._scroll_inner.bind("<Configure>", lambda _e: canvas.configure(scrollregion=canvas.bbox("all")))
        canvas.create_window((0, 0), window=self._scroll_inner, anchor="nw", width=380)
        canvas.configure(yscrollcommand=sb.set)
        canvas.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")

        # 2x2 KPI Stat Grid
        tk.Label(
            self._scroll_inner, text="GAMEPLAY SNAPSHOT (READ-ONLY)", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]
        ).pack(anchor="w", pady=(0, 6))

        kpi_grid = tk.Frame(self._scroll_inner, bg=COLORS["surface"])
        kpi_grid.pack(fill="x", pady=(0, 8))
        kpi_grid.columnconfigure(0, weight=1, uniform="kpi")
        kpi_grid.columnconfigure(1, weight=1, uniform="kpi")

        t_money, self._kpi_money = build_kpi_tile(
            kpi_grid, "Money / Cash", "—", accent=COLORS["green"],
            tooltip="Total story funds decoded read-only from JSAV stats (Pocket Cash + BuckMe Bank + Stash + Family Savings).",
        )
        t_money.grid(row=0, column=0, sticky="nsew", padx=(0, 4), pady=(0, 6))

        t_play, self._kpi_playtime = build_kpi_tile(
            kpi_grid, "Total Playtime", "—", accent=COLORS["cyan"],
            tooltip="Cumulative story mode playtime decoded from totalplayingtimems.",
        )
        t_play.grid(row=0, column=1, sticky="nsew", padx=(4, 0), pady=(0, 6))

        t_loc, self._kpi_location = build_kpi_tile(
            kpi_grid, "Location", "—", accent=COLORS["text"],
            tooltip="Leonida map region and exact (X, Y) world coordinates from PlayerPed.",
        )
        t_loc.grid(row=1, column=0, sticky="nsew", padx=(0, 4))

        t_stat, self._kpi_status = build_kpi_tile(
            kpi_grid, "Health / Clock", "—", accent=COLORS["gold"],
            tooltip="Active protagonist health, armor, wanted status, and in-game clock time.",
        )
        t_stat.grid(row=1, column=1, sticky="nsew", padx=(4, 0))

        self._value_labels: Dict[str, tk.Label] = {}
        self._build_kv_card("VEHICLES, OUTFITS & PROGRESS", [
            ("mission", "Chapter / Mission"),
            ("money_detail", "Funds Breakdown"),
            ("garage", "Garage Vehicles"),
            ("outfit", "Outfits / Loadout"),
        ])

        # Tags & Notes
        tk.Label(self._scroll_inner, text="TAGS & NOTES", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(10, 4))
        self._tags_wrap = tk.Frame(self._scroll_inner, bg=COLORS["surface"])
        self._tags_wrap.pack(fill="x", pady=(0, 6))

        self._notes_lbl = tk.Label(
            self._scroll_inner,
            text="No notes attached.",
            bg=COLORS["surface_alt"],
            fg=COLORS["text_muted"],
            font=FONTS["small"],
            anchor="nw",
            justify="left",
            wraplength=346,
            padx=10,
            pady=8,
        )
        self._notes_lbl.pack(fill="x")

        self._build_kv_card("TECHNICAL & INTEGRITY DETAILS", [
            ("slot", "Slot / Source"),
            ("timestamp", "Saved (UTC)"),
            ("format", "Binary Format"),
            ("size", "Archive Size"),
            ("uncomp", "Uncompressed JSAV"),
            ("digest", "SHA-256 Digest"),
            ("internal_crc", "ASAV Checksum"),
            ("backup_path", "Archive Path"),
        ])

        self._notice_lbl = tk.Label(
            self._scroll_inner,
            text="",
            bg=COLORS["surface"],
            fg=COLORS["text_dim"],
            font=("Segoe UI", 7),
            anchor="w",
            justify="left",
            wraplength=355,
        )
        self._notice_lbl.pack(fill="x", pady=(8, 4))

        self.clear()

    def _build_kv_card(self, heading: str, rows: list[tuple[str, str]]) -> None:
        tk.Label(self._scroll_inner, text=heading, bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(10, 4))
        box = tk.Frame(self._scroll_inner, bg=COLORS["surface_alt"], padx=10, pady=7)
        box.pack(fill="x")
        for key, label in rows:
            row = tk.Frame(box, bg=COLORS["surface_alt"])
            row.pack(fill="x", pady=2)
            tk.Label(
                row, text=label, width=17, anchor="w", bg=COLORS["surface_alt"], fg=COLORS["text_muted"], font=FONTS["small"]
            ).pack(side="left", anchor="n")
            val_lbl = tk.Label(
                row,
                text="—",
                anchor="w",
                bg=COLORS["surface_alt"],
                fg=COLORS["text"],
                font=FONTS["small"],
                wraplength=205,
                justify="left",
            )
            val_lbl.pack(side="left", fill="x", expand=True)
            self._value_labels[key] = val_lbl

    def _fire(self, action: str) -> None:
        if self._current_id:
            self._callbacks[action](self._current_id)

    def _open_archive_folder(self) -> None:
        if self._current_archive_path:
            open_in_explorer(Path(self._current_archive_path))

    def clear(self) -> None:
        self._current_id = None
        self._current_archive_path = ""
        self._slot_pill.configure(text="SAVE INSPECTOR")
        self._sha_pill.configure(text="", bg=COLORS["surface_alt"])
        self._title_lbl.configure(text="Select a save to inspect")
        self._subtitle_lbl.configure(
            text="Click any save in the library to view decoded stats, compare, or load it safely."
        )
        self._comp_bar_fill.place(x=0, y=0, relheight=1.0, relwidth=0.0)
        for w in self._badges_frame.winfo_children():
            w.destroy()
        for kpi in (self._kpi_money, self._kpi_playtime, self._kpi_location, self._kpi_status):
            kpi.configure(text="—")
        for lbl in self._value_labels.values():
            lbl.configure(text="—", fg=COLORS["text_muted"])
        for w in self._tags_wrap.winfo_children():
            w.destroy()
        self._notes_lbl.configure(text="No save selected.", fg=COLORS["text_dim"])
        self._notice_lbl.configure(text="")
        for btn in (
            self._btn_load, self._btn_fav, self._btn_lock, self._btn_edit,
            self._btn_verify, self._btn_export, self._btn_open_dir, self._btn_del,
        ):
            btn.configure(state="disabled")

    def show_record(self, rec: SaveRecord, info: SaveInfoSnapshot, full_archive_path: str) -> None:
        self._current_id = rec.id
        self._current_archive_path = full_archive_path

        self._slot_pill.configure(text=f"SLOT {rec.slot_label}  •  {rec.category.upper()}")
        chk_ok = rec.checksum_status == ChecksumStatus.VERIFIED.value
        self._sha_pill.configure(
            text="✓ SHA-256 VERIFIED" if chk_ok else f"⚠ {rec.checksum_status.upper()}",
            bg="#14532D" if chk_ok else "#7F1D1D",
            fg=COLORS["green"] if chk_ok else COLORS["red"],
        )
        self._title_lbl.configure(text=rec.custom_name)
        pct_val = info.completion_pct if info.completion_pct is not None else rec.completion_pct
        pct_str = f"{pct_val:.2f}% Complete" if pct_val is not None else "Story Save"
        self._subtitle_lbl.configure(
            text=f"{info.chapter_or_mission or rec.mission_name or rec.original_slot_id}  •  {pct_str}"
        )
        rel_w = max(0.0, min(1.0, (pct_val or 0.0) / 100.0))
        self._comp_bar_fill.place(x=0, y=0, relheight=1.0, relwidth=rel_w)

        for btn in (
            self._btn_fav, self._btn_lock, self._btn_edit,
            self._btn_verify, self._btn_export, self._btn_open_dir, self._btn_del,
        ):
            btn.configure(state="normal")
        self._btn_load.configure(state="disabled" if rec.is_deleted else "normal")
        self._btn_fav.configure(text="★ Unfavorite" if rec.is_favorite else "☆ Favorite")
        self._btn_lock.configure(text="🔓 Unlock" if rec.is_locked else "🔒 Lock")

        # Protection badges
        for w in self._badges_frame.winfo_children():
            w.destroy()
        if rec.is_favorite:
            tk.Label(self._badges_frame, text="★ FAVORITE", bg="#422006", fg=COLORS["gold"], font=("Segoe UI Semibold", 7), padx=6, pady=2).pack(side="left", padx=(0, 4))
        if rec.is_locked:
            tk.Label(self._badges_frame, text="🔒 PROTECTED", bg="#1E3A5F", fg=COLORS["cyan"], font=("Segoe UI Semibold", 7), padx=6, pady=2).pack(side="left", padx=(0, 4))

        # KPI Tiles
        self._kpi_money.configure(text=info.format_money())
        self._kpi_playtime.configure(text=info.format_playtime())
        self._kpi_location.configure(text=info.in_game_location or rec.in_game_location or UNAVAILABLE_LABEL)
        self._kpi_status.configure(text=info.wanted_status or UNAVAILABLE_LABEL)

        def set_val(k: str, text: str, fg: Optional[str] = None) -> None:
            is_unavail = text == UNAVAILABLE_LABEL
            self._value_labels[k].configure(
                text=text, fg=fg or (COLORS["text_dim"] if is_unavail else COLORS["text"])
            )

        set_val("mission", info.chapter_or_mission or rec.mission_name or UNAVAILABLE_LABEL)
        mb = info.raw_fields.get("money_breakdown")
        if isinstance(mb, dict) and info.money is not None:
            parts = [
                f"{lbl}: ${mb[k]:,}"
                for k, lbl in (("pocket", "Cash"), ("bank", "Bank"), ("stash", "Stash"), ("savings", "Savings"))
                if mb.get(k)
            ]
            set_val("money_detail", " • ".join(parts) if parts else f"${info.money:,}", COLORS["green"])
        else:
            set_val("money_detail", info.format_money())

        set_val("garage", info.format_garage())
        set_val("outfit", info.outfit_loadout or UNAVAILABLE_LABEL)

        ver_str = f" ({rec.container_version})" if rec.container_version else ""
        set_val("slot", f"{rec.original_slot_id}{ver_str}")
        set_val("timestamp", rec.save_timestamp.replace("T", " ").replace("Z", " UTC"))
        set_val("format", info.format_label)
        set_val("size", f"{_fmt_bytes(rec.size_bytes)} ({len(rec.files)} files)")
        set_val("uncomp", _fmt_bytes(info.uncompressed_size))
        set_val("digest", rec.bundle_sha256[:22] + "…")
        set_val("internal_crc", info.internal_checksum_hex or UNAVAILABLE_LABEL)
        set_val("backup_path", full_archive_path)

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
                    font=("Segoe UI Semibold", 8),
                    padx=7,
                    pady=2,
                    highlightthickness=1,
                    highlightbackground=c,
                ).pack(side="left", padx=(0, 5), pady=2)
        else:
            tk.Label(self._tags_wrap, text="No tags — click 'Notes/Tags' to organize", bg=COLORS["surface"], fg=COLORS["text_dim"], font=FONTS["small"]).pack(anchor="w")

        self._notes_lbl.configure(
            text=rec.notes if rec.notes else "No notes attached.",
            fg=COLORS["text"] if rec.notes else COLORS["text_dim"],
        )
        self._notice_lbl.configure(
            text=("ℹ " + " ".join(info.parse_warnings)) if info.parse_warnings else f"Read-only decode via {info.parser_name}"
        )
