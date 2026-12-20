"""V2 Main Coordinator & Optional Dark-Mode Desktop Companion App for GTA 6 Enhanced Save Manager."""
from __future__ import annotations

import logging
import tkinter as tk
import webbrowser
from pathlib import Path
from tkinter import filedialog, messagebox, ttk
from typing import Dict, List, Optional

from autosave.engine import AUTOSAVE_PRESET_MINUTES, AutosaveEvent, TimedAutosaveEngine
from autosave.silent_triggers import SilentBackgroundArchiverTrigger, ViseSilentNativeTrigger
from autosave.trigger import AutosaveState
from autosave.win32_input import find_game_process
from core.manager import (
    ChecksumMismatchError,
    ProtectedSaveError,
    SaveManager,
    SaveManagerError,
)
from core.models import (
    AppConfig,
    DEFAULT_TAG_COLORS,
    DetectedEnvironment,
    SaveCategory,
    SaveRecord,
)
from core.watcher import DetectedLiveSave, SaveDirectoryWatcher, scan_live_saves
from overlay.hook_bridge import VodkaHookTrigger
from overlay.hotkeys import OverlayHotkeyListener
from overlay.overlay_window import InGameOverlay
from parser.diff import compare_saves
from parser.generic_parser import create_default_parser
from parser.interface import ISaveParser
from ui.dialogs import (
    CompareSavesDialog,
    ConfirmDeleteDialog,
    EditSaveDialog,
    SessionRecoveryDialog,
    SnapshotDialog,
)
from ui.save_info_panel import SaveInfoPanel
from ui.theme import (
    COLORS,
    FONTS,
    PreAutosaveWarningBanner,
    ToastManager,
    apply_app_icon,
    apply_dark_theme,
    enable_windows_dark_titlebar,
    open_in_explorer,
)
from version import APP_NAME, BUILD_DATE, CHANGELOG, REPO_URL, TARGET_RUNTIME, __version__
from vodka_mod.vodka_installer import get_mod_status, get_vodka_mods_dir, install_vodka_mod

logger = logging.getLogger("gta6_save_manager.ui")


def _fmt_mb(n_bytes: int) -> str:
    if n_bytes < 1024:
        return f"{n_bytes} B"
    if n_bytes < 1024 * 1024:
        return f"{n_bytes / 1024:.1f} KB"
    return f"{n_bytes / (1024 * 1024):.2f} MB"


