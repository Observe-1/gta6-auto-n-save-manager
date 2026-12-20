"""V3.0.0 Redesigned Full-Featured In-Game Save Manager Menu (toggled by F2 / LB + D-Pad Down).

Clean UX hierarchy inside the translucent dark-glass in-game overlay:
  - Top Action Strip: Brand + v3.0.0 pill + Snapshot Now + Undo Last Load + Companion App + Hide
  - Quick Status Bar: Silent Autosave On/Off + live countdown + Sync Live + Open Save/Archive Folders
  - Logical Tabs with Supporting Text & Tooltips:
      Saves & Info (KPI stat tiles + completion bar) | ★ Favorites | ⏱ Silent Autosave |
      🗑 Restore Bin | ⚙ Settings | ℹ About
"""
from __future__ import annotations

import tkinter as tk
import webbrowser
from pathlib import Path
from tkinter import ttk
from typing import Callable, List, Optional

from autosave.engine import AUTOSAVE_PRESET_MINUTES, TimedAutosaveEngine
from autosave.trigger import AutosaveState
from core.manager import SaveManager
from core.models import SaveCategory, SaveRecord
from parser.interface import ISaveParser, UNAVAILABLE_LABEL
from ui.theme import COLORS, FONTS, apply_app_icon, open_in_explorer
from ui.tooltips import add_tooltip, build_kpi_tile
from version import (
    APP_NAME,
    BUILD_DATE,
    CHANGELOG,
    REPO_URL,
    TARGET_RUNTIME,
    VISE_RELEASES_URL,
    __version__,
)

CARDS_PER_PAGE = 5


