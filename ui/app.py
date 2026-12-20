"""V3.0.0 Redesigned UX Desktop Companion App & In-Game-First Coordinator.

UX Architecture:
  - Left Navigation Sidebar: Brand + Quick Actions (Snapshot, Sync, Undo Last Load) +
    7 logically ordered views + Live Game / Autosave footer.
  - Center Workspace: Focused page headers with plain-language supporting text,
    hover tooltips on every control, right-click context menus, and keyboard shortcuts.
  - Right Contextual Inspector: Shown on Save Library, Story Timeline, and Restore Bin;
    automatically hidden on Autosave, Library Health, Settings, and About for spacious layouts.
"""
from __future__ import annotations

import logging
import tkinter as tk
import webbrowser
from pathlib import Path
from tkinter import filedialog, messagebox, simpledialog, ttk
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
from ui.tooltips import add_tooltip, build_kpi_tile, build_page_header, build_section_card
from version import (
    APP_NAME,
    BUILD_DATE,
    CHANGELOG,
    REPO_URL,
    TARGET_RUNTIME,
    VISE_RELEASES_URL,
    __version__,
)
from vodka_mod.vodka_installer import (
    get_mod_status,
    get_vodka_mods_dir,
    install_vodka_mod,
)

logger = logging.getLogger("gta6_save_manager.ui")

SIDEBAR_BG = "#10141D"
NAV_ACTIVE_BG = "#1D2638"
PAGES_WITH_INSPECTOR = {"library", "timeline", "bin"}


def _fmt_mb(n_bytes: int) -> str:
    if n_bytes < 1024:
        return f"{n_bytes} B"
    if n_bytes < 1024 * 1024:
        return f"{n_bytes / 1024:.1f} KB"
    return f"{n_bytes / (1024 * 1024):.2f} MB"