class SaveManagerApp:
    """
    V2 Coordinator:
      - Primary experience: Full-featured In-Game Menu (F2 / LB + D-Pad Down)
      - Optional Desktop Companion App (shown on demand or with --companion)
      - 3-second non-focus-stealing Pre-Autosave HUD Warning Banner
      - Custom Vice/Leonida app icon + Versioned About Page + File Explorer buttons
    """

    def __init__(
        self,
        base_dir: Path,
        env: DetectedEnvironment,
        config: AppConfig,
        *,
        in_game_only: bool = False,
        watch_game: bool = False,
        show_recovery_popup: bool = True,
    ):
        self.base_dir = base_dir
        self.assets_dir = base_dir / "assets"
        self.env = env
        self.in_game_only = in_game_only
        self.watch_game = watch_game
        self._game_seen_running = False
        self.parser: ISaveParser = create_default_parser()

        def parser_adapter(path: Path, source_type: str) -> Dict:
            return self.parser.parse(path, source_type).to_manager_dict()

        self.manager = SaveManager(base_dir=base_dir, config=config, parser_fn=parser_adapter)

        self.safe_trigger = SilentBackgroundArchiverTrigger(require_game_running=False)
        vodka_dir = Path(env.vodka_dir) if env.vodka_dir else None
        self.vise_trigger = ViseSilentNativeTrigger(vodka_dir)
        vodka_exe = Path(config.vodka_exe_path or env.vodka_exe or "")
        dll_path = base_dir / "overlay" / "native_hook" / "build" / "Release" / "vodka_autosave_hook.dll"
        self.hook_trigger = VodkaHookTrigger(vodka_exe, dll_path)

        self.root = tk.Tk()
        self.root.title(f"{APP_NAME} v{__version__}  •  VODKA v0.8.1")
        self.root.geometry("1320x800")
        self.root.minsize(1100, 680)
        apply_dark_theme(self.root)
        apply_app_icon(self.root, self.assets_dir)
        enable_windows_dark_titlebar(self.root)

        self.toasts = ToastManager(self.root)
        self.warning_banner = PreAutosaveWarningBanner(self.root)

        self.autosave = TimedAutosaveEngine(
            manager=self.manager,
            safe_trigger=self.safe_trigger,
            hook_trigger=self.hook_trigger,
            vise_trigger=self.vise_trigger,
            on_notify=self._on_autosave_event,
            on_state_change=self._schedule_autosave_ui_refresh,
            on_archived=lambda _rec: self.root.after(0, self.refresh_all_views),
            on_warning_tick=self.warning_banner.update_countdown,
        )

        self.watcher = SaveDirectoryWatcher(
            get_save_root=lambda: self.manager.active_save_root,
            on_save_changed=self._on_live_save_changed,
            poll_interval_seconds=config.watcher_poll_seconds,
            include_profile_containers=config.auto_archive_profile_containers,
        )

        self.overlay = InGameOverlay(
            root=self.root,
            manager=self.manager,
            parser=self.parser,
            autosave=self.autosave,
            assets_dir=self.assets_dir,
            on_snapshot_now=self._quick_snapshot_from_overlay,
            on_sync_live=self._sync_live_saves_action,
            on_load_save=self._load_save_by_id,
            on_edit_save=self._edit_save_by_id,
            on_delete_save=self._delete_save_by_id,
            on_compare_saves=self._compare_selected_saves,
            on_open_companion=self.show_companion_window,
            on_preview_warning=self._preview_warning_banner,
            on_install_vodka_mod=self._install_vodka_mod_action,
            on_refresh_main=self.refresh_all_views,
            on_quit_app=self.shutdown,
            get_vodka_mod_status=lambda: get_mod_status(self.base_dir)[1],
        )

        self.hotkeys = OverlayHotkeyListener(
            on_toggle_overlay=self.overlay.toggle,
            on_toggle_autosave=lambda: self.root.after(0, self._toggle_autosave),
            overlay_hotkey=config.overlay_hotkey,
            enable_controller_combo=config.overlay_controller_combo,
        )

        self._record_cache: Dict[str, SaveRecord] = {}
        self._autosave_log_lines: List[str] = []
        self._about_icon_ref = None
        self._hdr_icon_ref = None
        self._closed = False

        self._build_ui()
        self.root.protocol("WM_DELETE_WINDOW", self._on_companion_close)

        # Start background services
        if config.watcher_enabled:
            self.watcher.start()
        self.autosave.start()
        self.hotkeys.start()

        self.refresh_all_views()
        self._refresh_autosave_panel()
        self._refresh_settings_disk_usage()
        self._start_ui_clock()

        if self.in_game_only:
            # V2 In-Game-First Mode: keep desktop companion window hidden until requested
            self.root.withdraw()
            self.root.after(
                350,
                lambda: self.toasts.show(
                    f"GTA 6 Save Manager v{__version__} Active",
                    f"Press {config.overlay_hotkey} or LB + D-Pad Down for the In-Game Menu.",
                    level="info",
                    duration_ms=4200,
                ),
            )
            # Silently archive any newer live saves in background without blocking the game
            self.root.after(800, self._silent_initial_sync)
        elif show_recovery_popup:
            self.root.after(400, self._startup_session_recovery)

        if self.watch_game:
            self.root.after(5000, self._poll_game_lifecycle)

    # ------------------------------------------------------------------
    # Companion Window Visibility & Game Lifecycle
    # ------------------------------------------------------------------

    def show_companion_window(self) -> None:
        if self._closed:
            return
        self.root.deiconify()
        self.root.lift()
        self.root.focus_force()
        enable_windows_dark_titlebar(self.root)
        self.refresh_all_views()

    def _on_companion_close(self) -> None:
        if self.in_game_only:
            # In V2 In-Game Mode, closing the optional companion keeps the in-game menu alive!
            self.root.withdraw()
            self.toasts.show(
                "Companion Hidden",
                f"In-Game Menu remains active ({self.manager.config.overlay_hotkey} / LB + Down). Use Settings -> Quit to exit.",
                level="info",
                duration_ms=3200,
            )
        else:
            self.shutdown()

    def _poll_game_lifecycle(self) -> None:
        if self._closed:
            return
        running = find_game_process() is not None
        if running:
            self._game_seen_running = True
        elif self._game_seen_running:
            logger.info("vodka.exe closed; shutting down attached in-game Save Manager cleanly.")
            self.shutdown()
            return
        self.root.after(4000, self._poll_game_lifecycle)

    def _silent_initial_sync(self) -> None:
        if self._closed:
            return
        try:
            added = self.manager.sync_all_live_saves()
            self.watcher.seed_baseline()
            if added:
                self.refresh_all_views()
                logger.info("In-game initial sync archived %d live save(s).", len(added))
        except Exception:
            logger.exception("Silent initial sync failed")

    # ------------------------------------------------------------------
    # UI Construction
    # ------------------------------------------------------------------

    def _load_ui_icons(self) -> None:
        png = self.assets_dir / "app_icon.png"
        if not png.is_file():
            return
        try:
            from PIL import Image, ImageTk

            im = Image.open(png)
            self._hdr_icon_ref = ImageTk.PhotoImage(im.resize((28, 28), Image.Resampling.LANCZOS))
            self._about_icon_ref = ImageTk.PhotoImage(im.resize((88, 88), Image.Resampling.LANCZOS))
        except Exception:
            pass

    def _build_ui(self) -> None:
        self._load_ui_icons()

        # Top Header Bar
        header = tk.Frame(self.root, bg=COLORS["surface"], padx=14, pady=10)
        header.pack(fill="x")

        left_h = tk.Frame(header, bg=COLORS["surface"])
        left_h.pack(side="left")
        if self._hdr_icon_ref is not None:
            tk.Label(left_h, image=self._hdr_icon_ref, bg=COLORS["surface"]).pack(side="left", padx=(0, 9))

        tk.Label(
            left_h,
            text="GTA 6 ENHANCED SAVE MANAGER",
            bg=COLORS["surface"],
            fg=COLORS["text"],
            font=FONTS["title"],
        ).pack(side="left")

        tk.Label(
            left_h,
            text=f"v{__version__}  •  {self.env.runtime_name}",
            bg="#261B33",
            fg=COLORS["cyan"],
            font=FONTS["small"],
            padx=8,
            pady=3,
        ).pack(side="left", padx=(12, 0))

        right_h = tk.Frame(header, bg=COLORS["surface"])
        right_h.pack(side="right")

        self._hdr_autosave_btn = ttk.Button(right_h, text="Autosave: OFF", command=self._toggle_autosave)
        self._hdr_autosave_btn.pack(side="left", padx=(0, 6))

        self._hdr_countdown_lbl = tk.Label(
            right_h, text="--:--", bg=COLORS["surface_alt"], fg=COLORS["text_muted"], font=FONTS["body_bold"], padx=8, pady=4
        )
        self._hdr_countdown_lbl.pack(side="left", padx=(0, 10))

        ttk.Button(
            right_h, text="⚡ Snapshot Now", style="Accent.TButton", command=self._open_snapshot_dialog
        ).pack(side="left", padx=(0, 6))
        ttk.Button(right_h, text="Compare Diff", command=self._compare_selected_saves).pack(side="left", padx=(0, 6))
        ttk.Button(right_h, text="In-Game Menu (F2)", command=self.overlay.toggle).pack(side="left")

        ttk.Separator(self.root, orient="horizontal").pack(fill="x")

        # Main Split Area
        main_body = tk.Frame(self.root, bg=COLORS["bg"])
        main_body.pack(fill="both", expand=True)

        self.info_panel = SaveInfoPanel(
            main_body,
            on_load=self._load_save_by_id,
            on_verify=self._verify_save_by_id,
            on_favorite=self._toggle_favorite_by_id,
            on_lock=self._toggle_lock_by_id,
            on_edit=self._edit_save_by_id,
            on_export=self._export_save_by_id,
            on_delete=self._delete_save_by_id,
        )
        self.info_panel.pack(side="right", fill="y", padx=(2, 0))

        left_pane = tk.Frame(main_body, bg=COLORS["bg"], padx=10, pady=8)
        left_pane.pack(side="left", fill="both", expand=True)

        self.notebook = ttk.Notebook(left_pane)
        self.notebook.pack(fill="both", expand=True)

        self._tab_saves = tk.Frame(self.notebook, bg=COLORS["bg"])
        self._tab_favorites = tk.Frame(self.notebook, bg=COLORS["bg"])
        self._tab_autosave = tk.Frame(self.notebook, bg=COLORS["bg"])
        self._tab_restore = tk.Frame(self.notebook, bg=COLORS["bg"])
        self._tab_settings = tk.Frame(self.notebook, bg=COLORS["bg"])
        self._tab_about = tk.Frame(self.notebook, bg=COLORS["bg"])

        self.notebook.add(self._tab_saves, text="  Saves  ")
        self.notebook.add(self._tab_favorites, text="  ★ Favorites  ")
        self.notebook.add(self._tab_autosave, text="  ⏱ Autosave  ")
        self.notebook.add(self._tab_restore, text="  🗑 Restore Bin  ")
        self.notebook.add(self._tab_settings, text="  ⚙ Settings  ")
        self.notebook.add(self._tab_about, text="  ℹ About  ")

        self._build_saves_tab()
        self._build_favorites_tab()
        self._build_autosave_tab()
        self._build_restore_bin_tab()
        self._build_settings_tab()
        self._build_about_tab()

        # Bottom Status Bar
        status_bar = tk.Frame(self.root, bg=COLORS["surface"], padx=12, pady=5)
        status_bar.pack(fill="x", side="bottom")
        self._status_lbl = tk.Label(
            status_bar, text="Ready", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"], anchor="w"
        )
        self._status_lbl.pack(side="left", fill="x", expand=True)
        self._path_status_lbl = tk.Label(
            status_bar,
            text=f"Save Path: {self.manager.config.active_save_root or 'Not configured'}",
            bg=COLORS["surface"],
            fg=COLORS["text_dim"],
            font=FONTS["small"],
            anchor="e",
        )
        self._path_status_lbl.pack(side="right")

    # --- Tab 1: Saves ---

    def _build_saves_tab(self) -> None:
        tab = self._tab_saves
        flt = tk.Frame(tab, bg=COLORS["surface"], padx=10, pady=8)
        flt.pack(fill="x", pady=(6, 6))

        tk.Label(flt, text="Search:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left")
        self._search_var = tk.StringVar()
        self._search_var.trace_add("write", lambda *_: self._refresh_saves_tree())
        ttk.Entry(flt, textvariable=self._search_var, width=20).pack(side="left", padx=(4, 10))

        tk.Label(flt, text="Category:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left")
        self._cat_filter_var = tk.StringVar(value="All")
        cb_cat = ttk.Combobox(
            flt, textvariable=self._cat_filter_var, values=["All"] + [c.value for c in SaveCategory], state="readonly", width=17
        )
        cb_cat.pack(side="left", padx=(4, 10))
        cb_cat.bind("<<ComboboxSelected>>", lambda _e: self._refresh_saves_tree())

        tk.Label(flt, text="Tag:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left")
        self._tag_filter_var = tk.StringVar(value="All")
        cb_tag = ttk.Combobox(
            flt, textvariable=self._tag_filter_var, values=["All"] + list(DEFAULT_TAG_COLORS.keys()), state="readonly", width=12
        )
        cb_tag.pack(side="left", padx=(4, 10))
        cb_tag.bind("<<ComboboxSelected>>", lambda _e: self._refresh_saves_tree())

        tk.Label(flt, text="Sort:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left")
        self._sort_var = tk.StringVar(value="Newest")
        self._sort_map = {
            "Newest": "newest",
            "Oldest": "oldest",
            "Completion %": "completion",
            "Playtime": "playtime",
            "Slot # (Desc)": "slot_desc",
            "Name (A-Z)": "name",
        }
        cb_sort = ttk.Combobox(flt, textvariable=self._sort_var, values=list(self._sort_map.keys()), state="readonly", width=13)
        cb_sort.pack(side="left", padx=(4, 0))
        cb_sort.bind("<<ComboboxSelected>>", lambda _e: self._refresh_saves_tree())

        bar = tk.Frame(tab, bg=COLORS["bg"], pady=4)
        bar.pack(fill="x")
        ttk.Button(bar, text="↻ Sync Live", command=self._sync_live_saves_action).pack(side="left", padx=(0, 5))
        ttk.Button(bar, text="Load / Swap", style="Accent.TButton", command=self._load_selected).pack(side="left", padx=(0, 5))
        ttk.Button(bar, text="Import .zip", command=self._import_zip_action).pack(side="left", padx=(0, 5))
        ttk.Button(bar, text="📂 Save Dir", command=self._open_save_dir).pack(side="left", padx=(0, 5))
        ttk.Button(bar, text="📂 Archive Dir", command=self._open_archive_dir).pack(side="left", padx=(0, 5))
        self._saves_count_lbl = tk.Label(bar, text="0 saves", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["small"])
        self._saves_count_lbl.pack(side="right", padx=6)

        tree_wrap = tk.Frame(tab, bg=COLORS["surface"])
        tree_wrap.pack(fill="both", expand=True, pady=(4, 0))
        cols = ("slot", "prot", "name", "category", "mission", "pct", "money", "saved", "sha", "tags")
        self._saves_tree = ttk.Treeview(tree_wrap, columns=cols, show="headings", selectmode="extended")
        headings = [
            ("slot", "Slot", 54),
            ("prot", "★/🔒", 44),
            ("name", "Custom Name", 165),
            ("category", "Category", 118),
            ("mission", "Mission", 120),
            ("pct", "Comp %", 62),
            ("money", "Money", 80),
            ("saved", "Saved (UTC)", 128),
            ("sha", "SHA-256", 68),
            ("tags", "Tags", 96),
        ]
        for col_id, txt, width in headings:
            self._saves_tree.heading(col_id, text=txt)
            self._saves_tree.column(col_id, width=width, anchor="w")

        self._saves_tree.tag_configure("fav", foreground=COLORS["gold"])
        self._saves_tree.tag_configure("mismatch", foreground=COLORS["red"])

        vsb = ttk.Scrollbar(tree_wrap, orient="vertical", command=self._saves_tree.yview)
        hsb = ttk.Scrollbar(tree_wrap, orient="horizontal", command=self._saves_tree.xview)
        self._saves_tree.configure(yscrollcommand=vsb.set, xscrollcommand=hsb.set)
        self._saves_tree.pack(side="left", fill="both", expand=True)
        vsb.pack(side="right", fill="y")
        hsb.pack(side="bottom", fill="x")

        self._saves_tree.bind("<<TreeviewSelect>>", lambda _e: self._on_tree_select(self._saves_tree))
        self._saves_tree.bind("<Double-1>", lambda _e: self._edit_selected())

    # --- Tab 2: Favorites ---

    def _build_favorites_tab(self) -> None:
        tab = self._tab_favorites
        banner = tk.Frame(tab, bg=COLORS["surface"], padx=12, pady=10)
        banner.pack(fill="x", pady=(6, 6))
        tk.Label(
            banner,
            text="★ Protected Favorites — Locked against rotating autosave eviction and accidental deletion",
            bg=COLORS["surface"],
            fg=COLORS["gold"],
            font=FONTS["body_bold"],
        ).pack(side="left")

        tree_wrap = tk.Frame(tab, bg=COLORS["surface"])
        tree_wrap.pack(fill="both", expand=True)
        cols = ("slot", "name", "mission", "pct", "money", "saved", "notes")
        self._fav_tree = ttk.Treeview(tree_wrap, columns=cols, show="headings", selectmode="extended")
        for col_id, txt, width in (
            ("slot", "Slot", 58),
            ("name", "Custom Name", 180),
            ("mission", "Mission", 135),
            ("pct", "Comp %", 68),
            ("money", "Money", 85),
            ("saved", "Saved (UTC)", 135),
            ("notes", "Notes", 200),
        ):
            self._fav_tree.heading(col_id, text=txt)
            self._fav_tree.column(col_id, width=width, anchor="w")

        vsb = ttk.Scrollbar(tree_wrap, orient="vertical", command=self._fav_tree.yview)
        self._fav_tree.configure(yscrollcommand=vsb.set)
        self._fav_tree.pack(side="left", fill="both", expand=True)
        vsb.pack(side="right", fill="y")
        self._fav_tree.bind("<<TreeviewSelect>>", lambda _e: self._on_tree_select(self._fav_tree))

    # --- Tab 3: Timed Autosave Engine ---

    def _build_autosave_tab(self) -> None:
        tab = self._tab_autosave
        top_card = tk.Frame(tab, bg=COLORS["surface"], padx=16, pady=14)
        top_card.pack(fill="x", pady=(6, 8))

        left_c = tk.Frame(top_card, bg=COLORS["surface"])
        left_c.pack(side="left", fill="y")
        tk.Label(left_c, text="TIMED FREE-ROAM AUTOSAVE ENGINE", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w")
        self._as_state_lbl = tk.Label(left_c, text="Disabled", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["title"])
        self._as_state_lbl.pack(anchor="w", pady=(2, 2))
        self._as_last_lbl = tk.Label(left_c, text="Last Autosave: Never", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"])
        self._as_last_lbl.pack(anchor="w")
        self._as_msg_lbl = tk.Label(left_c, text="", bg=COLORS["surface"], fg=COLORS["text_dim"], font=FONTS["small"])
        self._as_msg_lbl.pack(anchor="w", pady=(2, 0))

        right_c = tk.Frame(top_card, bg=COLORS["surface"])
        right_c.pack(side="right")
        self._as_countdown_big = tk.Label(
            right_c, text="--:--", bg=COLORS["surface_alt"], fg=COLORS["cyan"], font=FONTS["countdown"], padx=18, pady=6
        )
        self._as_countdown_big.pack(pady=(0, 8))
        self._as_toggle_btn = ttk.Button(
            right_c, text="Enable Timed Autosave", style="Accent.TButton", command=self._toggle_autosave
        )
        self._as_toggle_btn.pack(fill="x")

        # Timer presets & custom interval + 3-second pre-save warning + pool cap
        cfg_card = tk.Frame(tab, bg=COLORS["surface"], padx=16, pady=12)
        cfg_card.pack(fill="x", pady=(0, 8))

        tk.Label(cfg_card, text="INTERVAL PRESETS (MINUTES)", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 6))
        preset_row = tk.Frame(cfg_card, bg=COLORS["surface"])
        preset_row.pack(fill="x", pady=(0, 10))
        for mins in AUTOSAVE_PRESET_MINUTES:
            ttk.Button(preset_row, text=f"{mins} min", width=8, command=lambda m=mins: self._set_autosave_interval(m)).pack(side="left", padx=(0, 6))

        tk.Label(preset_row, text="Custom:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left", padx=(12, 4))
        self._custom_min_var = tk.StringVar(value=str(self.autosave.interval_minutes))
        ttk.Entry(preset_row, textvariable=self._custom_min_var, width=6).pack(side="left", padx=(0, 4))
        ttk.Button(preset_row, text="Apply", command=self._apply_custom_interval).pack(side="left")

        # Optional Pre-Autosave Countdown HUD
        warn_row = tk.Frame(cfg_card, bg=COLORS["surface"])
        warn_row.pack(fill="x", pady=(2, 8))
        self._warn_enabled_var = tk.BooleanVar(value=self.autosave.warning_enabled)
        ttk.Checkbutton(
            warn_row,
            text="Optional Pre-Autosave Countdown HUD (100% silent — no need to stop moving or fighting)",
            variable=self._warn_enabled_var,
            command=self._apply_warning_options,
        ).pack(side="left")
        tk.Label(warn_row, text="Lead (s):", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left", padx=(10, 4))
        self._warn_sec_var = tk.IntVar(value=self.autosave.warning_seconds)
        ttk.Spinbox(warn_row, from_=1, to=10, textvariable=self._warn_sec_var, width=4, command=self._apply_warning_options).pack(side="left", padx=(0, 6))
        ttk.Button(warn_row, text="Preview HUD", command=self._preview_warning_banner).pack(side="right")

        pool_row = tk.Frame(cfg_card, bg=COLORS["surface"])
        pool_row.pack(fill="x", pady=(2, 6))
        tk.Label(pool_row, text="Rotating Autosave Pool Cap:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["body_bold"]).pack(side="left")
        self._pool_cap_var = tk.IntVar(value=self.manager.config.autosave_pool_limit)
        ttk.Spinbox(pool_row, from_=1, to=100, textvariable=self._pool_cap_var, width=6, command=self._apply_pool_cap).pack(side="left", padx=(8, 8))
        ttk.Button(pool_row, text="Set Cap", command=self._apply_pool_cap).pack(side="left", padx=(0, 14))
        self._pool_usage_lbl = tk.Label(pool_row, text="0 / 15 rotating slots", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"])
        self._pool_usage_lbl.pack(side="left")

        notif_row = tk.Frame(cfg_card, bg=COLORS["surface"])
        notif_row.pack(fill="x", pady=(4, 0))
        self._notif_var = tk.BooleanVar(value=self.manager.config.autosave_notifications)
        self._sound_var = tk.BooleanVar(value=self.manager.config.autosave_sound)
        ttk.Checkbutton(notif_row, text="Toast Notifications", variable=self._notif_var, command=self._save_notif_prefs).pack(side="left", padx=(0, 14))
        ttk.Checkbutton(notif_row, text="Sound Cue", variable=self._sound_var, command=self._save_notif_prefs).pack(side="left", padx=(0, 14))
        ttk.Button(notif_row, text="Silent Save Now", style="Success.TButton", command=self._manual_trigger_autosave).pack(side="right")

        # Backend Diagnostics Card (100% Silent — Zero Pause Menu / Zero Keystrokes)
        diag_card = tk.Frame(tab, bg=COLORS["surface"], padx=16, pady=10)
        diag_card.pack(fill="x", pady=(0, 8))
        diag_hdr = tk.Frame(diag_card, bg=COLORS["surface"])
        diag_hdr.pack(fill="x")
        tk.Label(diag_hdr, text="100% SILENT BACKGROUND ENGINE (ZERO PAUSE / ZERO KEYSTROKES)", bg=COLORS["surface"], fg=COLORS["green"], font=FONTS["small"]).pack(side="left")
        ttk.Button(diag_hdr, text="Get VISE (Native Engine Save)", command=lambda: webbrowser.open("https://github.com/letilav0/VISE/releases/latest")).pack(side="right")
        self._backend_lbl = tk.Label(diag_card, text="", bg=COLORS["surface"], fg=COLORS["green"], font=FONTS["body_bold"], anchor="w")
        self._backend_lbl.pack(fill="x", pady=(4, 2))
        self._hook_diag_lbl = tk.Label(
            diag_card, text="", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"], anchor="w", justify="left", wraplength=760
        )
        self._hook_diag_lbl.pack(fill="x")

        # Activity Log
        log_card = tk.Frame(tab, bg=COLORS["surface"], padx=12, pady=8)
        log_card.pack(fill="both", expand=True)
        tk.Label(log_card, text="AUTOSAVE EVENT LOG", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 4))
        self._as_log_text = tk.Text(
            log_card, height=6, bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["mono"], relief="flat", state="disabled"
        )
        self._as_log_text.pack(fill="both", expand=True)

    # --- Tab 4: Restore Bin ---

    def _build_restore_bin_tab(self) -> None:
        tab = self._tab_restore
        top = tk.Frame(tab, bg=COLORS["surface"], padx=12, pady=10)
        top.pack(fill="x", pady=(6, 6))
        tk.Label(
            top,
            text=f"Soft-Delete Restore Bin — Retention: {self.manager.config.restore_bin_max_days} days / last {self.manager.config.restore_bin_max_items} deleted saves",
            bg=COLORS["surface"],
            fg=COLORS["text_muted"],
            font=FONTS["body_bold"],
        ).pack(side="left")
        ttk.Button(top, text="Empty Restore Bin", style="Danger.TButton", command=self._empty_restore_bin).pack(side="right")
        ttk.Button(top, text="Delete Permanently", command=self._perm_delete_selected_bin).pack(side="right", padx=(0, 6))
        ttk.Button(top, text="↩ Restore Selected", style="Success.TButton", command=self._restore_selected_bin).pack(side="right", padx=(0, 6))

        tree_wrap = tk.Frame(tab, bg=COLORS["surface"])
        tree_wrap.pack(fill="both", expand=True)
        cols = ("slot", "name", "category", "deleted_at", "saved", "size")
        self._bin_tree = ttk.Treeview(tree_wrap, columns=cols, show="headings", selectmode="browse")
        for col_id, txt, width in (
            ("slot", "Slot", 60),
            ("name", "Custom Name", 210),
            ("category", "Category", 140),
            ("deleted_at", "Deleted (UTC)", 150),
            ("saved", "Originally Saved", 150),
            ("size", "Size", 80),
        ):
            self._bin_tree.heading(col_id, text=txt)
            self._bin_tree.column(col_id, width=width, anchor="w")

        vsb = ttk.Scrollbar(tree_wrap, orient="vertical", command=self._bin_tree.yview)
        self._bin_tree.configure(yscrollcommand=vsb.set)
        self._bin_tree.pack(side="left", fill="both", expand=True)
        vsb.pack(side="right", fill="y")
        self._bin_tree.bind("<<TreeviewSelect>>", lambda _e: self._on_tree_select(self._bin_tree))

    # --- Tab 5: Settings ---

    def _build_settings_tab(self) -> None:
        tab = self._tab_settings

        # Save Source + File Explorer buttons
        src_card = tk.Frame(tab, bg=COLORS["surface"], padx=16, pady=12)
        src_card.pack(fill="x", pady=(6, 8))
        tk.Label(src_card, text="SAVE SOURCE & FILE EXPLORER SHORTCUTS", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 6))

        path_row = tk.Frame(src_card, bg=COLORS["surface"])
        path_row.pack(fill="x")
        all_paths = list(dict.fromkeys(
            ([self.manager.config.active_save_root] if self.manager.config.active_save_root else [])
            + self.env.detected_paths
            + self.manager.config.custom_save_paths
        ))
        self._save_path_var = tk.StringVar(value=self.manager.config.active_save_root)
        self._save_path_combo = ttk.Combobox(path_row, textvariable=self._save_path_var, values=all_paths)
        self._save_path_combo.pack(side="left", fill="x", expand=True, padx=(0, 6))
        self._save_path_combo.bind("<<ComboboxSelected>>", lambda _e: self._apply_save_path())
        ttk.Button(path_row, text="+", width=3, command=self._browse_add_save_path).pack(side="left", padx=(0, 6))
        ttk.Button(path_row, text="Apply", command=self._apply_save_path).pack(side="left")

        exp_row = tk.Frame(src_card, bg=COLORS["surface"])
        exp_row.pack(fill="x", pady=(8, 0))
        ttk.Button(exp_row, text="📂 Open Save Directory in Explorer", style="Accent.TButton", command=self._open_save_dir).pack(side="left", padx=(0, 8))
        ttk.Button(exp_row, text="📂 Open Archive Directory in Explorer", command=self._open_archive_dir).pack(side="left", padx=(0, 8))
        ttk.Button(exp_row, text="📂 Open VODKA Mods Folder", command=self._open_vodka_mods_dir).pack(side="left")

        # VODKA Mods Section Integration Card
        mod_card = tk.Frame(tab, bg=COLORS["surface"], padx=16, pady=12)
        mod_card.pack(fill="x", pady=(0, 8))
        tk.Label(mod_card, text="VODKA v0.8.1 MODS SECTION PLUGIN (GTA6SaveManager.asi)", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 4))
        self._settings_mod_lbl = tk.Label(
            mod_card, text=get_mod_status(self.base_dir)[1], bg=COLORS["surface"], fg=COLORS["green"], font=FONTS["small"], anchor="w", wraplength=780, justify="left"
        )
        self._settings_mod_lbl.pack(fill="x", pady=(0, 6))
        m_row = tk.Frame(mod_card, bg=COLORS["surface"])
        m_row.pack(fill="x")
        ttk.Button(m_row, text="Install / Repair in VODKA Mods Folder", command=self._install_vodka_mod_action).pack(side="left", padx=(0, 8))
        tk.Label(m_row, text="vodka.exe:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left", padx=(8, 4))
        self._vodka_exe_var = tk.StringVar(value=self.manager.config.vodka_exe_path or self.env.vodka_exe)
        ttk.Entry(m_row, textvariable=self._vodka_exe_var).pack(side="left", fill="x", expand=True, padx=(0, 6))
        ttk.Button(m_row, text="Re-Verify Hook", command=self._reverify_hook).pack(side="left")

        # Watcher & Overlay Settings
        opt_card = tk.Frame(tab, bg=COLORS["surface"], padx=16, pady=10)
        opt_card.pack(fill="x", pady=(0, 8))
        tk.Label(opt_card, text="FILE WATCHER & IN-GAME MENU", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 6))

        w_row = tk.Frame(opt_card, bg=COLORS["surface"])
        w_row.pack(fill="x", pady=2)
        self._watcher_var = tk.BooleanVar(value=self.manager.config.watcher_enabled)
        ttk.Checkbutton(
            w_row, text="Real-time Save Watcher (auto-archive with SHA-256 verification)", variable=self._watcher_var, command=self._toggle_watcher
        ).pack(side="left")

        o_row = tk.Frame(opt_card, bg=COLORS["surface"])
        o_row.pack(fill="x", pady=(6, 2))
        tk.Label(o_row, text="In-Game Menu Hotkey:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left")
        self._hotkey_var = tk.StringVar(value=self.manager.config.overlay_hotkey)
        cb_hk = ttk.Combobox(o_row, textvariable=self._hotkey_var, values=["F2", "F3", "F4", "F6", "F7", "F12", "INSERT"], state="readonly", width=10)
        cb_hk.pack(side="left", padx=(6, 14))
        cb_hk.bind("<<ComboboxSelected>>", lambda _e: self._apply_overlay_settings())

        self._pad_var = tk.BooleanVar(value=self.manager.config.overlay_controller_combo)
        ttk.Checkbutton(o_row, text="Controller Combo (LB + D-Pad Down)", variable=self._pad_var, command=self._apply_overlay_settings).pack(side="left")

        # Disk Usage Monitor & Maintenance
        disk_card = tk.Frame(tab, bg=COLORS["surface"], padx=16, pady=10)
        disk_card.pack(fill="x")
        tk.Label(disk_card, text="ARCHIVE DISK USAGE MONITOR & MAINTENANCE", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 6))
        self._disk_lbl = tk.Label(disk_card, text="Calculating...", bg=COLORS["surface"], fg=COLORS["text"], font=FONTS["body"], anchor="w")
        self._disk_lbl.pack(fill="x", pady=(0, 8))

        m_btns = tk.Frame(disk_card, bg=COLORS["surface"])
        m_btns.pack(fill="x")
        ttk.Button(m_btns, text="Prune Unlocked Autosaves (Keep 3)", command=self._prune_autosaves).pack(side="left", padx=(0, 8))
        ttk.Button(m_btns, text="Session Recovery Check", command=self._manual_session_recovery).pack(side="left", padx=(0, 8))
        ttk.Button(m_btns, text="Export Sidecar JSON", command=self._export_sidecar_json).pack(side="left")

    # --- Tab 6: About ---

    def _build_about_tab(self) -> None:
        tab = self._tab_about
        card = tk.Frame(tab, bg=COLORS["surface"], padx=22, pady=20)
        card.pack(fill="both", expand=True, pady=(6, 0))

        hdr = tk.Frame(card, bg=COLORS["surface"])
        hdr.pack(fill="x", pady=(0, 14))
        if self._about_icon_ref is not None:
            tk.Label(hdr, image=self._about_icon_ref, bg=COLORS["surface"]).pack(side="left", padx=(0, 18))

        meta = tk.Frame(hdr, bg=COLORS["surface"])
        meta.pack(side="left", fill="x", expand=True)
        tk.Label(meta, text=APP_NAME, bg=COLORS["surface"], fg=COLORS["text"], font=("Segoe UI Semibold", 17)).pack(anchor="w")
        tk.Label(
            meta,
            text=f"Version v{__version__}   •   Released {BUILD_DATE}   •   {TARGET_RUNTIME}",
            bg=COLORS["surface"],
            fg=COLORS["cyan"],
            font=FONTS["h2"],
        ).pack(anchor="w", pady=(4, 4))
        tk.Label(
            meta,
            text=f"Install Path: {self.base_dir}",
            bg=COLORS["surface"],
            fg=COLORS["text_muted"],
            font=FONTS["small"],
        ).pack(anchor="w")
        link = tk.Label(
            meta, text=f"GitHub: {REPO_URL}", bg=COLORS["surface"], fg=COLORS["accent"], font=FONTS["body_bold"], cursor="hand2"
        )
        link.pack(anchor="w", pady=(4, 0))
        link.bind("<Button-1>", lambda _e: webbrowser.open(REPO_URL))

        tk.Label(card, text="VERSION HISTORY", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(8, 6))
        hist = tk.Frame(card, bg=COLORS["surface_alt"], padx=16, pady=12)
        hist.pack(fill="both", expand=True)
        for ver, dt, bullets in CHANGELOG:
            tk.Label(
                hist, text=f"{ver}  ({dt})", bg=COLORS["surface_alt"], fg=COLORS["gold"], font=FONTS["h2"], anchor="w"
            ).pack(fill="x", pady=(6, 3))
            for b in bullets:
                tk.Label(
                    hist,
                    text=f"  • {b}",
                    bg=COLORS["surface_alt"],
                    fg=COLORS["text"],
                    font=FONTS["body"],
                    anchor="w",
                    wraplength=760,
                    justify="left",
                ).pack(fill="x", pady=1)

    # ------------------------------------------------------------------
    # Refresh & Selection Logic
    # ------------------------------------------------------------------

    def _start_ui_clock(self) -> None:
        if self._closed:
            return
        self._refresh_autosave_panel()
        self.root.after(1000, self._start_ui_clock)

    def _schedule_autosave_ui_refresh(self) -> None:
        if not self._closed:
            self.root.after(0, self._refresh_autosave_panel)

    def _refresh_autosave_panel(self) -> None:
        if self._closed:
            return
        en = self.autosave.enabled
        cd = self.autosave.formatted_countdown()
        st = self.autosave.state

        if en:
            self._hdr_autosave_btn.configure(text="Autosave: ON", style="Success.TButton")
            self._hdr_countdown_lbl.configure(
                text=f"⏱ {cd}", fg=COLORS["gold"] if st == AutosaveState.WARNING else COLORS["green"]
            )
            self._as_toggle_btn.configure(text="Disable Timed Autosave", style="Danger.TButton")
        else:
            self._hdr_autosave_btn.configure(text="Autosave: OFF", style="TButton")
            self._hdr_countdown_lbl.configure(text="--:--", fg=COLORS["text_muted"])
            self._as_toggle_btn.configure(text="Enable Timed Autosave", style="Accent.TButton")

        state_colors = {
            AutosaveState.DISABLED: COLORS["text_muted"],
            AutosaveState.IDLE: COLORS["green"],
            AutosaveState.WARNING: COLORS["gold"],
            AutosaveState.WAITING_SAFE: COLORS["cyan"],
            AutosaveState.SAVING: COLORS["gold"],
            AutosaveState.SKIPPED_BUSY: COLORS["amber"],
        }
        self._as_state_lbl.configure(text=st.value, fg=state_colors.get(st, COLORS["text"]))
        self._as_countdown_big.configure(text=cd)
        self._as_last_lbl.configure(text=f"Last Autosave: {self.autosave.last_autosave_at or 'Never'}")
        self._as_msg_lbl.configure(text=self.autosave.last_message)

        evictable_count = len(self.manager.db.list_evictable_autosaves(SaveCategory.AUTOSAVE.value))
        self._pool_usage_lbl.configure(
            text=f"{evictable_count} / {self.manager.config.autosave_pool_limit} unlocked rotating slots"
        )

        vise_avail, vise_reason = self.vise_trigger.is_available()
        self._backend_lbl.configure(
            text=f"Active Backend: {self.autosave.active_backend_name}",
            fg=COLORS["cyan"] if vise_avail else COLORS["green"],
        )
        self._hook_diag_lbl.configure(
            text=vise_reason
            + "  •  Never pauses the game, never sends keyboard inputs, and works while moving or in combat."
        )

    def refresh_all_views(self) -> None:
        if self._closed:
            return
        self._refresh_saves_tree()
        self._refresh_favorites_tree()
        self._refresh_restore_bin_tree()
        self._refresh_settings_disk_usage()
        if self.overlay.is_visible:
            self.overlay.refresh()

    def _refresh_saves_tree(self) -> None:
        sort_key = self._sort_map.get(self._sort_var.get(), "newest")
        records = self.manager.db.list_saves(
            category=self._cat_filter_var.get(),
            tag=self._tag_filter_var.get(),
            search_query=self._search_var.get(),
            sort_by=sort_key,
            pin_favorites=True,
        )
        sel = set(self._saves_tree.selection())
        self._saves_tree.delete(*self._saves_tree.get_children())
        for rec in records:
            self._record_cache[rec.id] = rec
            prot = ("★" if rec.is_favorite else "") + ("🔒" if rec.is_locked else "")
            pct = f"{rec.completion_pct:.2f}%" if rec.completion_pct is not None else "—"
            money = f"${rec.money:,}" if rec.money is not None else "—"
            tags_str = ", ".join(rec.tags)
            row_tags = []
            if rec.checksum_status != "Verified":
                row_tags.append("mismatch")
            elif rec.is_favorite:
                row_tags.append("fav")
            self._saves_tree.insert(
                "",
                "end",
                iid=rec.id,
                values=(
                    rec.slot_label,
                    prot or "—",
                    rec.custom_name,
                    rec.category,
                    rec.mission_name or "—",
                    pct,
                    money,
                    rec.save_timestamp.replace("T", " ").replace("Z", ""),
                    rec.checksum_status,
                    tags_str,
                ),
                tags=tuple(row_tags),
            )
        self._saves_count_lbl.configure(text=f"{len(records)} save(s)")
        for sid in sel:
            if self._saves_tree.exists(sid):
                self._saves_tree.selection_add(sid)

    def _refresh_favorites_tree(self) -> None:
        favs = self.manager.db.list_saves(favorites_only=True, sort_by="newest")
        self._fav_tree.delete(*self._fav_tree.get_children())
        for rec in favs:
            self._record_cache[rec.id] = rec
            pct = f"{rec.completion_pct:.2f}%" if rec.completion_pct is not None else "—"
            money = f"${rec.money:,}" if rec.money is not None else "—"
            self._fav_tree.insert(
                "",
                "end",
                iid=rec.id,
                values=(
                    rec.slot_label,
                    rec.custom_name,
                    rec.mission_name or "—",
                    pct,
                    money,
                    rec.save_timestamp.replace("T", " ").replace("Z", ""),
                    rec.notes[:60],
                ),
            )

    def _refresh_restore_bin_tree(self) -> None:
        deleted = self.manager.db.list_saves(only_deleted=True, sort_by="deleted_newest")
        self._bin_tree.delete(*self._bin_tree.get_children())
        for rec in deleted:
            self._record_cache[rec.id] = rec
            self._bin_tree.insert(
                "",
                "end",
                iid=rec.id,
                values=(
                    rec.slot_label,
                    rec.custom_name,
                    rec.category,
                    (rec.deleted_at or "").replace("T", " ").replace("Z", ""),
                    rec.save_timestamp.replace("T", " ").replace("Z", ""),
                    _fmt_mb(rec.size_bytes),
                ),
            )

    def _refresh_settings_disk_usage(self) -> None:
        u = self.manager.get_disk_usage()
        self._disk_lbl.configure(
            text=(
                f"Active Archives: {_fmt_mb(u['active_slots_bytes'])}   |   "
                f"Restore Bin: {_fmt_mb(u['restore_bin_bytes'])}   |   "
                f"Database: {_fmt_mb(u['database_bytes'])}   |   "
                f"Total: {_fmt_mb(u['total_bytes'])}"
            )
        )

    def _on_tree_select(self, tree: ttk.Treeview) -> None:
        sel = tree.selection()
        if not sel:
            self.info_panel.clear()
            return
        save_id = sel[0]
        rec = self.manager.db.get(save_id)
        if rec is None:
            self.info_panel.clear()
            return
        arch_path = self.manager.get_archive_path(rec)
        info = self.parser.parse(arch_path, rec.source_type)
        # Keep cached quick-sort fields fresh if newly decoded by V2 parser!
        if (rec.money is None and info.money is not None) or (rec.playtime_seconds is None and info.playtime_seconds is not None):
            rec.money = info.money
            rec.playtime_seconds = info.playtime_seconds
            rec.in_game_location = info.in_game_location or rec.in_game_location
            self.manager.db.update(rec)
        self.info_panel.show_record(rec, info, str(arch_path))

    # ------------------------------------------------------------------
    # Actions
    # ------------------------------------------------------------------

    def _set_status(self, text: str) -> None:
        if not self._closed:
            self._status_lbl.configure(text=text)

    def _open_save_dir(self) -> None:
        if self.manager.active_save_root:
            open_in_explorer(self.manager.active_save_root)

    def _open_archive_dir(self) -> None:
        open_in_explorer(self.manager.archives_dir)

    def _open_vodka_mods_dir(self) -> None:
        d = get_vodka_mods_dir()
        if d:
            open_in_explorer(d)

    def _install_vodka_mod_action(self) -> None:
        ok, msg = install_vodka_mod(self.base_dir)
        self._settings_mod_lbl.configure(text=get_mod_status(self.base_dir)[1])
        self._set_status(msg)
        self.toasts.show("VODKA Mods Plugin", msg, level="success" if ok else "warn")

    def _preview_warning_banner(self) -> None:
        """Preview the 3-second non-focus-stealing pre-autosave HUD warning countdown."""
        secs = self.autosave.warning_seconds
        def step(n: int) -> None:
            if self._closed:
                return
            self.warning_banner.update_countdown(n)
            if n > 0:
                self.root.after(1000, lambda: step(n - 1))
        step(secs)

    def _append_autosave_log(self, text: str) -> None:
        self._autosave_log_lines.append(text)
        self._autosave_log_lines = self._autosave_log_lines[-80:]
        self._as_log_text.configure(state="normal")
        self._as_log_text.delete("1.0", "end")
        self._as_log_text.insert("end", "\n".join(self._autosave_log_lines))
        self._as_log_text.see("end")
        self._as_log_text.configure(state="disabled")

    def _on_autosave_event(self, ev: AutosaveEvent) -> None:
        self.root.after(0, lambda: self._append_autosave_log(f"[{ev.timestamp}] {ev.title}: {ev.message}"))
        self.toasts.show(ev.title, ev.message, level=ev.level)

    def _on_live_save_changed(self, live: DetectedLiveSave) -> None:
        try:
            rec, created = self.manager.archive_live_save(live, allow_duplicate=False)
            if created:
                msg = f"Auto-archived {live.slot_id} -> {rec.slot_label} (SHA-256 Verified)"
                self.root.after(0, lambda: self._set_status(msg))
                self.root.after(0, self.refresh_all_views)
                if self.manager.config.autosave_notifications:
                    self.toasts.show("Save Archived", msg, level="success")
        except Exception as exc:
            err = f"Failed archiving {live.slot_id}: {exc}"
            self.root.after(0, lambda: self._set_status(err))
            self.toasts.show("Archive Warning", err, level="error")

    def _startup_session_recovery(self) -> None:
        if self._closed:
            return
        issues = self.manager.run_session_recovery_check()
        actionable = [i for i in issues if i.status != "ok"]
        if not actionable:
            self._set_status(f"Session Recovery Check passed ({len(issues)} live slot(s) verified).")
            return
        dlg = SessionRecoveryDialog(self.root, actionable)
        self.root.wait_window(dlg)
        if dlg.archive_now:
            self._sync_live_saves_action()

    def _manual_session_recovery(self) -> None:
        issues = self.manager.run_session_recovery_check()
        actionable = [i for i in issues if i.status != "ok"]
        if not actionable:
            messagebox.showinfo(
                "Session Recovery Check",
                f"All {len(issues)} live save slot(s) match their latest SHA-256 verified archive.",
                parent=self.root,
            )
            return
        dlg = SessionRecoveryDialog(self.root, actionable)
        self.root.wait_window(dlg)
        if dlg.archive_now:
            self._sync_live_saves_action()

    def _sync_live_saves_action(self) -> None:
        try:
            added = self.manager.sync_all_live_saves()
            self.watcher.seed_baseline()
            self.refresh_all_views()
            msg = (
                f"Synced {len(added)} new live save(s) with SHA-256 verification."
                if added
                else "All live saves are already archived and up to date."
            )
            self._set_status(msg)
            self.toasts.show("Live Sync", msg, level="success" if added else "info")
        except Exception as exc:
            self.toasts.show("Sync Failed", str(exc), level="error")

    def _open_snapshot_dialog(self) -> None:
        root = self.manager.active_save_root
        slots = [s.slot_id for s in scan_live_saves(root, self.manager.config.auto_archive_profile_containers)] if root else []
        dlg = SnapshotDialog(self.root, slots)
        self.root.wait_window(dlg)
        if not dlg.result:
            return
        try:
            recs = self.manager.snapshot_now(**dlg.result)
            self.refresh_all_views()
            msg = f"Snapshot created: {recs[0].slot_label} ({recs[0].custom_name})"
            self._set_status(msg)
            self.toasts.show("Snapshot Verified", msg, level="success")
        except Exception as exc:
            messagebox.showerror("Snapshot Failed", str(exc), parent=self.root)

    def _quick_snapshot_from_overlay(self) -> None:
        try:
            recs = self.manager.snapshot_now(
                custom_name="Quick In-Game Snapshot",
                notes="Captured via V2 In-Game Menu",
                category=SaveCategory.MANUAL.value,
            )
            self.refresh_all_views()
            self.toasts.show("Snapshot Verified", f"Saved {recs[0].slot_label}", level="success")
        except Exception as exc:
            self.toasts.show("Snapshot Failed", str(exc), level="error")

    def _load_selected(self) -> None:
        sel = self._saves_tree.selection()
        if not sel:
            messagebox.showinfo("Load Save", "Select a save slot first.", parent=self.root)
            return
        self._load_save_by_id(sel[0])

    def _dialog_parent(self) -> tk.Misc:
        if self.overlay.is_visible and self.overlay._win is not None and self.overlay._win.winfo_exists():
            return self.overlay._win
        return self.root

    def _load_save_by_id(self, save_id: str) -> None:
        rec = self.manager.db.get(save_id)
        if rec is None:
            return
        confirm = messagebox.askyesno(
            "Confirm Atomic Load / Swap",
            f"Activate {rec.slot_label} ('{rec.custom_name}') into live slot {rec.original_slot_id}?\n\n"
            "Safety guarantee:\n"
            "• Your currently active live save will be backed up with SHA-256 FIRST.\n"
            "• Files are staged, checksum-verified, and swapped atomically.",
            parent=self._dialog_parent(),
        )
        if not confirm:
            return
        self.watcher.pause()
        try:
            restored_path, pre_backup = self.manager.load_save_atomic(save_id, backup_live_first=True)
            self.refresh_all_views()
            extra = f" (Pre-swap backup: {pre_backup.slot_label})" if pre_backup else ""
            msg = f"Loaded {rec.slot_label} -> {restored_path.name}{extra}"
            self._set_status(msg)
            self.toasts.show("Save Loaded Atomically", msg, level="success")
        except (ChecksumMismatchError, SaveManagerError) as exc:
            messagebox.showerror("Load Aborted Safely", str(exc), parent=self._dialog_parent())
        finally:
            self.watcher.resume(resync=True)

    def _verify_save_by_id(self, save_id: str) -> None:
        ok, reason = self.manager.verify_record(save_id)
        self.refresh_all_views()
        rec = self.manager.db.get(save_id)
        if rec:
            arch_path = self.manager.get_archive_path(rec)
            self.info_panel.show_record(rec, self.parser.parse(arch_path, rec.source_type), str(arch_path))
        if ok:
            self.toasts.show("SHA-256 Verified", f"Archive integrity verified: {reason}", level="success")
        else:
            messagebox.showwarning("Checksum Mismatch", reason, parent=self._dialog_parent())

    def _toggle_favorite_by_id(self, save_id: str) -> None:
        rec = self.manager.db.get(save_id)
        if not rec:
            return
        updated = self.manager.set_favorite(save_id, not rec.is_favorite)
        self.refresh_all_views()
        arch_path = self.manager.get_archive_path(updated)
        self.info_panel.show_record(updated, self.parser.parse(arch_path, updated.source_type), str(arch_path))

    def _toggle_lock_by_id(self, save_id: str) -> None:
        rec = self.manager.db.get(save_id)
        if not rec:
            return
        updated = self.manager.set_locked(save_id, not rec.is_locked)
        self.refresh_all_views()
        arch_path = self.manager.get_archive_path(updated)
        self.info_panel.show_record(updated, self.parser.parse(arch_path, updated.source_type), str(arch_path))

    def _edit_selected(self) -> None:
        sel = self._saves_tree.selection()
        if sel:
            self._edit_save_by_id(sel[0])

    def _edit_save_by_id(self, save_id: str) -> None:
        rec = self.manager.db.get(save_id)
        if not rec:
            return
        dlg = EditSaveDialog(self._dialog_parent(), rec)
        self.root.wait_window(dlg)
        if not dlg.result:
            return
        updated = self.manager.update_metadata(save_id, **dlg.result)
        self.refresh_all_views()
        arch_path = self.manager.get_archive_path(updated)
        self.info_panel.show_record(updated, self.parser.parse(arch_path, updated.source_type), str(arch_path))

    def _export_save_by_id(self, save_id: str) -> None:
        rec = self.manager.db.get(save_id)
        if not rec:
            return
        default_name = f"GTA6_{rec.slot_label[1:]}_{rec.original_slot_id}.zip"
        dest = filedialog.asksaveasfilename(
            parent=self._dialog_parent(),
            title="Export Verified Save Bundle (.zip)",
            defaultextension=".zip",
            initialfile=default_name,
            filetypes=[("Save Bundle ZIP", "*.zip")],
        )
        if not dest:
            return
        try:
            out = self.manager.export_zip_bundle(save_id, Path(dest))
            self.toasts.show("Export Complete", f"Saved bundle to {out.name}", level="success")
        except Exception as exc:
            messagebox.showerror("Export Failed", str(exc), parent=self._dialog_parent())

    def _import_zip_action(self) -> None:
        src = filedialog.askopenfilename(
            parent=self._dialog_parent(),
            title="Import Verified Save Bundle (.zip)",
            filetypes=[("Save Bundle ZIP", "*.zip")],
        )
        if not src:
            return
        try:
            rec = self.manager.import_zip_bundle(Path(src))
            self.refresh_all_views()
            self.toasts.show("Import Verified", f"Imported as {rec.slot_label} ({rec.custom_name})", level="success")
        except Exception as exc:
            messagebox.showerror("Import Failed", str(exc), parent=self._dialog_parent())

    def _delete_save_by_id(self, save_id: str) -> None:
        rec = self.manager.db.get(save_id)
        if not rec:
            return
        dlg = ConfirmDeleteDialog(self._dialog_parent(), rec, permanent=rec.is_deleted)
        self.root.wait_window(dlg)
        if not dlg.confirmed:
            return
        try:
            if rec.is_deleted:
                self.manager.permanently_delete(save_id)
                self._set_status(f"Permanently deleted {rec.slot_label}.")
            else:
                if rec.is_protected and dlg.unlock_requested:
                    self.manager.set_locked(save_id, False)
                self.manager.soft_delete(save_id)
                self._set_status(f"Moved {rec.slot_label} to Restore Bin.")
            self.info_panel.clear()
            self.refresh_all_views()
        except ProtectedSaveError as exc:
            messagebox.showwarning("Protected Save", str(exc), parent=self._dialog_parent())
        except Exception as exc:
            messagebox.showerror("Delete Error", str(exc), parent=self._dialog_parent())

    def _compare_selected_saves(self) -> None:
        sel = list(self._saves_tree.selection())
        if len(sel) < 2:
            all_recs = self.manager.db.list_saves(sort_by="newest")
            if len(all_recs) < 2:
                messagebox.showinfo(
                    "Compare Saves",
                    "Archive at least 2 saves first (Ctrl+Click two rows to compare specific slots).",
                    parent=self._dialog_parent(),
                )
                return
            if len(sel) == 1:
                other = next((r.id for r in all_recs if r.id != sel[0]), all_recs[1].id)
                sel = [sel[0], other]
            else:
                sel = [all_recs[0].id, all_recs[1].id]

        rec_a = self.manager.db.get(sel[0])
        rec_b = self.manager.db.get(sel[1])
        if not rec_a or not rec_b:
            return
        info_a = self.parser.parse(self.manager.get_archive_path(rec_a), rec_a.source_type)
        info_b = self.parser.parse(self.manager.get_archive_path(rec_b), rec_b.source_type)
        summary = compare_saves(rec_a, info_a, rec_b, info_b)
        CompareSavesDialog(self._dialog_parent(), summary)

    # --- Restore Bin actions ---

    def _restore_selected_bin(self) -> None:
        sel = self._bin_tree.selection()
        if not sel:
            return
        rec = self.manager.restore_from_bin(sel[0])
        self.refresh_all_views()
        self.toasts.show("Restored", f"{rec.slot_label} restored to active library.", level="success")

    def _perm_delete_selected_bin(self) -> None:
        sel = self._bin_tree.selection()
        if sel:
            self._delete_save_by_id(sel[0])

    def _empty_restore_bin(self) -> None:
        items = self.manager.db.list_saves(only_deleted=True)
        if not items:
            return
        if not messagebox.askyesno(
            "Empty Restore Bin",
            f"Permanently delete all {len(items)} save(s) in the Restore Bin? This cannot be undone.",
            parent=self.root,
        ):
            return
        n = self.manager.empty_restore_bin()
        self.info_panel.clear()
        self.refresh_all_views()
        self._set_status(f"Emptied Restore Bin ({n} save(s) removed).")

    # --- Autosave actions ---

    def _toggle_autosave(self) -> None:
        new_state = self.autosave.toggle()
        self._refresh_autosave_panel()
        self.toasts.show(
            "Timed Autosave",
            f"Autosave {'ENABLED' if new_state else 'DISABLED'} ({self.autosave.interval_minutes} min, {self.autosave.active_backend_name})",
            level="success" if new_state else "info",
        )

    def _set_autosave_interval(self, minutes: int) -> None:
        self._custom_min_var.set(str(minutes))
        self.autosave.set_interval_minutes(minutes)
        self._refresh_autosave_panel()

    def _apply_custom_interval(self) -> None:
        try:
            mins = int(self._custom_min_var.get().strip())
            if mins < 1 or mins > 240:
                raise ValueError
        except ValueError:
            messagebox.showwarning("Invalid Interval", "Enter a whole number between 1 and 240 minutes.", parent=self.root)
            return
        self.autosave.set_interval_minutes(mins)
        self._refresh_autosave_panel()

    def _apply_warning_options(self) -> None:
        try:
            self.autosave.set_warning_options(bool(self._warn_enabled_var.get()), int(self._warn_sec_var.get()))
        except Exception:
            pass

    def _apply_pool_cap(self) -> None:
        try:
            cap = int(self._pool_cap_var.get())
        except Exception:
            return
        self.autosave.set_pool_limit(cap)
        self.refresh_all_views()
        self._refresh_autosave_panel()

    def _save_notif_prefs(self) -> None:
        self.manager.config.autosave_notifications = bool(self._notif_var.get())
        self.manager.config.autosave_sound = bool(self._sound_var.get())
        self.manager.save_config()

    def _manual_trigger_autosave(self) -> None:
        res = self.autosave.trigger_once_now()
        self._refresh_autosave_panel()
        self.refresh_all_views()
        self._set_status(res.message)

    # --- Settings actions ---

    def _browse_add_save_path(self) -> None:
        chosen = filedialog.askdirectory(parent=self.root, title="Select GTA 6 (VODKA / LARP) Save Folder")
        if not chosen:
            return
        if chosen not in self.manager.config.custom_save_paths:
            self.manager.config.custom_save_paths.append(chosen)
        vals = list(self._save_path_combo["values"])
        if chosen not in vals:
            vals.append(chosen)
            self._save_path_combo["values"] = vals
        self._save_path_var.set(chosen)
        self._apply_save_path()

    def _apply_save_path(self) -> None:
        p = self._save_path_var.get().strip()
        if not p or not Path(p).is_dir():
            messagebox.showwarning("Invalid Path", "Selected save directory does not exist.", parent=self.root)
            return
        self.manager.config.active_save_root = p
        self.manager.save_config()
        self.watcher.seed_baseline()
        self._path_status_lbl.configure(text=f"Save Path: {p}")
        self._set_status(f"Active save path switched to {p}")

    def _reverify_hook(self) -> None:
        exe = self._vodka_exe_var.get().strip()
        self.manager.config.vodka_exe_path = exe
        self.manager.save_config()
        self.hook_trigger.vodka_exe_path = Path(exe)
        self.hook_trigger.diagnose(force_refresh=True)
        self.autosave.refresh_backend()
        self._refresh_autosave_panel()

    def _toggle_watcher(self) -> None:
        en = bool(self._watcher_var.get())
        self.manager.config.watcher_enabled = en
        self.manager.save_config()
        if en:
            self.watcher.start()
        else:
            self.watcher.stop()

    def _apply_overlay_settings(self) -> None:
        hk = self._hotkey_var.get()
        pad = bool(self._pad_var.get())
        self.manager.config.overlay_hotkey = hk
        self.manager.config.overlay_controller_combo = pad
        self.manager.save_config()
        self.hotkeys.set_overlay_hotkey(hk)
        self.hotkeys.set_controller_enabled(pad)

    def _prune_autosaves(self) -> None:
        n = self.manager.prune_unlocked_autosaves(keep_latest=3)
        self.refresh_all_views()
        self.toasts.show("Prune Complete", f"Pruned {n} older unlocked autosave(s) (Favorites & Manual untouched).", level="info")

    def _export_sidecar_json(self) -> None:
        dest = filedialog.asksaveasfilename(
            parent=self.root,
            title="Export Sidecar Metadata JSON",
            defaultextension=".json",
            initialfile="gta6_save_metadata.json",
            filetypes=[("JSON Files", "*.json")],
        )
        if not dest:
            return
        self.manager.db.export_sidecar_json(Path(dest))
        self.toasts.show("Metadata Exported", f"Sidecar JSON written to {Path(dest).name}", level="success")

    # ------------------------------------------------------------------
    # Lifecycle
    # ------------------------------------------------------------------

    def run(self) -> None:
        self.root.mainloop()

    def shutdown(self) -> None:
        if self._closed:
            return
        self._closed = True
        self.hotkeys.stop()
        self.autosave.stop()
        self.watcher.stop()
        self.toasts.dismiss()
        self.warning_banner.hide()
        self.overlay.destroy()
        self.manager.save_config()
        self.manager.close()
        try:
            self.root.destroy()
        except Exception:
            pass