class InGameOverlay:
    """V3.0.0 Translucent borderless In-Game Menu toggled by F2 or Xbox LB + D-Pad Down."""

    def __init__(
        self,
        root: tk.Tk,
        manager: SaveManager,
        parser: ISaveParser,
        autosave: TimedAutosaveEngine,
        assets_dir: Path,
        *,
        on_snapshot_now: Callable[[], None],
        on_sync_live: Callable[[], None],
        on_undo_swap: Callable[[], None],
        on_load_save: Callable[[str], None],
        on_edit_save: Callable[[str], None],
        on_delete_save: Callable[[str], None],
        on_compare_saves: Callable[[], None],
        on_open_companion: Callable[[], None],
        on_preview_warning: Callable[[], None],
        on_install_vodka_mod: Callable[[], None],
        on_refresh_main: Callable[[], None],
        on_quit_app: Callable[[], None],
        get_vodka_mod_status: Callable[[], str],
    ):
        self._root = root
        self._manager = manager
        self._parser = parser
        self._autosave = autosave
        self._assets_dir = assets_dir

        self._on_snapshot_now = on_snapshot_now
        self._on_sync_live = on_sync_live
        self._on_undo_swap = on_undo_swap
        self._on_load_save = on_load_save
        self._on_edit_save = on_edit_save
        self._on_delete_save = on_delete_save
        self._on_compare_saves = on_compare_saves
        self._on_open_companion = on_open_companion
        self._on_preview_warning = on_preview_warning
        self._on_install_vodka_mod = on_install_vodka_mod
        self._on_refresh_main = on_refresh_main
        self._on_quit_app = on_quit_app
        self._get_vodka_mod_status = get_vodka_mod_status

        self._win: Optional[tk.Toplevel] = None
        self._visible: bool = False
        self._page: int = 0
        self._fav_page: int = 0
        self._selected_id: Optional[str] = None
        self._tick_after_id: Optional[str] = None

        self._records: List[SaveRecord] = []
        self._fav_records: List[SaveRecord] = []
        self._bin_records: List[SaveRecord] = []
        self._icon_small = None
        self._icon_large = None

        self._cards_container: Optional[tk.Frame] = None
        self._fav_container: Optional[tk.Frame] = None
        self._bin_container: Optional[tk.Frame] = None
        self._info_labels: dict[str, tk.Label] = {}
        self._page_lbl: Optional[tk.Label] = None
        self._fav_page_lbl: Optional[tk.Label] = None
        self._auto_btn: Optional[ttk.Button] = None
        self._auto_status_lbl: Optional[tk.Label] = None
        self._undo_btn: Optional[ttk.Button] = None
        self._as_tab_state_lbl: Optional[tk.Label] = None
        self._as_tab_cd_lbl: Optional[tk.Label] = None
        self._as_tab_toggle_btn: Optional[ttk.Button] = None
        self._mod_status_lbl: Optional[tk.Label] = None
        self._load_btn: Optional[ttk.Button] = None
        self._fav_action_btn: Optional[ttk.Button] = None
        self._lock_action_btn: Optional[ttk.Button] = None
        self._edit_action_btn: Optional[ttk.Button] = None
        self._del_action_btn: Optional[ttk.Button] = None

    @property
    def is_visible(self) -> bool:
        return self._visible

    def toggle(self) -> None:
        self._root.after(0, self._toggle_ui)

    def _toggle_ui(self) -> None:
        if self._visible:
            self.hide()
        else:
            self.show()

    def show(self) -> None:
        if self._win is None or not self._win.winfo_exists():
            self._build_window()
        self._visible = True
        self.refresh()
        self._win.deiconify()
        self._win.lift()
        self._win.attributes("-topmost", True)
        self._win.focus_force()
        self._schedule_tick()

    def hide(self) -> None:
        self._visible = False
        if self._tick_after_id:
            try:
                self._root.after_cancel(self._tick_after_id)
            except Exception:
                pass
            self._tick_after_id = None
        if self._win is not None and self._win.winfo_exists():
            self._win.withdraw()

    def destroy(self) -> None:
        self.hide()
        if self._win is not None and self._win.winfo_exists():
            self._win.destroy()
            self._win = None

    def _load_icons(self) -> None:
        png26 = self._assets_dir / "app_icon_26.png"
        png64 = self._assets_dir / "app_icon_64.png"
        if png26.is_file() and png64.is_file():
            try:
                self._icon_small = tk.PhotoImage(file=str(png26))
                self._icon_large = tk.PhotoImage(file=str(png64))
                return
            except Exception:
                pass
        png = self._assets_dir / "app_icon.png"
        if not png.is_file():
            return
        try:
            from PIL import Image, ImageTk

            im = Image.open(png)
            self._icon_small = ImageTk.PhotoImage(im.resize((26, 26), Image.Resampling.LANCZOS))
            self._icon_large = ImageTk.PhotoImage(im.resize((72, 72), Image.Resampling.LANCZOS))
        except Exception:
            pass

    def _build_window(self) -> None:
        self._load_icons()
        win = tk.Toplevel(self._root)
        win.title(f"{APP_NAME} v{__version__} (In-Game Menu)")
        win.overrideredirect(True)
        win.attributes("-topmost", True)
        alpha = max(0.65, min(1.0, float(self._manager.config.overlay_opacity or 0.94)))
        try:
            win.attributes("-alpha", alpha)
        except Exception:
            pass
        apply_app_icon(win, self._assets_dir)
        win.configure(bg=COLORS["accent"])
        win.bind("<Escape>", lambda _e: self.hide())

        outer = tk.Frame(win, bg=COLORS["bg"], padx=14, pady=12)
        outer.pack(fill="both", expand=True, padx=2, pady=2)

        # --- Top Brand & Primary Actions ---
        top = tk.Frame(outer, bg=COLORS["bg"])
        top.pack(fill="x", pady=(0, 8))

        if self._icon_small is not None:
            tk.Label(top, image=self._icon_small, bg=COLORS["bg"]).pack(side="left", padx=(0, 8))

        tk.Label(top, text="GTA 6 SAVE MANAGER", bg=COLORS["bg"], fg=COLORS["text"], font=FONTS["title"]).pack(side="left")
        tk.Label(
            top, text=f"v{__version__}  •  IN-GAME MENU", bg="#261B33", fg=COLORS["cyan"], font=("Segoe UI Semibold", 8), padx=8, pady=3
        ).pack(side="left", padx=(10, 0))
        tk.Label(top, text="[F2 / LB+Down or Esc to Hide]", bg=COLORS["bg"], fg=COLORS["text_dim"], font=FONTS["small"]).pack(side="left", padx=(8, 0))

        b_hide = ttk.Button(top, text="✕ Hide", width=7, command=self.hide)
        b_hide.pack(side="right")
        add_tooltip(b_hide, "Hide the In-Game Menu and return immediately to GTA 6 (Hotkey: F2 or Esc).")

        b_comp = ttk.Button(top, text="Desktop Companion", command=self._open_companion)
        b_comp.pack(side="right", padx=(0, 6))
        add_tooltip(b_comp, "Open the full Desktop Companion window for Story Timeline, Library Health, and Batch tools.")

        self._undo_btn = ttk.Button(top, text="↩ Undo Load", command=self._do_undo)
        self._undo_btn.pack(side="right", padx=(0, 6))
        add_tooltip(self._undo_btn, "Instantly roll back to the automatic Pre-Swap Backup created the last time you loaded a save.")

        b_snap = ttk.Button(top, text="⚡ Snapshot Now", style="Accent.TButton", command=self._do_snapshot)
        b_snap.pack(side="right", padx=(0, 6))
        add_tooltip(b_snap, "Archive your latest live GTA 6 save immediately with SHA-256 verification.")

        # --- Quick Status & Explorer Strip ---
        strip = tk.Frame(outer, bg=COLORS["surface_alt"], padx=10, pady=6)
        strip.pack(fill="x", pady=(0, 8))
        self._auto_btn = ttk.Button(strip, text="Autosave: OFF", command=self._toggle_autosave)
        self._auto_btn.pack(side="left", padx=(0, 10))
        add_tooltip(self._auto_btn, "Toggle the 100% Silent Background Autosaver On or Off (zero pause menu, zero keystrokes, works in combat).")

        self._auto_status_lbl = tk.Label(strip, text="Disabled", bg=COLORS["surface_alt"], fg=COLORS["text_muted"], font=FONTS["small"])
        self._auto_status_lbl.pack(side="left")

        b_arch = ttk.Button(strip, text="📂 Archives", command=self._open_archive_folder)
        b_arch.pack(side="right")
        add_tooltip(b_arch, "Open your Save Manager archives folder in Windows File Explorer.")

        b_sav = ttk.Button(strip, text="📂 Live Saves", command=self._open_save_folder)
        b_sav.pack(side="right", padx=(0, 6))
        add_tooltip(b_sav, "Open your live VODKA GTA 6 save folder in Windows File Explorer.")

        b_syn = ttk.Button(strip, text="↻ Sync Live", command=self._do_sync)
        b_syn.pack(side="right", padx=(0, 6))
        add_tooltip(b_syn, "Archive any newly written live saves from GTA 6 into your library.")

        # --- Logical Tabs ---
        self._nb = ttk.Notebook(outer)
        self._nb.pack(fill="both", expand=True)

        tab_saves = tk.Frame(self._nb, bg=COLORS["bg"])
        tab_favs = tk.Frame(self._nb, bg=COLORS["bg"])
        tab_auto = tk.Frame(self._nb, bg=COLORS["bg"])
        tab_bin = tk.Frame(self._nb, bg=COLORS["bg"])
        tab_settings = tk.Frame(self._nb, bg=COLORS["bg"])
        tab_about = tk.Frame(self._nb, bg=COLORS["bg"])

        self._nb.add(tab_saves, text="  📚 Saves & Info  ")
        self._nb.add(tab_favs, text="  ★ Favorites  ")
        self._nb.add(tab_auto, text="  ⏱ Silent Autosave  ")
        self._nb.add(tab_bin, text="  🗑 Restore Bin  ")
        self._nb.add(tab_settings, text="  ⚙ Settings  ")
        self._nb.add(tab_about, text="  ℹ About  ")

        self._build_saves_tab(tab_saves)
        self._build_favorites_tab(tab_favs)
        self._build_autosave_tab(tab_auto)
        self._build_bin_tab(tab_bin)
        self._build_settings_tab(tab_settings)
        self._build_about_tab(tab_about)

        w, h = 1020, 650
        sw = win.winfo_screenwidth()
        sh = win.winfo_screenheight()
        x = max(12, (sw - w) // 2)
        y = max(20, (sh - h) // 2)
        win.geometry(f"{w}x{h}+{x}+{y}")
        self._win = win

    def _build_saves_tab(self, parent: tk.Frame) -> None:
        flt = tk.Frame(parent, bg=COLORS["surface"], padx=10, pady=6)
        flt.pack(fill="x", pady=(6, 6))
        tk.Label(flt, text="Search:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left")
        self._ov_search_var = tk.StringVar()
        self._ov_search_var.trace_add("write", lambda *_: self._on_filter_change())
        ent = ttk.Entry(flt, textvariable=self._ov_search_var, width=22)
        ent.pack(side="left", padx=(4, 10))
        add_tooltip(ent, "Filter saves by name, mission, location, tag, or notes.")

        tk.Label(flt, text="Category:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left")
        self._ov_cat_var = tk.StringVar(value="All")
        cb = ttk.Combobox(flt, textvariable=self._ov_cat_var, values=["All"] + [c.value for c in SaveCategory], state="readonly", width=18)
        cb.pack(side="left", padx=(4, 10))
        cb.bind("<<ComboboxSelected>>", lambda _e: self._on_filter_change())
        add_tooltip(cb, "Filter saves by category (Manual, Mission Backup, Autosave, Pre-Swap Backup, Imported).")

        b_cmp = ttk.Button(flt, text="⇄ Compare Diff", command=self._on_compare_saves)
        b_cmp.pack(side="right")
        add_tooltip(b_cmp, "Compare two archived saves side-by-side (money, playtime, completion, and mission deltas).")

        mid = tk.Frame(parent, bg=COLORS["bg"])
        mid.pack(fill="both", expand=True)

        # Left paginated save cards
        left = tk.Frame(mid, bg=COLORS["bg"])
        left.pack(side="left", fill="both", expand=True, padx=(0, 10))

        self._cards_container = tk.Frame(left, bg=COLORS["bg"])
        self._cards_container.pack(fill="both", expand=True)

        pager = tk.Frame(left, bg=COLORS["bg"], pady=6)
        pager.pack(fill="x")
        ttk.Button(pager, text="◀ Prev", command=self._prev_page).pack(side="left")
        self._page_lbl = tk.Label(pager, text="Page 1 / 1", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["small"])
        self._page_lbl.pack(side="left", expand=True)
        ttk.Button(pager, text="Next ▶", command=self._next_page).pack(side="right")

        # Right KPI + Decoded Save Info Panel
        right = tk.Frame(mid, bg=COLORS["surface"], width=420, padx=12, pady=10, highlightthickness=1, highlightbackground=COLORS["border"])
        right.pack(side="right", fill="y")
        right.pack_propagate(False)

        self._ov_hero_name = tk.Label(right, text="Select a save", bg=COLORS["surface"], fg=COLORS["text"], font=FONTS["h2"], anchor="w")
        self._ov_hero_name.pack(fill="x")
        self._ov_hero_sub = tk.Label(right, text="Click any card on the left to inspect decoded stats.", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"], anchor="w")
        self._ov_hero_sub.pack(fill="x", pady=(1, 6))

        # 2x2 KPI tiles inside overlay!
        kgrid = tk.Frame(right, bg=COLORS["surface"])
        kgrid.pack(fill="x", pady=(0, 8))
        kgrid.columnconfigure(0, weight=1, uniform="ovk")
        kgrid.columnconfigure(1, weight=1, uniform="ovk")
        t1, self._ov_kpi_money = build_kpi_tile(kgrid, "Money", "—", accent=COLORS["green"], tooltip="Decoded total story money (Cash + Bank + Stash + Savings).")
        t1.grid(row=0, column=0, sticky="nsew", padx=(0, 4), pady=(0, 4))
        t2, self._ov_kpi_play = build_kpi_tile(kgrid, "Playtime", "—", accent=COLORS["cyan"], tooltip="Decoded total story playtime.")
        t2.grid(row=0, column=1, sticky="nsew", padx=(4, 0), pady=(0, 4))
        t3, self._ov_kpi_loc = build_kpi_tile(kgrid, "Location", "—", accent=COLORS["text"], tooltip="Decoded Leonida map region and coordinates.")
        t3.grid(row=1, column=0, sticky="nsew", padx=(0, 4))
        t4, self._ov_kpi_comp = build_kpi_tile(kgrid, "Completion", "—", accent=COLORS["gold"], tooltip="Story completion percentage from ASAV v2 header.")
        t4.grid(row=1, column=1, sticky="nsew", padx=(4, 0))

        info_box = tk.Frame(right, bg=COLORS["surface_alt"], padx=10, pady=7)
        info_box.pack(fill="both", expand=True)
        for key, lbl in (
            ("slot", "Slot / Category"),
            ("wanted", "Status / Clock"),
            ("garage", "Vehicles"),
            ("outfit", "Outfits"),
            ("timestamp", "Saved (UTC)"),
            ("checksum", "SHA-256"),
            ("notes", "Notes"),
        ):
            r = tk.Frame(info_box, bg=COLORS["surface_alt"])
            r.pack(fill="x", pady=2)
            tk.Label(r, text=lbl, width=15, anchor="w", bg=COLORS["surface_alt"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left", anchor="n")
            val = tk.Label(r, text="—", anchor="w", bg=COLORS["surface_alt"], fg=COLORS["text"], font=FONTS["small"], wraplength=240, justify="left")
            val.pack(side="left", fill="x", expand=True)
            self._info_labels[key] = val

        # Action buttons
        act1 = tk.Frame(right, bg=COLORS["surface"])
        act1.pack(fill="x", pady=(8, 4))
        self._load_btn = ttk.Button(act1, text="▶ Load Into Game (Safe Swap)", style="Success.TButton", command=self._do_load)
        self._load_btn.pack(fill="x")
        add_tooltip(self._load_btn, "Backs up your current live save first, verifies SHA-256, and swaps atomically.")

        act2 = tk.Frame(right, bg=COLORS["surface"])
        act2.pack(fill="x")
        self._fav_action_btn = ttk.Button(act2, text="★ Fav", command=self._do_toggle_fav)
        self._fav_action_btn.pack(side="left", fill="x", expand=True, padx=(0, 4))
        add_tooltip(self._fav_action_btn, "Star and lock this save against overwrite or accidental deletion.")

        self._lock_action_btn = ttk.Button(act2, text="🔒 Lock", command=self._do_toggle_lock)
        self._lock_action_btn.pack(side="left", fill="x", expand=True, padx=(0, 4))
        add_tooltip(self._lock_action_btn, "Lock or unlock overwrite/delete protection.")

        self._edit_action_btn = ttk.Button(act2, text="✎ Edit", command=self._do_edit)
        self._edit_action_btn.pack(side="left", fill="x", expand=True, padx=(0, 4))
        add_tooltip(self._edit_action_btn, "Edit custom name, notes, category, and color-coded tags.")

        self._del_action_btn = ttk.Button(act2, text="🗑", width=4, style="Danger.TButton", command=self._do_delete)
        self._del_action_btn.pack(side="left")
        add_tooltip(self._del_action_btn, "Move save to Restore Bin (confirmation required).")

    def _build_favorites_tab(self, parent: tk.Frame) -> None:
        tk.Label(
            parent,
            text="★ Protected Favorites — Locked against rotating autosaves & accidental deletion. Load any milestone safely in one click.",
            bg=COLORS["surface"],
            fg=COLORS["gold"],
            font=FONTS["small"],
            padx=12,
            pady=8,
            anchor="w",
        ).pack(fill="x", pady=(6, 6))
        self._fav_container = tk.Frame(parent, bg=COLORS["bg"])
        self._fav_container.pack(fill="both", expand=True)
        pager = tk.Frame(parent, bg=COLORS["bg"], pady=6)
        pager.pack(fill="x")
        ttk.Button(pager, text="◀ Prev", command=self._prev_fav_page).pack(side="left")
        self._fav_page_lbl = tk.Label(pager, text="Page 1 / 1", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["small"])
        self._fav_page_lbl.pack(side="left", expand=True)
        ttk.Button(pager, text="Next ▶", command=self._next_fav_page).pack(side="right")

    def _build_autosave_tab(self, parent: tk.Frame) -> None:
        card = tk.Frame(parent, bg=COLORS["surface"], padx=16, pady=14)
        card.pack(fill="x", pady=(8, 8))
        left = tk.Frame(card, bg=COLORS["surface"])
        left.pack(side="left")
        tk.Label(left, text="100% SILENT BACKGROUND AUTOSAVE", bg=COLORS["surface"], fg=COLORS["green"], font=FONTS["small"]).pack(anchor="w")
        self._as_tab_state_lbl = tk.Label(left, text="Disabled", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["title"])
        self._as_tab_state_lbl.pack(anchor="w", pady=(2, 0))
        tk.Label(
            left,
            text=f"Backend: {self._autosave.active_backend_name}  •  Never pauses or sends keys",
            bg=COLORS["surface"],
            fg=COLORS["text_muted"],
            font=FONTS["small"],
        ).pack(anchor="w", pady=(2, 0))

        right = tk.Frame(card, bg=COLORS["surface"])
        right.pack(side="right")
        self._as_tab_cd_lbl = tk.Label(right, text="--:--", bg=COLORS["surface_alt"], fg=COLORS["cyan"], font=FONTS["countdown"], padx=16, pady=4)
        self._as_tab_cd_lbl.pack(pady=(0, 6))
        self._as_tab_toggle_btn = ttk.Button(right, text="Enable Autosave", style="Accent.TButton", command=self._toggle_autosave)
        self._as_tab_toggle_btn.pack(fill="x")

        cfg = tk.Frame(parent, bg=COLORS["surface"], padx=16, pady=12)
        cfg.pack(fill="x", pady=(0, 8))
        tk.Label(cfg, text="INTERVAL PRESETS (MINUTES)", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 6))
        prow = tk.Frame(cfg, bg=COLORS["surface"])
        prow.pack(fill="x")
        for m in AUTOSAVE_PRESET_MINUTES:
            b = ttk.Button(prow, text=f"{m} min", width=8, command=lambda mins=m: self._set_interval(mins))
            b.pack(side="left", padx=(0, 6))
            add_tooltip(b, f"Run silent background autosave every {m} minutes.")
        tk.Label(prow, text="Custom:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left", padx=(10, 4))
        self._ov_custom_min = tk.StringVar(value=str(self._autosave.interval_minutes))
        ttk.Entry(prow, textvariable=self._ov_custom_min, width=6).pack(side="left", padx=(0, 4))
        ttk.Button(prow, text="Apply", command=self._apply_custom_min).pack(side="left")

        warn_card = tk.Frame(parent, bg=COLORS["surface"], padx=16, pady=12)
        warn_card.pack(fill="x", pady=(0, 8))
        tk.Label(warn_card, text="ZERO INTERRUPTION GUARANTEE & OPTIONAL HUD NOTICE", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 4))
        tk.Label(
            warn_card,
            text="Autosaving runs 100% silently in the background — works while moving, driving, or in combat. Enable VISE in VODKA Launcher for native MISC::_REQUEST_AUTO_SAVE calls.",
            bg=COLORS["surface"],
            fg=COLORS["text_muted"],
            font=FONTS["small"],
            anchor="w",
            wraplength=920,
            justify="left",
        ).pack(fill="x", pady=(0, 8))

        wrow = tk.Frame(warn_card, bg=COLORS["surface"])
        wrow.pack(fill="x")
        self._ov_warn_var = tk.BooleanVar(value=self._autosave.warning_enabled)
        ttk.Checkbutton(wrow, text="Optional pre-autosave countdown HUD notice (informational only)", variable=self._ov_warn_var, command=self._apply_warning_opts).pack(side="left")
        self._ov_warn_sec = tk.IntVar(value=self._autosave.warning_seconds)
        ttk.Spinbox(wrow, from_=1, to=10, textvariable=self._ov_warn_sec, width=4, command=self._apply_warning_opts).pack(side="left", padx=8)
        ttk.Button(wrow, text="Preview HUD", command=self._on_preview_warning).pack(side="left", padx=(0, 8))
        ttk.Button(wrow, text="Get VISE", command=lambda: webbrowser.open(VISE_RELEASES_URL)).pack(side="right")

    def _build_bin_tab(self, parent: tk.Frame) -> None:
        tk.Label(
            parent,
            text=f"Restore Bin — Soft-deleted saves kept safely for {self._manager.config.restore_bin_max_days} days / last {self._manager.config.restore_bin_max_items} deletes.",
            bg=COLORS["surface"],
            fg=COLORS["text_muted"],
            font=FONTS["small"],
            padx=12,
            pady=8,
            anchor="w",
        ).pack(fill="x", pady=(6, 6))
        self._bin_container = tk.Frame(parent, bg=COLORS["bg"])
        self._bin_container.pack(fill="both", expand=True)

    def _build_settings_tab(self, parent: tk.Frame) -> None:
        f_card = tk.Frame(parent, bg=COLORS["surface"], padx=16, pady=12)
        f_card.pack(fill="x", pady=(8, 8))
        tk.Label(f_card, text="QUICK FILE EXPLORER & COMPANION APP", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 8))
        frow = tk.Frame(f_card, bg=COLORS["surface"])
        frow.pack(fill="x")
        ttk.Button(frow, text="📂 Open GTA 6 Save Folder", style="Accent.TButton", command=self._open_save_folder).pack(side="left", padx=(0, 8))
        ttk.Button(frow, text="📂 Open Archive Folder", command=self._open_archive_folder).pack(side="left", padx=(0, 8))
        ttk.Button(frow, text="Open Full Desktop Companion App", command=self._open_companion).pack(side="right")

        m_card = tk.Frame(parent, bg=COLORS["surface"], padx=16, pady=12)
        m_card.pack(fill="x", pady=(0, 8))
        tk.Label(m_card, text="VODKA v0.8.1 MODS SECTION & VISE INTEGRATION", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 4))
        self._mod_status_lbl = tk.Label(m_card, text="", bg=COLORS["surface"], fg=COLORS["green"], font=FONTS["small"], anchor="w", wraplength=900, justify="left")
        self._mod_status_lbl.pack(fill="x", pady=(0, 8))
        ttk.Button(m_card, text="Install / Repair GTA6SaveManager.asi + VISE Script", command=self._install_mod).pack(anchor="w")

        o_card = tk.Frame(parent, bg=COLORS["surface"], padx=16, pady=12)
        o_card.pack(fill="x")
        tk.Label(o_card, text="OVERLAY OPACITY & SERVICE", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 6))
        orow = tk.Frame(o_card, bg=COLORS["surface"])
        orow.pack(fill="x")
        tk.Label(orow, text="Opacity:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left")
        self._opacity_var = tk.DoubleVar(value=float(self._manager.config.overlay_opacity or 0.94))
        tk.Scale(
            orow, from_=0.65, to=1.0, resolution=0.05, orient="horizontal", variable=self._opacity_var,
            command=self._on_opacity_change, bg=COLORS["surface"], fg=COLORS["text"], highlightthickness=0, troughcolor=COLORS["surface_alt"], length=180,
        ).pack(side="left", padx=8)
        ttk.Button(orow, text="Quit Save Manager Service", style="Danger.TButton", command=self._on_quit_app).pack(side="right")

    def _build_about_tab(self, parent: tk.Frame) -> None:
        card = tk.Frame(parent, bg=COLORS["surface"], padx=20, pady=16)
        card.pack(fill="both", expand=True, pady=(8, 0))
        hdr = tk.Frame(card, bg=COLORS["surface"])
        hdr.pack(fill="x", pady=(0, 10))
        if self._icon_large is not None:
            tk.Label(hdr, image=self._icon_large, bg=COLORS["surface"]).pack(side="left", padx=(0, 16))
        meta = tk.Frame(hdr, bg=COLORS["surface"])
        meta.pack(side="left", fill="x", expand=True)
        tk.Label(meta, text=APP_NAME, bg=COLORS["surface"], fg=COLORS["text"], font=FONTS["title"]).pack(anchor="w")
        tk.Label(meta, text=f"Version v{__version__}   •   Build {BUILD_DATE}   •   Target: {TARGET_RUNTIME}", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["body_bold"]).pack(anchor="w", pady=(3, 4))
        link = tk.Label(meta, text=REPO_URL, bg=COLORS["surface"], fg=COLORS["accent"], font=FONTS["small"], cursor="hand2")
        link.pack(anchor="w")
        link.bind("<Button-1>", lambda _e: webbrowser.open(REPO_URL))

        hist = tk.Frame(card, bg=COLORS["surface_alt"], padx=14, pady=10)
        hist.pack(fill="both", expand=True)
        for ver, dt, bullets in CHANGELOG:
            tk.Label(hist, text=f"{ver}  ({dt})", bg=COLORS["surface_alt"], fg=COLORS["gold"], font=FONTS["body_bold"], anchor="w").pack(fill="x", pady=(4, 1))
            for b in bullets[:3]:
                tk.Label(hist, text=f"  • {b}", bg=COLORS["surface_alt"], fg=COLORS["text"], font=FONTS["small"], anchor="w", wraplength=880, justify="left").pack(fill="x")

    # ------------------------------------------------------------------
    # Refresh & Actions
    # ------------------------------------------------------------------

    def _schedule_tick(self) -> None:
        if not self._visible or self._win is None or not self._win.winfo_exists():
            return
        self._update_autosave_banner()
        self._tick_after_id = self._root.after(500, self._schedule_tick)

    def _update_autosave_banner(self) -> None:
        if not self._auto_btn or not self._auto_status_lbl:
            return
        en = self._autosave.enabled
        cd = self._autosave.formatted_countdown()
        st = self._autosave.state
        if en:
            self._auto_btn.configure(text="Autosave: ON", style="Success.TButton")
            fg = COLORS["gold"] if st == AutosaveState.WARNING else COLORS["green"]
            self._auto_status_lbl.configure(text=f"{st.value}  •  Next: {cd}  •  {self._autosave.active_backend_name}", fg=fg)
            if self._as_tab_toggle_btn:
                self._as_tab_toggle_btn.configure(text="Disable Autosave", style="Danger.TButton")
            if self._as_tab_state_lbl:
                self._as_tab_state_lbl.configure(text=st.value, fg=fg)
            if self._as_tab_cd_lbl:
                self._as_tab_cd_lbl.configure(text=cd)
        else:
            self._auto_btn.configure(text="Autosave: OFF", style="TButton")
            self._auto_status_lbl.configure(text="Disabled", fg=COLORS["text_muted"])
            if self._as_tab_toggle_btn:
                self._as_tab_toggle_btn.configure(text="Enable Autosave", style="Accent.TButton")
            if self._as_tab_state_lbl:
                self._as_tab_state_lbl.configure(text="Disabled", fg=COLORS["text_muted"])
            if self._as_tab_cd_lbl:
                self._as_tab_cd_lbl.configure(text="--:--")

        if self._undo_btn:
            has_undo = self._manager.get_last_undo_record() is not None
            self._undo_btn.configure(state="normal" if has_undo else "disabled")

    def refresh(self) -> None:
        if self._win is None or not self._win.winfo_exists():
            return
        cat = self._ov_cat_var.get() if hasattr(self, "_ov_cat_var") else "All"
        q = self._ov_search_var.get() if hasattr(self, "_ov_search_var") else ""
        self._records = self._manager.db.list_saves(category=cat, search_query=q, sort_by="newest", pin_favorites=True)
        self._fav_records = self._manager.db.list_saves(favorites_only=True, sort_by="newest")
        self._bin_records = self._manager.db.list_saves(only_deleted=True, sort_by="deleted_newest")

        max_page = max(0, (len(self._records) - 1) // CARDS_PER_PAGE)
        self._page = min(self._page, max_page)
        if self._records and not any(r.id == self._selected_id for r in self._records):
            self._selected_id = self._records[0].id
        elif not self._records:
            self._selected_id = None

        self._update_autosave_banner()
        if self._mod_status_lbl:
            self._mod_status_lbl.configure(text=self._get_vodka_mod_status())
        self._render_cards()
        self._render_save_info()
        self._render_favorites()
        self._render_bin()

    def _on_filter_change(self) -> None:
        self._page = 0
        self.refresh()

    def _select(self, save_id: str) -> None:
        self._selected_id = save_id
        self._render_cards()
        self._render_save_info()

    def _render_cards(self) -> None:
        if self._cards_container is None:
            return
        for w in self._cards_container.winfo_children():
            w.destroy()

        total_pages = max(1, (len(self._records) + CARDS_PER_PAGE - 1) // CARDS_PER_PAGE)
        if self._page_lbl:
            self._page_lbl.configure(text=f"Page {self._page + 1} / {total_pages}  ({len(self._records)} saves)")

        page_items = self._records[self._page * CARDS_PER_PAGE : (self._page + 1) * CARDS_PER_PAGE]
        if not page_items:
            tk.Label(self._cards_container, text="No saves found. Click '↻ Sync Live' or '⚡ Snapshot Now'.", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["body"], pady=36).pack(fill="both", expand=True)
            return

        for rec in page_items:
            selected = rec.id == self._selected_id
            bg = COLORS["select_bg"] if selected else COLORS["surface_alt"]
            border = COLORS["cyan"] if selected else COLORS["border"]
            card = tk.Frame(self._cards_container, bg=bg, padx=10, pady=7, highlightthickness=1, highlightbackground=border, cursor="hand2")
            card.pack(fill="x", pady=4)

            star = ("★ " if rec.is_favorite else "") + ("🔒 " if rec.is_locked else "")
            pct = f"{rec.completion_pct:.2f}%" if rec.completion_pct is not None else "—"
            money = f"${rec.money:,}" if rec.money is not None else ""
            l1 = tk.Label(card, text=f"{star}{rec.slot_label}  {rec.custom_name}", bg=bg, fg=COLORS["text"], font=FONTS["body_bold"], anchor="w")
            l1.pack(fill="x")
            meta_parts = [rec.category, rec.original_slot_id, pct]
            if money:
                meta_parts.append(money)
            meta_parts.append(rec.save_timestamp.replace("T", " ").replace("Z", ""))
            l2 = tk.Label(card, text="  •  ".join(meta_parts), bg=bg, fg=COLORS["text_muted"], font=FONTS["small"], anchor="w")
            l2.pack(fill="x")

            for widget in (card, l1, l2):
                widget.bind("<Button-1>", lambda _e, sid=rec.id: self._select(sid))

    def _render_save_info(self) -> None:
        rec = next((r for r in self._records if r.id == self._selected_id), None)
        btns = (self._load_btn, self._fav_action_btn, self._lock_action_btn, self._edit_action_btn, self._del_action_btn)
        if rec is None:
            self._ov_hero_name.configure(text="Select a save")
            self._ov_hero_sub.configure(text="Click any save card to view decoded stats.")
            for k in (self._ov_kpi_money, self._ov_kpi_play, self._ov_kpi_loc, self._ov_kpi_comp):
                k.configure(text="—")
            for lbl in self._info_labels.values():
                lbl.configure(text="—", fg=COLORS["text_muted"])
            for b in btns:
                if b:
                    b.configure(state="disabled")
            return

        for b in btns:
            if b:
                b.configure(state="normal")
        if self._fav_action_btn:
            self._fav_action_btn.configure(text="★ Unfav" if rec.is_favorite else "☆ Fav")
        if self._lock_action_btn:
            self._lock_action_btn.configure(text="🔓 Unlock" if rec.is_locked else "🔒 Lock")

        info = self._parser.parse(self._manager.get_archive_path(rec), rec.source_type)
        self._ov_hero_name.configure(text=f"{rec.slot_label}  {rec.custom_name}")
        self._ov_hero_sub.configure(text=info.chapter_or_mission or rec.mission_name or rec.original_slot_id)

        self._ov_kpi_money.configure(text=info.format_money())
        self._ov_kpi_play.configure(text=info.format_playtime())
        self._ov_kpi_loc.configure(text=info.in_game_location or rec.in_game_location or UNAVAILABLE_LABEL)
        self._ov_kpi_comp.configure(text=info.format_completion())

        def set_v(k: str, text: str, fg: Optional[str] = None) -> None:
            self._info_labels[k].configure(text=text, fg=fg or (COLORS["text_dim"] if text == UNAVAILABLE_LABEL else COLORS["text"]))

        set_v("slot", f"{rec.original_slot_id} • {rec.category}")
        set_v("wanted", info.wanted_status or UNAVAILABLE_LABEL)
        set_v("garage", info.format_garage())
        set_v("outfit", info.outfit_loadout or UNAVAILABLE_LABEL)
        set_v("timestamp", rec.save_timestamp.replace("T", " ").replace("Z", " UTC"))
        set_v(
            "checksum",
            f"{rec.checksum_status} ({rec.bundle_sha256[:12]}…)",
            COLORS["green"] if rec.checksum_status == "Verified" else COLORS["red"],
        )
        set_v("notes", rec.notes or "None")

    def _render_favorites(self) -> None:
        if self._fav_container is None:
            return
        for w in self._fav_container.winfo_children():
            w.destroy()
        total_pages = max(1, (len(self._fav_records) + CARDS_PER_PAGE - 1) // CARDS_PER_PAGE)
        self._fav_page = min(self._fav_page, total_pages - 1)
        if self._fav_page_lbl:
            self._fav_page_lbl.configure(text=f"Page {self._fav_page + 1} / {total_pages}  ({len(self._fav_records)} favorites)")
        items = self._fav_records[self._fav_page * CARDS_PER_PAGE : (self._fav_page + 1) * CARDS_PER_PAGE]
        if not items:
            tk.Label(self._fav_container, text="No favorites yet. Star any save in the Saves tab to protect it.", bg=COLORS["bg"], fg=COLORS["text_muted"], pady=36).pack(fill="both", expand=True)
            return
        for rec in items:
            card = tk.Frame(self._fav_container, bg=COLORS["surface_alt"], padx=12, pady=8, highlightthickness=1, highlightbackground=COLORS["gold"])
            card.pack(fill="x", pady=4)
            tk.Label(card, text=f"★ {rec.slot_label}  {rec.custom_name}", bg=COLORS["surface_alt"], fg=COLORS["gold"], font=FONTS["body_bold"]).pack(side="left")
            ttk.Button(card, text="▶ Load Into Game", style="Success.TButton", command=lambda sid=rec.id: self._load_from_fav(sid)).pack(side="right")
            tk.Label(card, text=f"{rec.mission_name or '—'} • {rec.save_timestamp[:16].replace('T', ' ')}", bg=COLORS["surface_alt"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="right", padx=12)

    def _render_bin(self) -> None:
        if self._bin_container is None:
            return
        for w in self._bin_container.winfo_children():
            w.destroy()
        if not self._bin_records:
            tk.Label(self._bin_container, text="Restore Bin is empty.", bg=COLORS["bg"], fg=COLORS["text_muted"], pady=36).pack(fill="both", expand=True)
            return
        for rec in self._bin_records[:8]:
            card = tk.Frame(self._bin_container, bg=COLORS["surface_alt"], padx=12, pady=7)
            card.pack(fill="x", pady=3)
            tk.Label(card, text=f"{rec.slot_label}  {rec.custom_name}  (deleted {(rec.deleted_at or '')[:16]})", bg=COLORS["surface_alt"], fg=COLORS["text"], font=FONTS["small"]).pack(side="left")
            ttk.Button(card, text="Delete", style="Danger.TButton", command=lambda sid=rec.id: self._perm_del_bin(sid)).pack(side="right", padx=(4, 0))
            ttk.Button(card, text="↩ Restore", style="Success.TButton", command=lambda sid=rec.id: self._restore_bin(sid)).pack(side="right")

    # Handlers
    def _prev_page(self) -> None:
        if self._page > 0:
            self._page -= 1
            self._render_cards()

    def _next_page(self) -> None:
        if self._page < max(0, (len(self._records) - 1) // CARDS_PER_PAGE):
            self._page += 1
            self._render_cards()

    def _prev_fav_page(self) -> None:
        if self._fav_page > 0:
            self._fav_page -= 1
            self._render_favorites()

    def _next_fav_page(self) -> None:
        if self._fav_page < max(0, (len(self._fav_records) - 1) // CARDS_PER_PAGE):
            self._fav_page += 1
            self._render_favorites()

    def _toggle_autosave(self) -> None:
        self._autosave.toggle()
        self._update_autosave_banner()
        self._on_refresh_main()

    def _set_interval(self, mins: int) -> None:
        self._ov_custom_min.set(str(mins))
        self._autosave.set_interval_minutes(mins)
        self._update_autosave_banner()
        self._on_refresh_main()

    def _apply_custom_min(self) -> None:
        try:
            m = int(self._ov_custom_min.get().strip())
            if 1 <= m <= 240:
                self._autosave.set_interval_minutes(m)
                self._update_autosave_banner()
                self._on_refresh_main()
        except ValueError:
            pass

    def _apply_warning_opts(self) -> None:
        try:
            self._autosave.set_warning_options(bool(self._ov_warn_var.get()), int(self._ov_warn_sec.get()))
            self._on_refresh_main()
        except Exception:
            pass

    def _do_snapshot(self) -> None:
        self._on_snapshot_now()
        self.refresh()

    def _do_sync(self) -> None:
        self._on_sync_live()
        self.refresh()

    def _do_undo(self) -> None:
        self._on_undo_swap()
        self.refresh()

    def _do_load(self) -> None:
        if self._selected_id:
            self._on_load_save(self._selected_id)
            self.refresh()

    def _load_from_fav(self, sid: str) -> None:
        self._on_load_save(sid)
        self.refresh()

    def _do_toggle_fav(self) -> None:
        if not self._selected_id:
            return
        rec = self._manager.db.get(self._selected_id)
        if rec:
            self._manager.set_favorite(rec.id, not rec.is_favorite)
            self._on_refresh_main()
            self.refresh()

    def _do_toggle_lock(self) -> None:
        if not self._selected_id:
            return
        rec = self._manager.db.get(self._selected_id)
        if rec:
            self._manager.set_locked(rec.id, not rec.is_locked)
            self._on_refresh_main()
            self.refresh()

    def _do_edit(self) -> None:
        if self._selected_id:
            self._on_edit_save(self._selected_id)
            self.refresh()

    def _do_delete(self) -> None:
        if self._selected_id:
            self._on_delete_save(self._selected_id)
            self.refresh()

    def _restore_bin(self, sid: str) -> None:
        self._manager.restore_from_bin(sid)
        self._on_refresh_main()
        self.refresh()

    def _perm_del_bin(self, sid: str) -> None:
        self._on_delete_save(sid)
        self.refresh()

    def _open_save_folder(self) -> None:
        if self._manager.active_save_root:
            open_in_explorer(self._manager.active_save_root)

    def _open_archive_folder(self) -> None:
        open_in_explorer(self._manager.archives_dir)

    def _open_companion(self) -> None:
        self.hide()
        self._on_open_companion()

    def _install_mod(self) -> None:
        self._on_install_vodka_mod()
        if self._mod_status_lbl:
            self._mod_status_lbl.configure(text=self._get_vodka_mod_status())

    def _on_opacity_change(self, val: str) -> None:
        try:
            op = float(val)
            self._manager.config.overlay_opacity = op
            self._manager.save_config()
            if self._win and self._win.winfo_exists():
                self._win.attributes("-alpha", op)
        except Exception:
            pass