class SaveManagerApp:
    """V3.0.0 Production Coordinator for In-Game Menu + Optional Desktop Companion App."""

    def __init__(
        self,
        base_dir: Path,
        env: DetectedEnvironment,
        config: AppConfig,
        *,
        data_dir: Optional[Path] = None,
        in_game_only: bool = False,
        watch_game: bool = False,
        show_recovery_popup: bool = True,
    ):
        self.base_dir = base_dir
        self.data_dir = data_dir or base_dir
        self.assets_dir = base_dir / "assets"
        self.env = env
        self.in_game_only = in_game_only
        self.watch_game = watch_game
        self._game_seen_running = False
        self.parser: ISaveParser = create_default_parser()

        def parser_adapter(path: Path, source_type: str) -> Dict:
            return self.parser.parse(path, source_type).to_manager_dict()

        self.manager = SaveManager(base_dir=self.data_dir, config=config, parser_fn=parser_adapter)

        self.safe_trigger = SilentBackgroundArchiverTrigger(require_game_running=False)
        vodka_dir = Path(env.vodka_dir) if env.vodka_dir else None
        self.vise_trigger = ViseSilentNativeTrigger(vodka_dir)
        vodka_exe = Path(config.vodka_exe_path or env.vodka_exe or "")
        dll_path = base_dir / "overlay" / "native_hook" / "build" / "Release" / "vodka_autosave_hook.dll"
        self.hook_trigger = VodkaHookTrigger(vodka_exe, dll_path)

        self.root = tk.Tk()
        self.root.title(f"{APP_NAME} v{__version__}  •  VODKA v0.8.1")
        self.root.geometry("1360x820")
        self.root.minsize(1140, 700)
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
            on_undo_swap=self._undo_last_swap_action,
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
        self._nav_buttons: Dict[str, tk.Frame] = {}
        self._nav_labels: Dict[str, tk.Label] = {}
        self._nav_accents: Dict[str, tk.Frame] = {}
        self._pages: Dict[str, tk.Frame] = {}
        self._active_page: str = "library"
        self._fav_only_filter: bool = False
        self._hdr_icon_ref = None
        self._about_icon_ref = None
        self._closed = False

        self._build_ui()
        self._bind_shortcuts()
        self.root.protocol("WM_DELETE_WINDOW", self._on_companion_close)

        # Start background services
        if config.watcher_enabled:
            self.watcher.start()
        self.autosave.start()
        self.hotkeys.start()

        self._switch_page("library")
        self.refresh_all_views()
        self._refresh_autosave_panel()
        self._start_ui_clock()

        if self.in_game_only:
            self.root.withdraw()
            self.root.after(
                350,
                lambda: self.toasts.show(
                    f"GTA 6 Save Manager v{__version__} Active",
                    f"Press {config.overlay_hotkey} or LB + D-Pad Down anytime in-game for the Save Menu.",
                    level="info",
                    duration_ms=4200,
                ),
            )
            self.root.after(800, self._silent_initial_sync)
        elif show_recovery_popup:
            self.root.after(400, self._startup_session_recovery)

        if self.watch_game:
            self.root.after(5000, self._poll_game_lifecycle)

    # ------------------------------------------------------------------
    # Window Lifecycle & Keyboard Shortcuts
    # ------------------------------------------------------------------

    def _bind_shortcuts(self) -> None:
        self.root.bind("<Control-s>", lambda _e: self._open_snapshot_dialog())
        self.root.bind("<Control-S>", lambda _e: self._open_snapshot_dialog())
        self.root.bind("<Control-r>", lambda _e: self._sync_live_saves_action())
        self.root.bind("<Control-R>", lambda _e: self._sync_live_saves_action())
        self.root.bind("<Control-f>", lambda _e: self._focus_search())
        self.root.bind("<Control-F>", lambda _e: self._focus_search())

    def _focus_search(self) -> None:
        self._switch_page("library")
        if hasattr(self, "_search_entry"):
            self._search_entry.focus_set()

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
            self.root.withdraw()
            self.toasts.show(
                "Companion Minimized to In-Game Mode",
                f"In-Game Menu remains active ({self.manager.config.overlay_hotkey} / LB+Down). Use Settings → Quit to exit completely.",
                level="info",
                duration_ms=3400,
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
            logger.info("vodka.exe closed; exiting attached in-game Save Manager cleanly.")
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
        except Exception:
            logger.exception("Silent initial sync failed")

    # ------------------------------------------------------------------
    # Shell Layout: Left Sidebar + Center Workspace + Contextual Inspector
    # ------------------------------------------------------------------

    def _load_ui_icons(self) -> None:
        png34 = self.assets_dir / "app_icon_34.png"
        png92 = self.assets_dir / "app_icon_92.png"
        if png34.is_file() and png92.is_file():
            try:
                self._hdr_icon_ref = tk.PhotoImage(file=str(png34))
                self._about_icon_ref = tk.PhotoImage(file=str(png92))
                return
            except Exception:
                pass
        png = self.assets_dir / "app_icon.png"
        if not png.is_file():
            return
        try:
            from PIL import Image, ImageTk

            im = Image.open(png)
            self._hdr_icon_ref = ImageTk.PhotoImage(im.resize((34, 34), Image.Resampling.LANCZOS))
            self._about_icon_ref = ImageTk.PhotoImage(im.resize((92, 92), Image.Resampling.LANCZOS))
        except Exception:
            pass

    def _build_ui(self) -> None:
        self._load_ui_icons()

        shell = tk.Frame(self.root, bg=COLORS["bg"])
        shell.pack(fill="both", expand=True)

        # 1. Left Navigation Rail
        sidebar = tk.Frame(shell, bg=SIDEBAR_BG, width=238)
        sidebar.pack(side="left", fill="y")
        sidebar.pack_propagate(False)
        self._build_sidebar(sidebar)

        # 2. Contextual Right Inspector (packed/unpacked per page!)
        self._inspector_host = tk.Frame(shell, bg=COLORS["bg"])
        self.info_panel = SaveInfoPanel(
            self._inspector_host,
            on_load=self._load_save_by_id,
            on_verify=self._verify_save_by_id,
            on_favorite=self._toggle_favorite_by_id,
            on_lock=self._toggle_lock_by_id,
            on_edit=self._edit_save_by_id,
            on_export=self._export_save_by_id,
            on_delete=self._delete_save_by_id,
        )
        self.info_panel.pack(fill="both", expand=True)

        # 3. Center Workspace
        self._workspace = tk.Frame(shell, bg=COLORS["bg"], padx=16, pady=14)
        self._workspace.pack(side="left", fill="both", expand=True)

        for key in ("library", "timeline", "autosave", "health", "bin", "settings", "about"):
            self._pages[key] = tk.Frame(self._workspace, bg=COLORS["bg"])

        self._build_library_page(self._pages["library"])
        self._build_timeline_page(self._pages["timeline"])
        self._build_autosave_page(self._pages["autosave"])
        self._build_health_page(self._pages["health"])
        self._build_bin_page(self._pages["bin"])
        self._build_settings_page(self._pages["settings"])
        self._build_about_page(self._pages["about"])

        # Bottom Status Bar
        status_bar = tk.Frame(self.root, bg=COLORS["surface"], padx=14, pady=5)
        status_bar.pack(fill="x", side="bottom")
        self._status_lbl = tk.Label(
            status_bar, text="Ready • All archives SHA-256 protected", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"], anchor="w"
        )
        self._status_lbl.pack(side="left", fill="x", expand=True)
        self._path_status_lbl = tk.Label(
            status_bar,
            text=f"Live Saves: {self.manager.config.active_save_root or 'Not configured'}",
            bg=COLORS["surface"],
            fg=COLORS["text_dim"],
            font=FONTS["small"],
            anchor="e",
        )
        self._path_status_lbl.pack(side="right")

    def _build_sidebar(self, sidebar: tk.Frame) -> None:
        # Brand Block
        brand = tk.Frame(sidebar, bg=SIDEBAR_BG, padx=14, pady=14)
        brand.pack(fill="x")
        if self._hdr_icon_ref is not None:
            tk.Label(brand, image=self._hdr_icon_ref, bg=SIDEBAR_BG).pack(side="left", padx=(0, 10))
        btxt = tk.Frame(brand, bg=SIDEBAR_BG)
        btxt.pack(side="left", fill="x", expand=True)
        tk.Label(btxt, text="GTA 6 Save Mgr", bg=SIDEBAR_BG, fg=COLORS["text"], font=FONTS["h2"], anchor="w").pack(fill="x")
        tk.Label(btxt, text=f"v{__version__}  •  {self.env.runtime_name}", bg=SIDEBAR_BG, fg=COLORS["cyan"], font=("Segoe UI Semibold", 8), anchor="w").pack(fill="x")

        # Primary Actions Box
        act = tk.Frame(sidebar, bg=SIDEBAR_BG, padx=12, pady=4)
        act.pack(fill="x")

        btn_snap = ttk.Button(act, text="⚡  Snapshot Now", style="Accent.TButton", command=self._open_snapshot_dialog)
        btn_snap.pack(fill="x", pady=(0, 5))
        add_tooltip(btn_snap, "Instantly archive your current live GTA 6 save with SHA-256 verification and optional note/tags (Shortcut: Ctrl+S).")

        btn_sync = ttk.Button(act, text="↻  Sync Live Saves", command=self._sync_live_saves_action)
        btn_sync.pack(fill="x", pady=(0, 5))
        add_tooltip(btn_sync, "Scan your live VODKA save directory and archive any new or updated saves not yet in your library (Shortcut: Ctrl+R).")

        self._btn_undo = ttk.Button(act, text="↩  Undo Last Load", command=self._undo_last_swap_action)
        self._btn_undo.pack(fill="x", pady=(0, 6))
        self._undo_tip = add_tooltip(
            self._btn_undo,
            "Instantly restore the automatic Pre-Swap Backup created the last time you loaded an archived save.",
        )

        ttk.Separator(sidebar, orient="horizontal").pack(fill="x", padx=12, pady=6)

        # Navigation Rail
        nav_items = [
            ("library", "📚  Save Library", "Browse, search, favorite, compare, and safely load unlimited archived saves."),
            ("timeline", "🗺  Story Timeline", "View mission progression milestones with completion, money, and playtime deltas."),
            ("autosave", "⏱  Silent Autosave", "Configure 100% background timed autosaving (zero pause menu, zero keystrokes)."),
            ("health", "🛡  Library Health", "Audit SHA-256 checksums, clean up identical duplicates, and export full library backups."),
            ("bin", "🗑  Restore Bin", "Recover soft-deleted saves kept safely for up to 30 days / last 20 deletes."),
            ("settings", "⚙  Settings", "Configure save paths, open folders in Explorer, install VODKA Mods plugin, and set overlay hotkeys."),
            ("about", "ℹ  About & Help", f"Version v{__version__} details, quick-start cheat sheet, changelog, and GitHub link."),
        ]
        nav_wrap = tk.Frame(sidebar, bg=SIDEBAR_BG, padx=8)
        nav_wrap.pack(fill="x", expand=False)

        for key, label, tip in nav_items:
            row = tk.Frame(nav_wrap, bg=SIDEBAR_BG, cursor="hand2")
            row.pack(fill="x", pady=2)
            accent = tk.Frame(row, bg=SIDEBAR_BG, width=4)
            accent.pack(side="left", fill="y", padx=(0, 6))
            lbl = tk.Label(
                row, text=label, bg=SIDEBAR_BG, fg=COLORS["text_muted"], font=FONTS["body_bold"], anchor="w", padx=6, pady=7
            )
            lbl.pack(side="left", fill="x", expand=True)
            for w in (row, accent, lbl):
                w.bind("<Button-1>", lambda _e, k=key: self._switch_page(k))
            add_tooltip(row, tip)
            add_tooltip(lbl, tip)
            self._nav_buttons[key] = row
            self._nav_labels[key] = lbl
            self._nav_accents[key] = accent

        # Footer: Live Game & Autosave Status + In-Game Menu Trigger
        footer = tk.Frame(sidebar, bg=COLORS["surface"], padx=12, pady=10, highlightthickness=1, highlightbackground=COLORS["border"])
        footer.pack(side="bottom", fill="x", padx=10, pady=10)

        self._game_state_lbl = tk.Label(
            footer, text="○ GTA 6 (VODKA): Standby", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"], anchor="w"
        )
        self._game_state_lbl.pack(fill="x", pady=(0, 6))
        add_tooltip(self._game_state_lbl, "Detects whether vodka.exe / larp.exe is currently running on your PC.")

        self._side_autosave_btn = ttk.Button(footer, text="Autosave: OFF", command=self._toggle_autosave)
        self._side_autosave_btn.pack(fill="x", pady=(0, 4))
        add_tooltip(self._side_autosave_btn, "Quickly toggle the 100% Silent Background Timed Autosaver On or Off (Hotkey: F8).")

        self._side_cd_lbl = tk.Label(
            footer, text="Next save: --:--", bg=COLORS["surface"], fg=COLORS["text_dim"], font=("Segoe UI", 8), anchor="w"
        )
        self._side_cd_lbl.pack(fill="x", pady=(0, 8))

        btn_ov = ttk.Button(footer, text=f"🎮  In-Game Menu ({self.manager.config.overlay_hotkey})", command=self.overlay.toggle)
        btn_ov.pack(fill="x")
        add_tooltip(btn_ov, f"Open the translucent In-Game Overlay Menu (also toggled in-game with {self.manager.config.overlay_hotkey} or Xbox LB + D-Pad Down).")

    def _switch_page(self, page_key: str) -> None:
        self._active_page = page_key
        for k, frame in self._pages.items():
            frame.pack_forget()
            active = k == page_key
            bg = NAV_ACTIVE_BG if active else SIDEBAR_BG
            self._nav_buttons[k].configure(bg=bg)
            self._nav_labels[k].configure(bg=bg, fg=COLORS["text"] if active else COLORS["text_muted"])
            self._nav_accents[k].configure(bg=COLORS["accent"] if active else bg)

        self._pages[page_key].pack(fill="both", expand=True)

        # Contextual inspector: show only where save inspection is relevant!
        if page_key in PAGES_WITH_INSPECTOR:
            if not self._inspector_host.winfo_ismapped():
                self._inspector_host.pack(side="right", fill="y", padx=(0, 0))
        else:
            self._inspector_host.pack_forget()

        if page_key == "timeline":
            self._refresh_timeline()
        elif page_key == "health":
            self._refresh_health_page()

    # ------------------------------------------------------------------
    # Page 1: Save Library
    # ------------------------------------------------------------------

    def _build_library_page(self, page: tk.Frame) -> None:
        build_page_header(
            page,
            "Save Library",
            "Unlimited SHA-256 verified save slots organized outside GTA 6's 15-slot cap. Double-click to edit notes/tags, Ctrl+Click 2 rows to Compare, or right-click any save for quick actions.",
        )

        # Live in GTA 6 Now status strip
        live_card = tk.Frame(page, bg=COLORS["surface"], padx=12, pady=8, highlightthickness=1, highlightbackground=COLORS["border"])
        live_card.pack(fill="x", pady=(0, 8))
        live_top = tk.Frame(live_card, bg=COLORS["surface"])
        live_top.pack(fill="x")
        tk.Label(live_top, text="LIVE IN GTA 6 NOW", bg=COLORS["surface"], fg=COLORS["cyan"], font=("Segoe UI Semibold", 8)).pack(side="left")
        btn_open_s = ttk.Button(live_top, text="📂 Save Folder", command=self._open_save_dir)
        btn_open_s.pack(side="right")
        add_tooltip(btn_open_s, "Open your live VODKA GTA 6 save directory in Windows File Explorer.")
        btn_open_a = ttk.Button(live_top, text="📂 Archive Folder", command=self._open_archive_dir)
        btn_open_a.pack(side="right", padx=(0, 6))
        add_tooltip(btn_open_a, "Open your standalone Save Manager archive directory in Windows File Explorer.")

        self._live_slots_lbl = tk.Label(
            live_card,
            text="Inspecting live GTA 6 slots...",
            bg=COLORS["surface"],
            fg=COLORS["text"],
            font=FONTS["small"],
            anchor="w",
            wraplength=680,
            justify="left",
        )
        self._live_slots_lbl.pack(fill="x", pady=(4, 0))

        # Search & Filter Strip
        flt = tk.Frame(page, bg=COLORS["surface"], padx=10, pady=8, highlightthickness=1, highlightbackground=COLORS["border"])
        flt.pack(fill="x", pady=(0, 6))

        tk.Label(flt, text="Search:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left")
        self._search_var = tk.StringVar()
        self._search_var.trace_add("write", lambda *_: self._refresh_saves_tree())
        self._search_entry = ttk.Entry(flt, textvariable=self._search_var, width=20)
        self._search_entry.pack(side="left", padx=(4, 8))
        add_tooltip(self._search_entry, "Filter saves by name, mission, location, tag, slot #, or notes (Shortcut: Ctrl+F).")

        self._fav_pill_btn = ttk.Button(flt, text="☆ Favorites Only", command=self._toggle_fav_filter_pill)
        self._fav_pill_btn.pack(side="left", padx=(0, 8))
        add_tooltip(self._fav_pill_btn, "Show only ★ Favorite saves (all Favorites are automatically lock-protected).")

        self._cat_filter_var = tk.StringVar(value="All")
        cb_cat = ttk.Combobox(
            flt, textvariable=self._cat_filter_var, values=["All"] + [c.value for c in SaveCategory], state="readonly", width=16
        )
        cb_cat.pack(side="left", padx=(0, 6))
        cb_cat.bind("<<ComboboxSelected>>", lambda _e: self._refresh_saves_tree())
        add_tooltip(cb_cat, "Filter by save category (Manual, Mission Backup, Autosave, Pre-Swap Backup, Imported).")

        self._tag_filter_var = tk.StringVar(value="All")
        cb_tag = ttk.Combobox(
            flt, textvariable=self._tag_filter_var, values=["All"] + list(DEFAULT_TAG_COLORS.keys()), state="readonly", width=12
        )
        cb_tag.pack(side="left", padx=(0, 6))
        cb_tag.bind("<<ComboboxSelected>>", lambda _e: self._refresh_saves_tree())
        add_tooltip(cb_tag, "Filter by color-coded tag (Story, Free Roam, 100% Grind, Experimental, Heist Choice, Milestone).")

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
        cb_sort.pack(side="right")
        cb_sort.bind("<<ComboboxSelected>>", lambda _e: self._refresh_saves_tree())
        add_tooltip(cb_sort, "Choose how archived saves are ordered (Favorites stay pinned on top).")

        # Batch / Utility Toolbar
        bar = tk.Frame(page, bg=COLORS["bg"], pady=3)
        bar.pack(fill="x")

        b_cmp = ttk.Button(bar, text="⇄ Compare 2", command=self._compare_selected_saves)
        b_cmp.pack(side="left", padx=(0, 5))
        add_tooltip(b_cmp, "Compare any 2 saves side-by-side (Ctrl+Click two rows, or click directly to compare your two newest saves).")

        b_imp = ttk.Button(bar, text="⬆ Import .zip", command=self._import_zip_action)
        b_imp.pack(side="left", padx=(0, 5))
        add_tooltip(b_imp, "Import a previously exported GTA 6 Save Bundle (.zip) after verifying its SHA-256 checksums.")

        b_btag = ttk.Button(bar, text="🏷 Batch Tag", command=self._batch_tag_selected)
        b_btag.pack(side="left", padx=(0, 5))
        add_tooltip(b_btag, "Apply a tag to all currently selected saves at once (use Ctrl+Click or Shift+Click to multi-select).")

        b_bfav = ttk.Button(bar, text="★ Batch Fav", command=self._batch_fav_selected)
        b_bfav.pack(side="left", padx=(0, 5))
        add_tooltip(b_bfav, "Mark and lock all selected saves as protected Favorites.")

        b_bdel = ttk.Button(bar, text="🗑 Batch Delete", command=self._batch_delete_selected)
        b_bdel.pack(side="left", padx=(0, 5))
        add_tooltip(b_bdel, "Move all unlocked selected saves to the Restore Bin (protected Favorites/Locked saves are safely skipped).")

        self._saves_count_lbl = tk.Label(bar, text="0 saves", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["small"])
        self._saves_count_lbl.pack(side="right", padx=4)

        # Main Treeview
        tree_wrap = tk.Frame(page, bg=COLORS["surface"], highlightthickness=1, highlightbackground=COLORS["border"])
        tree_wrap.pack(fill="both", expand=True, pady=(4, 0))
        cols = ("slot", "prot", "name", "mission", "pct", "money", "saved", "sha", "tags")
        self._saves_tree = ttk.Treeview(tree_wrap, columns=cols, show="headings", selectmode="extended")
        for col_id, txt, width in (
            ("slot", "Slot", 54),
            ("prot", "★/🔒", 44),
            ("name", "Save Name", 160),
            ("mission", "Mission", 115),
            ("pct", "Comp %", 62),
            ("money", "Money", 78),
            ("saved", "Saved (UTC)", 125),
            ("sha", "SHA-256", 66),
            ("tags", "Tags", 96),
        ):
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
        self._saves_tree.bind("<Delete>", lambda _e: self._delete_selected())
        self._saves_tree.bind("<Button-3>", self._show_save_context_menu)

        # Right-click Power Context Menu
        self._ctx_menu = tk.Menu(self.root, tearoff=0, bg=COLORS["surface_alt"], fg=COLORS["text"], activebackground=COLORS["select_bg"])
        self._ctx_menu.add_command(label="▶  Load Into Game (Safe Atomic Swap)", command=self._load_selected)
        self._ctx_menu.add_separator()
        self._ctx_menu.add_command(label="★  Toggle Favorite / Protection", command=self._fav_selected)
        self._ctx_menu.add_command(label="✎  Edit Name, Notes & Tags", command=self._edit_selected)
        self._ctx_menu.add_command(label="⇄  Compare With Latest Save", command=self._compare_selected_saves)
        self._ctx_menu.add_separator()
        self._ctx_menu.add_command(label="✓  Verify SHA-256 Integrity", command=self._verify_selected)
        self._ctx_menu.add_command(label="⬇  Export Verified .zip Bundle", command=self._export_selected)
        self._ctx_menu.add_command(label="📂 Open Archive Folder", command=self._open_selected_folder)
        self._ctx_menu.add_separator()
        self._ctx_menu.add_command(label="🗑  Move to Restore Bin", command=self._delete_selected)

    # ------------------------------------------------------------------
    # Page 2: Story Timeline (V3 QoL!)
    # ------------------------------------------------------------------

    def _build_timeline_page(self, page: tk.Frame) -> None:
        build_page_header(
            page,
            "Story Progression Timeline",
            "Automatic mission milestones extracted from your archived saves, showing completion %, money, and playtime deltas across your playthrough. Click any milestone to inspect or load it.",
        )

        bar = tk.Frame(page, bg=COLORS["bg"], pady=4)
        bar.pack(fill="x")
        b_ref = ttk.Button(bar, text="↻ Refresh Timeline", command=self._refresh_timeline)
        b_ref.pack(side="left", padx=(0, 6))
        add_tooltip(b_ref, "Rebuild the chronological mission timeline from all verified archived saves.")

        b_cmp = ttk.Button(bar, text="⇄ Compare Selected Milestones", command=self._compare_timeline_selected)
        b_cmp.pack(side="left")
        add_tooltip(b_cmp, "Ctrl+Click any two milestones in the timeline to see an exact side-by-side diff.")

        wrap = tk.Frame(page, bg=COLORS["surface"], highlightthickness=1, highlightbackground=COLORS["border"])
        wrap.pack(fill="both", expand=True, pady=(4, 0))
        cols = ("slot", "mission", "pct", "pct_d", "money", "mon_d", "saved")
        self._timeline_tree = ttk.Treeview(wrap, columns=cols, show="headings", selectmode="extended")
        for col_id, txt, w in (
            ("slot", "Slot", 58),
            ("mission", "Mission / Milestone", 190),
            ("pct", "Comp %", 68),
            ("pct_d", "Δ Comp", 68),
            ("money", "Money", 88),
            ("mon_d", "Δ Money", 88),
            ("saved", "Saved (UTC)", 135),
        ):
            self._timeline_tree.heading(col_id, text=txt)
            self._timeline_tree.column(col_id, width=w, anchor="w")

        vsb = ttk.Scrollbar(wrap, orient="vertical", command=self._timeline_tree.yview)
        self._timeline_tree.configure(yscrollcommand=vsb.set)
        self._timeline_tree.pack(side="left", fill="both", expand=True)
        vsb.pack(side="right", fill="y")
        self._timeline_tree.bind("<<TreeviewSelect>>", lambda _e: self._on_tree_select(self._timeline_tree))

    # ------------------------------------------------------------------
    # Page 3: Silent Autosave (Clean 3-Card UX Layout)
    # ------------------------------------------------------------------

    def _build_autosave_page(self, page: tk.Frame) -> None:
        build_page_header(
            page,
            "100% Silent Background Autosave",
            "Runs completely in the background with ZERO pause menus and ZERO keyboard strokes. Works seamlessly while walking, driving, or in combat, storing rolling backups in a dedicated pool that never touches Manual or Favorite saves.",
        )

        # Card 1: Master Control & Live Status
        c1 = build_section_card(page, "1. Master Control & Live Countdown")
        top_row = tk.Frame(c1, bg=COLORS["surface"])
        top_row.pack(fill="x", pady=(6, 0))

        left = tk.Frame(top_row, bg=COLORS["surface"])
        left.pack(side="left", fill="y")
        self._as_state_lbl = tk.Label(left, text="Disabled", bg=COLORS["surface"], fg=COLORS["text_muted"], font=("Segoe UI Semibold", 15))
        self._as_state_lbl.pack(anchor="w")
        self._as_last_lbl = tk.Label(left, text="Last Autosave: Never", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"])
        self._as_last_lbl.pack(anchor="w", pady=(2, 0))
        self._as_msg_lbl = tk.Label(left, text="", bg=COLORS["surface"], fg=COLORS["text_dim"], font=FONTS["small"])
        self._as_msg_lbl.pack(anchor="w", pady=(2, 0))

        right = tk.Frame(top_row, bg=COLORS["surface"])
        right.pack(side="right")
        self._as_countdown_big = tk.Label(
            right, text="--:--", bg=COLORS["surface_alt"], fg=COLORS["cyan"], font=FONTS["countdown"], padx=20, pady=6
        )
        self._as_countdown_big.pack(side="left", padx=(0, 12))
        btn_stack = tk.Frame(right, bg=COLORS["surface"])
        btn_stack.pack(side="left")
        self._as_toggle_btn = ttk.Button(btn_stack, text="Enable Silent Autosave", style="Accent.TButton", command=self._toggle_autosave)
        self._as_toggle_btn.pack(fill="x", pady=(0, 6))
        add_tooltip(self._as_toggle_btn, "Turn the silent background timed autosaver On or Off (also toggleable anytime with F8 or in the F2 In-Game Menu).")

        b_now = ttk.Button(btn_stack, text="▶ Silent Save Now", style="Success.TButton", command=self._manual_trigger_autosave)
        b_now.pack(fill="x")
        add_tooltip(b_now, "Immediately run one silent background autosave cycle right now without interrupting GTA 6.")

        # Card 2: Schedule, Rotating Pool & Notifications
        c2 = build_section_card(
            page,
            "2. Timer Interval, Rotating Pool & Notifications",
            "Choose how often silent autosaves run and how many old unlocked autosaves to keep before rolling off automatically. Manual saves and ★ Favorites are never evicted.",
        )

        prow = tk.Frame(c2, bg=COLORS["surface"])
        prow.pack(fill="x", pady=(0, 10))
        for mins in AUTOSAVE_PRESET_MINUTES:
            b = ttk.Button(prow, text=f"{mins} min", width=8, command=lambda m=mins: self._set_autosave_interval(m))
            b.pack(side="left", padx=(0, 6))
            add_tooltip(b, f"Set silent autosave interval to every {mins} minutes.")

        tk.Label(prow, text="Custom (min):", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left", padx=(14, 4))
        self._custom_min_var = tk.StringVar(value=str(self.autosave.interval_minutes))
        ent_c = ttk.Entry(prow, textvariable=self._custom_min_var, width=6)
        ent_c.pack(side="left", padx=(0, 4))
        add_tooltip(ent_c, "Enter any whole number of minutes between 1 and 240.")
        ttk.Button(prow, text="Apply", command=self._apply_custom_interval).pack(side="left")

        pool_row = tk.Frame(c2, bg=COLORS["surface"])
        pool_row.pack(fill="x", pady=(0, 8))
        tk.Label(pool_row, text="Rotating Pool Limit:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["body_bold"]).pack(side="left")
        self._pool_cap_var = tk.IntVar(value=self.manager.config.autosave_pool_limit)
        sp = ttk.Spinbox(pool_row, from_=1, to=100, textvariable=self._pool_cap_var, width=6, command=self._apply_pool_cap)
        sp.pack(side="left", padx=(8, 6))
        add_tooltip(sp, "Maximum number of unlocked rotating autosaves to keep (default 15). Oldest unlocked autosaves roll off automatically.")
        ttk.Button(pool_row, text="Set Cap", command=self._apply_pool_cap).pack(side="left", padx=(0, 14))
        self._pool_usage_lbl = tk.Label(pool_row, text="0 / 15 rotating slots", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"])
        self._pool_usage_lbl.pack(side="left")

        notif_row = tk.Frame(c2, bg=COLORS["surface"])
        notif_row.pack(fill="x", pady=(0, 6))
        self._notif_var = tk.BooleanVar(value=self.manager.config.autosave_notifications)
        cb_n = ttk.Checkbutton(notif_row, text="Subtle Toast Notification", variable=self._notif_var, command=self._save_notif_prefs)
        cb_n.pack(side="left", padx=(0, 14))
        add_tooltip(cb_n, "Show a brief non-focus-stealing toast popup in the bottom-right corner when a silent autosave completes.")

        self._sound_var = tk.BooleanVar(value=self.manager.config.autosave_sound)
        cb_s = ttk.Checkbutton(notif_row, text="Soft Audio Cue", variable=self._sound_var, command=self._save_notif_prefs)
        cb_s.pack(side="left", padx=(0, 14))
        add_tooltip(cb_s, "Play a soft chime when an autosave completes or warns.")

        self._warn_enabled_var = tk.BooleanVar(value=self.autosave.warning_enabled)
        cb_w = ttk.Checkbutton(notif_row, text="Optional Countdown HUD Notice", variable=self._warn_enabled_var, command=self._apply_warning_options)
        cb_w.pack(side="left", padx=(0, 6))
        add_tooltip(cb_w, "Optional non-focus-stealing HUD banner a few seconds before saving (purely informational — no need to stop moving or fighting).")

        self._warn_sec_var = tk.IntVar(value=self.autosave.warning_seconds)
        ttk.Spinbox(notif_row, from_=1, to=10, textvariable=self._warn_sec_var, width=4, command=self._apply_warning_options).pack(side="left", padx=(0, 6))
        ttk.Button(notif_row, text="Preview HUD", command=self._preview_warning_banner).pack(side="right")

        # Card 3: Active Silent Engine & Activity Log
        c3 = build_section_card(
            page,
            "3. Active Silent Engine & VISE Integration",
            "When VISE (vise-luau.asi) is installed in VODKA, every timer tick invokes GTA 6's native MISC::_REQUEST_AUTO_SAVE directly on the game thread. Without VISE, the Silent Background Archiver captures rolling snapshots on disk with zero game interruption.",
        )
        b_row = tk.Frame(c3, bg=COLORS["surface"])
        b_row.pack(fill="x", pady=(0, 4))
        self._backend_lbl = tk.Label(b_row, text="", bg=COLORS["surface"], fg=COLORS["green"], font=FONTS["body_bold"], anchor="w")
        self._backend_lbl.pack(side="left", fill="x", expand=True)
        b_vise = ttk.Button(b_row, text="Get VISE (Native Engine Save)", command=lambda: webbrowser.open(VISE_RELEASES_URL))
        b_vise.pack(side="right")
        add_tooltip(b_vise, "Opens the official letilav0/VISE releases page on GitHub. Installing VISE enables direct in-engine MISC::_REQUEST_AUTO_SAVE calls.")

        self._hook_diag_lbl = tk.Label(
            c3, text="", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"], anchor="w", wraplength=920, justify="left"
        )
        self._hook_diag_lbl.pack(fill="x", pady=(0, 8))

        self._as_log_text = tk.Text(
            c3, height=7, bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["mono"], relief="flat", state="disabled"
        )
        self._as_log_text.pack(fill="both", expand=True)

    # ------------------------------------------------------------------
    # Page 4: Library Health & Maintenance Suite (V3 QoL!)
    # ------------------------------------------------------------------

    def _build_health_page(self, page: tk.Frame) -> None:
        build_page_header(
            page,
            "Library Health, Integrity & Backups",
            "Audit SHA-256 checksums across every slot, safely reclaim disk space from identical duplicates, re-decode older saves with the V3 ASAV/JSAV parser, or export your entire save library into one disaster-recovery .zip.",
        )

        # 4 KPI Cards
        kpi_row = tk.Frame(page, bg=COLORS["bg"])
        kpi_row.pack(fill="x", pady=(0, 12))
        for col in range(4):
            kpi_row.columnconfigure(col, weight=1, uniform="hkpi")

        t1, self._hkpi_total = build_kpi_tile(kpi_row, "Archived Slots", "0", accent=COLORS["cyan"], tooltip="Total active archived saves across all categories.")
        t1.grid(row=0, column=0, sticky="nsew", padx=(0, 8))

        t2, self._hkpi_favs = build_kpi_tile(kpi_row, "Protected Saves", "0", accent=COLORS["gold"], tooltip="Favorites & Locked saves protected from overwrite or deletion.")
        t2.grid(row=0, column=1, sticky="nsew", padx=(0, 8))

        t3, self._hkpi_disk = build_kpi_tile(kpi_row, "Archive Footprint", "0 MB", accent=COLORS["green"], tooltip="Total disk space used by active archives, Restore Bin, and SQLite database.")
        t3.grid(row=0, column=2, sticky="nsew", padx=(0, 8))

        t4, self._hkpi_sha = build_kpi_tile(kpi_row, "SHA-256 Health", "Verified", accent=COLORS["green"], tooltip="Checksum verification status across your active save library.")
        t4.grid(row=0, column=3, sticky="nsew")

        # Integrity & Recovery Actions
        c1 = build_section_card(
            page,
            "Integrity Verification & Metadata",
            "Verify every archived file byte-for-byte against its stored SHA-256 digest, compare live saves against your latest archive, or refresh decoded gameplay stats (Money, Playtime, Vehicles) on older archives.",
        )
        r1 = tk.Frame(c1, bg=COLORS["surface"])
        r1.pack(fill="x")
        b_va = ttk.Button(r1, text="✓ Verify All SHA-256", style="Success.TButton", command=self._verify_all_action)
        b_va.pack(side="left", padx=(0, 8))
        add_tooltip(b_va, "Recomputes SHA-256 hashes for every file in every active archive slot to guarantee zero corruption.")

        b_rec = ttk.Button(r1, text="🛡 Session Recovery Check", command=self._manual_session_recovery)
        b_rec.pack(side="left", padx=(0, 8))
        add_tooltip(b_rec, "Compares live GTA 6 saves on disk against your latest verified archive to detect corruption or unarchived progress.")

        b_rep = ttk.Button(r1, text="↻ Refresh Decoded Stats", command=self._refresh_parsed_meta_action)
        b_rep.pack(side="left")
        add_tooltip(b_rep, "Re-runs the V3 read-only ASAV/JSAV decoder on all archives so Money, Playtime, Location, and Vehicles are up to date.")

        # Storage Cleanup & Full Backup Actions
        c2 = build_section_card(
            page,
            "Storage Cleanup & Disaster Recovery",
            "Reclaim space safely (duplicates move to the Restore Bin first; Favorites and Locked saves are never touched) or create a single portable .zip backup of your entire archive library.",
        )
        self._disk_lbl = tk.Label(c2, text="Calculating disk usage...", bg=COLORS["surface"], fg=COLORS["text"], font=FONTS["small"], anchor="w")
        self._disk_lbl.pack(fill="x", pady=(0, 8))

        r2 = tk.Frame(c2, bg=COLORS["surface"])
        r2.pack(fill="x")
        b_ded = ttk.Button(r2, text="🧹 Deduplicate Identical Saves", command=self._deduplicate_action)
        b_ded.pack(side="left", padx=(0, 8))
        add_tooltip(b_ded, "Finds older unlocked archives with identical SHA-256 hashes and safely moves duplicates to the Restore Bin.")

        b_pr = ttk.Button(r2, text="Prune Unlocked Autosaves (Keep 3)", command=self._prune_autosaves)
        b_pr.pack(side="left", padx=(0, 8))
        add_tooltip(b_pr, "Keeps your 3 newest unlocked rotating autosaves and removes older unlocked ones (Manual & Favorites are untouched).")

        b_full = ttk.Button(r2, text="⬇ Export Full Library Backup (.zip)", style="Accent.TButton", command=self._export_full_library_action)
        b_full.pack(side="right")
        add_tooltip(b_full, "Exports every active archived save and complete sidecar metadata into a single portable .zip file.")

        # Health Output Box
        c3 = build_section_card(page, "Last Audit Report")
        self._health_report_lbl = tk.Label(
            c3,
            text="Click 'Verify All SHA-256' or 'Session Recovery Check' above to run a full health diagnostic.",
            bg=COLORS["surface_alt"],
            fg=COLORS["text_muted"],
            font=FONTS["small"],
            anchor="nw",
            justify="left",
            padx=12,
            pady=10,
            wraplength=900,
        )
        self._health_report_lbl.pack(fill="both", expand=True, pady=(6, 0))

    # ------------------------------------------------------------------
    # Page 5: Restore Bin
    # ------------------------------------------------------------------

    def _build_bin_page(self, page: tk.Frame) -> None:
        build_page_header(
            page,
            "Restore Bin (Soft-Delete Safety Net)",
            f"Deleted saves are kept here for {self.manager.config.restore_bin_max_days} days (or the last {self.manager.config.restore_bin_max_items} deleted saves) before permanent removal. Click any item to inspect or restore it.",
        )

        bar = tk.Frame(page, bg=COLORS["bg"], pady=4)
        bar.pack(fill="x")
        b_res = ttk.Button(bar, text="↩ Restore Selected", style="Success.TButton", command=self._restore_selected_bin)
        b_res.pack(side="left", padx=(0, 6))
        add_tooltip(b_res, "Move the selected save back to your active Save Library and re-verify its SHA-256 checksum.")

        b_del = ttk.Button(bar, text="Delete Permanently", command=self._perm_delete_selected_bin)
        b_del.pack(side="left", padx=(0, 6))
        add_tooltip(b_del, "Permanently erase the selected archived files from disk (cannot be undone).")

        b_emp = ttk.Button(bar, text="Empty Restore Bin", style="Danger.TButton", command=self._empty_restore_bin)
        b_emp.pack(side="right")
        add_tooltip(b_emp, "Permanently erase all saves currently in the Restore Bin to reclaim disk space immediately.")

        wrap = tk.Frame(page, bg=COLORS["surface"], highlightthickness=1, highlightbackground=COLORS["border"])
        wrap.pack(fill="both", expand=True, pady=(4, 0))
        cols = ("slot", "name", "category", "deleted_at", "saved", "size")
        self._bin_tree = ttk.Treeview(wrap, columns=cols, show="headings", selectmode="browse")
        for col_id, txt, width in (
            ("slot", "Slot", 58),
            ("name", "Save Name", 185),
            ("category", "Category", 125),
            ("deleted_at", "Deleted (UTC)", 135),
            ("saved", "Saved (UTC)", 135),
            ("size", "Size", 75),
        ):
            self._bin_tree.heading(col_id, text=txt)
            self._bin_tree.column(col_id, width=width, anchor="w")

        vsb = ttk.Scrollbar(wrap, orient="vertical", command=self._bin_tree.yview)
        self._bin_tree.configure(yscrollcommand=vsb.set)
        self._bin_tree.pack(side="left", fill="both", expand=True)
        vsb.pack(side="right", fill="y")
        self._bin_tree.bind("<<TreeviewSelect>>", lambda _e: self._on_tree_select(self._bin_tree))

    # ------------------------------------------------------------------
    # Page 6: Settings
    # ------------------------------------------------------------------

    def _build_settings_page(self, page: tk.Frame) -> None:
        build_page_header(
            page,
            "Settings & VODKA Integration",
            "Manage your GTA 6 save directory, open key folders in File Explorer, install the VODKA Mods section plugin, and customize your In-Game Menu hotkey.",
        )

        # 1. Save Path & Explorer
        c1 = build_section_card(
            page,
            "1. GTA 6 Save Source & File Explorer",
            "Auto-detected from VODKA's launcher-config.json. Use '+' to add another VODKA/LARP profile or custom backup directory.",
        )
        prow = tk.Frame(c1, bg=COLORS["surface"])
        prow.pack(fill="x", pady=(0, 8))
        all_paths = list(dict.fromkeys(
            ([self.manager.config.active_save_root] if self.manager.config.active_save_root else [])
            + self.env.detected_paths
            + self.manager.config.custom_save_paths
        ))
        self._save_path_var = tk.StringVar(value=self.manager.config.active_save_root)
        self._save_path_combo = ttk.Combobox(prow, textvariable=self._save_path_var, values=all_paths)
        self._save_path_combo.pack(side="left", fill="x", expand=True, padx=(0, 6))
        self._save_path_combo.bind("<<ComboboxSelected>>", lambda _e: self._apply_save_path())

        b_add = ttk.Button(prow, text="+", width=3, command=self._browse_add_save_path)
        b_add.pack(side="left", padx=(0, 6))
        add_tooltip(b_add, "Browse for a custom VODKA or LARP GTA 6 save directory.")
        ttk.Button(prow, text="Apply Path", command=self._apply_save_path).pack(side="left")

        erow = tk.Frame(c1, bg=COLORS["surface"])
        erow.pack(fill="x")
        b_es = ttk.Button(erow, text="📂 Open Save Directory", style="Accent.TButton", command=self._open_save_dir)
        b_es.pack(side="left", padx=(0, 8))
        add_tooltip(b_es, "Open your live GTA 6 save folder in Windows File Explorer.")
        b_ea = ttk.Button(erow, text="📂 Open Archive Directory", command=self._open_archive_dir)
        b_ea.pack(side="left", padx=(0, 8))
        add_tooltip(b_ea, "Open the standalone Save Manager archives folder in Windows File Explorer.")
        b_em = ttk.Button(erow, text="📂 Open VODKA Mods Folder", command=self._open_vodka_mods_dir)
        b_em.pack(side="left", padx=(0, 8))
        add_tooltip(b_em, "Open VODKA's official mods/ subfolder where GTA6SaveManager.asi lives.")
        b_json = ttk.Button(erow, text="Export Sidecar JSON", command=self._export_sidecar_json)
        b_json.pack(side="right")
        add_tooltip(b_json, "Export all save names, notes, tags, and checksums to a human-readable JSON file.")

        # 2. VODKA Mods Plugin
        c2 = build_section_card(
            page,
            "2. VODKA v0.8.1 Mods Section & VISE Silent Script",
            "Installs GTA6SaveManager.asi strictly inside VODKA's official mods/ subfolder (never the launcher root) and deploys the VISE Luau silent autosave script into VODKA's scripts/ folder.",
        )
        self._settings_mod_lbl = tk.Label(
            c2, text=get_mod_status(self.base_dir)[1], bg=COLORS["surface"], fg=COLORS["green"], font=FONTS["small"], anchor="w", wraplength=900, justify="left"
        )
        self._settings_mod_lbl.pack(fill="x", pady=(0, 8))
        mrow = tk.Frame(c2, bg=COLORS["surface"])
        mrow.pack(fill="x")
        b_inst = ttk.Button(mrow, text="Install / Repair VODKA Mod + VISE Script", style="Success.TButton", command=self._install_vodka_mod_action)
        b_inst.pack(side="left", padx=(0, 10))
        add_tooltip(b_inst, "Rebuilds GTA6SaveManager.asi for your current install path and copies it to VODKA/mods/ plus deploys the VISE silent autosave Luau script.")
        tk.Label(mrow, text="vodka.exe:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left", padx=(6, 4))
        self._vodka_exe_var = tk.StringVar(value=self.manager.config.vodka_exe_path or self.env.vodka_exe)
        ttk.Entry(mrow, textvariable=self._vodka_exe_var).pack(side="left", fill="x", expand=True, padx=(0, 6))
        ttk.Button(mrow, text="Re-Verify", command=self._reverify_hook).pack(side="left")

        # 3. Watcher, Auto-Tagging & In-Game Menu
        c3 = build_section_card(
            page,
            "3. Real-Time Watcher, Smart Tagging & In-Game Menu",
            "Customize automatic archiving, automatic Milestone tagging on new missions, and the hotkey used to open the In-Game Menu.",
        )
        r_opt1 = tk.Frame(c3, bg=COLORS["surface"])
        r_opt1.pack(fill="x", pady=(0, 6))
        self._watcher_var = tk.BooleanVar(value=self.manager.config.watcher_enabled)
        cb_w = ttk.Checkbutton(
            r_opt1, text="Real-time Save Watcher (auto-archive new GTA 6 saves with SHA-256 verification)", variable=self._watcher_var, command=self._toggle_watcher
        )
        cb_w.pack(side="left", padx=(0, 16))
        add_tooltip(cb_w, "Watches your live save directory in the background and archives every new checkpoint/manual save as soon as GTA 6 finishes writing it.")

        self._autotag_var = tk.BooleanVar(value=self.manager.config.auto_tag_milestones)
        cb_m = ttk.Checkbutton(
            r_opt1, text="Auto-Tag New Missions as 'Milestone'", variable=self._autotag_var, command=self._toggle_autotag
        )
        cb_m.pack(side="left")
        add_tooltip(cb_m, "Automatically adds the gold 'Milestone' tag the first time a new story mission is archived.")

        r_opt2 = tk.Frame(c3, bg=COLORS["surface"])
        r_opt2.pack(fill="x")
        tk.Label(r_opt2, text="In-Game Menu Hotkey:", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(side="left")
        self._hotkey_var = tk.StringVar(value=self.manager.config.overlay_hotkey)
        cb_hk = ttk.Combobox(r_opt2, textvariable=self._hotkey_var, values=["F2", "F3", "F4", "F6", "F7", "F12", "INSERT"], state="readonly", width=10)
        cb_hk.pack(side="left", padx=(6, 16))
        cb_hk.bind("<<ComboboxSelected>>", lambda _e: self._apply_overlay_settings())
        add_tooltip(cb_hk, "Global key to show/hide the translucent In-Game Save Manager Menu (avoids VODKA's F9/F10/F11).")

        self._pad_var = tk.BooleanVar(value=self.manager.config.overlay_controller_combo)
        cb_pad = ttk.Checkbutton(r_opt2, text="Xbox Controller Combo (LB + D-Pad Down)", variable=self._pad_var, command=self._apply_overlay_settings)
        cb_pad.pack(side="left")
        add_tooltip(cb_pad, "Press Left Bumper + D-Pad Down together on an XInput controller to toggle the In-Game Menu.")

        if self.in_game_only:
            ttk.Button(r_opt2, text="Quit Save Manager Completely", style="Danger.TButton", command=self.shutdown).pack(side="right")

    # ------------------------------------------------------------------
    # Page 7: About & Quick-Start Help
    # ------------------------------------------------------------------

    def _build_about_page(self, page: tk.Frame) -> None:
        build_page_header(
            page,
            "About & Quick-Start Guide",
            "Version information, keyboard & controller shortcuts, safety guarantees, and full release history.",
        )

        # Brand Hero Card
        c1 = build_section_card(page, "Application Info")
        hdr = tk.Frame(c1, bg=COLORS["surface"])
        hdr.pack(fill="x", pady=(6, 4))
        if self._about_icon_ref is not None:
            tk.Label(hdr, image=self._about_icon_ref, bg=COLORS["surface"]).pack(side="left", padx=(0, 18))
        meta = tk.Frame(hdr, bg=COLORS["surface"])
        meta.pack(side="left", fill="x", expand=True)
        tk.Label(meta, text=APP_NAME, bg=COLORS["surface"], fg=COLORS["text"], font=("Segoe UI Semibold", 17)).pack(anchor="w")
        tk.Label(
            meta,
            text=f"Version v{__version__}   •   Build {BUILD_DATE}   •   Target: {TARGET_RUNTIME}",
            bg=COLORS["surface"],
            fg=COLORS["cyan"],
            font=FONTS["h2"],
        ).pack(anchor="w", pady=(3, 3))
        tk.Label(meta, text=f"Install Path: {self.base_dir}", bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(anchor="w")
        link = tk.Label(meta, text=f"GitHub: {REPO_URL}", bg=COLORS["surface"], fg=COLORS["accent"], font=FONTS["body_bold"], cursor="hand2")
        link.pack(anchor="w", pady=(4, 0))
        link.bind("<Button-1>", lambda _e: webbrowser.open(REPO_URL))
        add_tooltip(link, "Open the official GitHub repository in your browser.")

        # Quick-Start Cheat Sheet
        c2 = build_section_card(page, "Shortcuts & Safety Guarantees")
        tips_txt = (
            "• F2  or  LB + D-Pad Down  —  Toggle full In-Game Save Manager Menu\n"
            "• F8  —  Toggle 100% Silent Background Autosave On / Off\n"
            "• Ctrl+S / Ctrl+R / Ctrl+F  —  Snapshot Now / Sync Live Saves / Focus Search\n"
            "• Right-Click any save  —  Instant Load, Favorite, Notes/Tags, Compare, Verify, Export, or Open Folder\n"
            "• Safety Guarantee  —  Raw binary save files are NEVER mutated; every Load backs up your active save first with one-click Undo."
        )
        tk.Label(
            c2, text=tips_txt, bg=COLORS["surface_alt"], fg=COLORS["text"], font=FONTS["small"], anchor="w", justify="left", padx=12, pady=8
        ).pack(fill="x", pady=(6, 0))

        # Release History
        c3 = build_section_card(page, "Release History")
        hist = tk.Frame(c3, bg=COLORS["surface_alt"], padx=14, pady=8)
        hist.pack(fill="both", expand=True, pady=(6, 0))
        for ver, dt, bullets in CHANGELOG:
            tk.Label(hist, text=f"{ver}  ({dt})", bg=COLORS["surface_alt"], fg=COLORS["gold"], font=FONTS["body_bold"], anchor="w").pack(fill="x", pady=(4, 2))
            for b in bullets:
                tk.Label(
                    hist, text=f"  • {b}", bg=COLORS["surface_alt"], fg=COLORS["text"], font=FONTS["small"], anchor="w", wraplength=880, justify="left"
                ).pack(fill="x", pady=1)

    # ------------------------------------------------------------------
    # Refresh & Live Clocks
    # ------------------------------------------------------------------

    def _start_ui_clock(self) -> None:
        if self._closed:
            return
        self._refresh_autosave_panel()
        self._refresh_sidebar_game_status()
        self.root.after(1000, self._start_ui_clock)

    def _schedule_autosave_ui_refresh(self) -> None:
        if not self._closed:
            self.root.after(0, self._refresh_autosave_panel)

    def _refresh_sidebar_game_status(self) -> None:
        if self._closed:
            return
        proc = find_game_process()
        if proc:
            self._game_state_lbl.configure(text=f"● GTA 6 ({proc[1]}): Running", fg=COLORS["green"])
        else:
            self._game_state_lbl.configure(text="○ GTA 6 (VODKA): Standby", fg=COLORS["text_muted"])

        undo_rec = self.manager.get_last_undo_record()
        if undo_rec:
            self._btn_undo.configure(state="normal")
            self._undo_tip.set_text(
                f"Restore automatic Pre-Swap Backup {undo_rec.slot_label} ({undo_rec.original_slot_id}, saved {undo_rec.save_timestamp})."
            )
        else:
            self._btn_undo.configure(state="disabled")
            self._undo_tip.set_text("Becomes enabled automatically after you load an archived save so you can roll back in one click.")

    def _refresh_autosave_panel(self) -> None:
        if self._closed:
            return
        en = self.autosave.enabled
        cd = self.autosave.formatted_countdown()
        st = self.autosave.state

        if en:
            self._side_autosave_btn.configure(text="⏱ Autosave: ON", style="Success.TButton")
            self._side_cd_lbl.configure(text=f"Next silent save: {cd}", fg=COLORS["green"])
            self._as_toggle_btn.configure(text="Disable Silent Autosave", style="Danger.TButton")
        else:
            self._side_autosave_btn.configure(text="⏱ Autosave: OFF", style="TButton")
            self._side_cd_lbl.configure(text="Next silent save: --:--", fg=COLORS["text_dim"])
            self._as_toggle_btn.configure(text="Enable Silent Autosave", style="Accent.TButton")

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
        self._pool_usage_lbl.configure(text=f"{evictable_count} / {self.manager.config.autosave_pool_limit} unlocked rotating slots used")

        vise_avail, vise_reason = self.vise_trigger.is_available()
        self._backend_lbl.configure(
            text=f"Active Backend: {self.autosave.active_backend_name}",
            fg=COLORS["cyan"] if vise_avail else COLORS["green"],
        )
        self._hook_diag_lbl.configure(
            text=vise_reason + "  •  Never pauses GTA 6, never sends keyboard strokes, and works while moving or in combat."
        )

    def refresh_all_views(self) -> None:
        if self._closed:
            return
        self._refresh_live_slots_banner()
        self._refresh_saves_tree()
        self._refresh_restore_bin_tree()
        self._refresh_health_page()
        if self._active_page == "timeline":
            self._refresh_timeline()
        self._refresh_sidebar_game_status()
        if self.overlay.is_visible:
            self.overlay.refresh()

    def _refresh_live_slots_banner(self) -> None:
        try:
            slots = self.manager.inspect_live_slots()
            if not slots:
                self._live_slots_lbl.configure(text="No live GTA 6 saves detected in active save folder.", fg=COLORS["text_dim"])
                return
            parts = []
            for s in slots:
                pct = f"{s['completion_pct']:.2f}%" if s["completion_pct"] is not None else ""
                mon = f"${s['money']:,}" if s["money"] is not None else ""
                badge = "✓ Archived" if s["is_archived"] else "● Unarchived"
                ver = f"/{s['version']}" if s["version"] else ""
                info_bits = " • ".join(x for x in (s["mission"], pct, mon, badge) if x)
                parts.append(f"[{s['slot_id']}{ver}] {info_bits}")
            self._live_slots_lbl.configure(text="    |    ".join(parts), fg=COLORS["text"])
        except Exception:
            pass

    def _refresh_saves_tree(self) -> None:
        sort_key = self._sort_map.get(self._sort_var.get(), "newest")
        records = self.manager.db.list_saves(
            category=self._cat_filter_var.get(),
            favorites_only=self._fav_only_filter,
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
                    rec.mission_name or "—",
                    pct,
                    money,
                    rec.save_timestamp.replace("T", " ").replace("Z", ""),
                    rec.checksum_status,
                    ", ".join(rec.tags),
                ),
                tags=tuple(row_tags),
            )
        self._saves_count_lbl.configure(text=f"{len(records)} save(s)")
        for sid in sel:
            if self._saves_tree.exists(sid):
                self._saves_tree.selection_add(sid)

    def _refresh_timeline(self) -> None:
        self._timeline_tree.delete(*self._timeline_tree.get_children())
        items = self.manager.get_story_timeline()
        for it in items:
            rec: SaveRecord = it["record"]
            pct = f"{rec.completion_pct:.2f}%" if rec.completion_pct is not None else "—"
            pd = f"{it['completion_delta']:+.2f}%" if it["completion_delta"] is not None else "Start"
            mon = f"${rec.money:,}" if rec.money is not None else "—"
            md = (
                f"{'+' if it['money_delta'] >= 0 else '-'}${abs(it['money_delta']):,}"
                if it["money_delta"] is not None
                else "—"
            )
            self._timeline_tree.insert(
                "",
                "end",
                iid=rec.id,
                values=(
                    rec.slot_label,
                    ("★ " if rec.is_favorite else "") + it["mission"],
                    pct,
                    pd,
                    mon,
                    md,
                    rec.save_timestamp.replace("T", " ").replace("Z", ""),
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

    def _refresh_health_page(self) -> None:
        all_recs = self.manager.db.list_saves(include_deleted=False)
        prot = sum(1 for r in all_recs if r.is_protected)
        bad = sum(1 for r in all_recs if r.checksum_status != "Verified")
        u = self.manager.get_disk_usage()

        self._hkpi_total.configure(text=f"{len(all_recs)} slots")
        self._hkpi_favs.configure(text=f"{prot} protected")
        self._hkpi_disk.configure(text=_fmt_mb(u["total_bytes"]))
        if bad == 0:
            self._hkpi_sha.configure(text=f"All {len(all_recs)} Verified", fg=COLORS["green"])
        else:
            self._hkpi_sha.configure(text=f"{bad} Issue(s)!", fg=COLORS["red"])

        self._disk_lbl.configure(
            text=(
                f"Active Archives: {_fmt_mb(u['active_slots_bytes'])}   |   "
                f"Restore Bin: {_fmt_mb(u['restore_bin_bytes'])}   |   "
                f"Sidecar DB: {_fmt_mb(u['database_bytes'])}   |   "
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
        if (rec.money is None and info.money is not None) or (rec.playtime_seconds is None and info.playtime_seconds is not None):
            rec.money = info.money
            rec.playtime_seconds = info.playtime_seconds
            rec.in_game_location = info.in_game_location or rec.in_game_location
            self.manager.db.update(rec)
        self.info_panel.show_record(rec, info, str(arch_path))

    # ------------------------------------------------------------------
    # Context Menu & Batch Actions
    # ------------------------------------------------------------------

    def _show_save_context_menu(self, event: tk.Event) -> None:
        row_id = self._saves_tree.identify_row(event.y)
        if row_id:
            if row_id not in self._saves_tree.selection():
                self._saves_tree.selection_set(row_id)
            try:
                self._ctx_menu.tk_popup(event.x_root, event.y_root)
            finally:
                self._ctx_menu.grab_release()

    def _toggle_fav_filter_pill(self) -> None:
        self._fav_only_filter = not self._fav_only_filter
        self._fav_pill_btn.configure(
            text="★ Favorites Only: ON" if self._fav_only_filter else "☆ Favorites Only",
            style="Accent.TButton" if self._fav_only_filter else "TButton",
        )
        self._refresh_saves_tree()

    def _batch_tag_selected(self) -> None:
        sel = list(self._saves_tree.selection())
        if not sel:
            messagebox.showinfo("Batch Tag", "Select one or more saves first (Ctrl+Click to multi-select).", parent=self.root)
            return
        tag = simpledialog.askstring(
            "Batch Add Tag",
            f"Enter tag name to apply to {len(sel)} selected save(s)\n(e.g. Story, Free Roam, 100% Grind, Experimental, Heist Choice):",
            parent=self.root,
        )
        if not tag or not tag.strip():
            return
        n = self.manager.batch_add_tag(sel, tag.strip())
        self.refresh_all_views()
        self.toasts.show("Batch Tag Complete", f"Applied tag '{tag.strip()}' to {n} save(s).", level="success")

    def _batch_fav_selected(self) -> None:
        sel = list(self._saves_tree.selection())
        if not sel:
            return
        n = self.manager.batch_set_favorite(sel, True)
        self.refresh_all_views()
        self.toasts.show("Batch Favorite", f"Favorited and lock-protected {n} save(s).", level="success")

    def _batch_delete_selected(self) -> None:
        sel = list(self._saves_tree.selection())
        if not sel:
            return
        if not messagebox.askyesno(
            "Batch Move to Restore Bin",
            f"Move {len(sel)} selected save(s) to the Restore Bin?\n\nLocked and ★ Favorite saves will be safely skipped.",
            parent=self.root,
        ):
            return
        deleted, skipped = self.manager.batch_soft_delete(sel)
        self.info_panel.clear()
        self.refresh_all_views()
        self.toasts.show(
            "Batch Delete Complete",
            f"Moved {deleted} save(s) to Restore Bin ({skipped} protected save(s) skipped).",
            level="info",
        )

    # ------------------------------------------------------------------
    # V3 Health, Undo & Maintenance Actions
    # ------------------------------------------------------------------

    def _undo_last_swap_action(self) -> None:
        rec = self.manager.get_last_undo_record()
        if rec is None:
            self.toasts.show("Undo Last Load", "No Pre-Swap Backup available yet.", level="info")
            return
        if not messagebox.askyesno(
            "Undo Last Load / Swap",
            f"Roll back GTA 6's live slot {rec.original_slot_id} to your Pre-Swap Backup {rec.slot_label} ({rec.save_timestamp})?",
            parent=self._dialog_parent(),
        ):
            return
        self.watcher.pause()
        try:
            restored, used = self.manager.undo_last_swap()
            self.refresh_all_views()
            msg = f"Rolled back to {used.slot_label} -> {restored.name}"
            self._set_status(msg)
            self.toasts.show("Undo Complete", msg, level="success")
        except Exception as exc:
            messagebox.showerror("Undo Failed", str(exc), parent=self._dialog_parent())
        finally:
            self.watcher.resume(resync=True)

    def _verify_all_action(self) -> None:
        verified, failures = self.manager.verify_all_archives()
        self.refresh_all_views()
        if not failures:
            msg = f"✓ Library Integrity Passed: All {verified} active archive(s) matched their SHA-256 digests."
            self._health_report_lbl.configure(text=msg, fg=COLORS["green"])
            self.toasts.show("All SHA-256 Verified", msg, level="success")
        else:
            lines = [f"⚠ {len(failures)} checksum issue(s) found ({verified} verified):"]
            for rec, reason in failures[:8]:
                lines.append(f"  • {rec.slot_label} ({rec.custom_name}): {reason}")
            self._health_report_lbl.configure(text="\n".join(lines), fg=COLORS["red"])
            self.toasts.show("Checksum Issues Found", f"{len(failures)} archive(s) failed verification.", level="error")

    def _deduplicate_action(self) -> None:
        moved, reclaimed = self.manager.deduplicate_unlocked_archives()
        self.refresh_all_views()
        msg = (
            f"Moved {moved} identical duplicate archive(s) to Restore Bin ({_fmt_mb(reclaimed)} reclaimable). Favorites & Locked saves were untouched."
            if moved
            else "No duplicate unlocked saves found — your library is already clean!"
        )
        self._health_report_lbl.configure(text=msg, fg=COLORS["cyan"])
        self.toasts.show("Deduplication Complete", msg, level="success" if moved else "info")

    def _refresh_parsed_meta_action(self) -> None:
        n = self.manager.refresh_all_parsed_metadata()
        self.refresh_all_views()
        msg = f"Re-parsed library with V3 ASAV/JSAV decoder — updated {n} archive(s) with Money, Playtime, Location & Vehicles."
        self._health_report_lbl.configure(text=msg, fg=COLORS["cyan"])
        self.toasts.show("Metadata Refreshed", msg, level="success")

    def _export_full_library_action(self) -> None:
        dest = filedialog.asksaveasfilename(
            parent=self.root,
            title="Export Full Save Library Backup (.zip)",
            defaultextension=".zip",
            initialfile=f"GTA6_Full_Save_Library_v{__version__}.zip",
            filetypes=[("ZIP Archive", "*.zip")],
        )
        if not dest:
            return
        try:
            out, count = self.manager.export_full_library_zip(Path(dest))
            msg = f"Exported complete backup of {count} archived save(s) to {out.name}."
            self._health_report_lbl.configure(text=msg, fg=COLORS["green"])
            self.toasts.show("Full Backup Complete", msg, level="success")
        except Exception as exc:
            messagebox.showerror("Full Backup Failed", str(exc), parent=self.root)

    # ------------------------------------------------------------------
    # Standard Actions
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
        self.autosave.refresh_backend()
        self._refresh_autosave_panel()
        self._set_status(msg)
        self.toasts.show("VODKA Mods Plugin", msg, level="success" if ok else "warn")

    def _preview_warning_banner(self) -> None:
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
            self._set_status(f"Session Recovery passed ({len(issues)} live slot(s) verified).")
            return
        dlg = SessionRecoveryDialog(self.root, actionable)
        self.root.wait_window(dlg)
        if dlg.archive_now:
            self._sync_live_saves_action()

    def _manual_session_recovery(self) -> None:
        issues = self.manager.run_session_recovery_check()
        actionable = [i for i in issues if i.status != "ok"]
        if not actionable:
            msg = f"✓ All {len(issues)} live GTA 6 slot(s) match their latest SHA-256 verified archive."
            self._health_report_lbl.configure(text=msg, fg=COLORS["green"])
            messagebox.showinfo("Session Recovery Check", msg, parent=self.root)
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
                notes="Captured via V3 In-Game Menu",
                category=SaveCategory.MANUAL.value,
            )
            self.refresh_all_views()
            self.toasts.show("Snapshot Verified", f"Saved {recs[0].slot_label}", level="success")
        except Exception as exc:
            self.toasts.show("Snapshot Failed", str(exc), level="error")

    def _dialog_parent(self) -> tk.Misc:
        if self.overlay.is_visible and self.overlay._win is not None and self.overlay._win.winfo_exists():
            return self.overlay._win
        return self.root

    def _first_selected_library_id(self) -> Optional[str]:
        sel = self._saves_tree.selection()
        return sel[0] if sel else None

    def _load_selected(self) -> None:
        sid = self._first_selected_library_id()
        if sid:
            self._load_save_by_id(sid)

    def _fav_selected(self) -> None:
        sid = self._first_selected_library_id()
        if sid:
            self._toggle_favorite_by_id(sid)

    def _edit_selected(self) -> None:
        sid = self._first_selected_library_id()
        if sid:
            self._edit_save_by_id(sid)

    def _verify_selected(self) -> None:
        sid = self._first_selected_library_id()
        if sid:
            self._verify_save_by_id(sid)

    def _export_selected(self) -> None:
        sid = self._first_selected_library_id()
        if sid:
            self._export_save_by_id(sid)

    def _open_selected_folder(self) -> None:
        sid = self._first_selected_library_id()
        if sid:
            rec = self.manager.db.get(sid)
            if rec:
                open_in_explorer(self.manager.get_archive_path(rec))

    def _delete_selected(self) -> None:
        sid = self._first_selected_library_id()
        if sid:
            self._delete_save_by_id(sid)

    def _load_save_by_id(self, save_id: str) -> None:
        rec = self.manager.db.get(save_id)
        if rec is None:
            return
        confirm = messagebox.askyesno(
            "Confirm Safe Atomic Load / Swap",
            f"Activate {rec.slot_label} ('{rec.custom_name}') into live slot {rec.original_slot_id}?\n\n"
            "Safety guarantees:\n"
            "• Your currently active live save is backed up with SHA-256 FIRST.\n"
            "• Files are staged, checksum-verified, and swapped atomically.\n"
            "• You can reverse this anytime with '↩ Undo Last Load'.",
            parent=self._dialog_parent(),
        )
        if not confirm:
            return
        self.watcher.pause()
        try:
            restored_path, pre_backup = self.manager.load_save_atomic(save_id, backup_live_first=True)
            self.refresh_all_views()
            extra = f" (Undo ready: {pre_backup.slot_label})" if pre_backup else ""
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

    def _compare_timeline_selected(self) -> None:
        self._compare_pair(list(self._timeline_tree.selection()))

    def _compare_selected_saves(self) -> None:
        self._compare_pair(list(self._saves_tree.selection()))

    def _compare_pair(self, sel: List[str]) -> None:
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

    # Restore Bin actions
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

    # Autosave actions
    def _toggle_autosave(self) -> None:
        new_state = self.autosave.toggle()
        self._refresh_autosave_panel()
        self.toasts.show(
            "Silent Autosave",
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

    # Settings actions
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
        self._path_status_lbl.configure(text=f"Live Saves: {p}")
        self.refresh_all_views()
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

    def _toggle_autotag(self) -> None:
        self.manager.config.auto_tag_milestones = bool(self._autotag_var.get())
        self.manager.save_config()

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
