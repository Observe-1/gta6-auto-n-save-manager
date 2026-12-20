"""Phase 4 Lightweight Translucent Borderless-Window In-Game Overlay (F2 / LB + D-Pad Down)."""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk
from typing import Callable, List, Optional

from autosave.engine import TimedAutosaveEngine
from core.manager import SaveManager
from core.models import SaveRecord
from parser.interface import ISaveParser, UNAVAILABLE_LABEL
from ui.theme import COLORS, FONTS

CARDS_PER_PAGE = 4


class InGameOverlay:
    """
    Lightweight translucent borderless overlay toggled by F2 or LB + D-Pad Down.
    Mirrors:
      - Paginated save cards
      - Favorites filter toggle
      - Compact Save Info view
      - Autosave On/Off switch + live countdown
      - Save & Archive Now (Snapshot) + Load Selected Save
    """

    def __init__(
        self,
        root: tk.Tk,
        manager: SaveManager,
        parser: ISaveParser,
        autosave: TimedAutosaveEngine,
        *,
        on_snapshot_now: Callable[[], None],
        on_load_save: Callable[[str], None],
        on_refresh_main: Callable[[], None],
    ):
        self._root = root
        self._manager = manager
        self._parser = parser
        self._autosave = autosave
        self._on_snapshot_now = on_snapshot_now
        self._on_load_save = on_load_save
        self._on_refresh_main = on_refresh_main

        self._win: Optional[tk.Toplevel] = None
        self._visible: bool = False
        self._favorites_only: bool = False
        self._page: int = 0
        self._selected_id: Optional[str] = None
        self._tick_after_id: Optional[str] = None

        self._records: List[SaveRecord] = []
        self._cards_container: Optional[tk.Frame] = None
        self._info_labels: dict[str, tk.Label] = {}
        self._page_lbl: Optional[tk.Label] = None
        self._fav_btn: Optional[ttk.Button] = None
        self._auto_btn: Optional[ttk.Button] = None
        self._auto_status_lbl: Optional[tk.Label] = None
        self._load_btn: Optional[ttk.Button] = None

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

    def _build_window(self) -> None:
        win = tk.Toplevel(self._root)
        win.overrideredirect(True)
        win.attributes("-topmost", True)
        alpha = max(0.55, min(1.0, float(self._manager.config.overlay_opacity or 0.90)))
        try:
            win.attributes("-alpha", alpha)
        except Exception:
            pass
        win.configure(bg=COLORS["accent"])
        win.bind("<Escape>", lambda _e: self.hide())

        outer = tk.Frame(win, bg=COLORS["bg"], padx=14, pady=12)
        outer.pack(fill="both", expand=True, padx=2, pady=2)

        # Header bar
        top = tk.Frame(outer, bg=COLORS["bg"])
        top.pack(fill="x", pady=(0, 10))
        tk.Label(
            top,
            text="GTA 6 SAVE MANAGER  •  IN-GAME OVERLAY",
            bg=COLORS["bg"],
            fg=COLORS["accent"],
            font=FONTS["h2"],
        ).pack(side="left")
        tk.Label(
            top,
            text="[F2 / LB+Down to Hide]",
            bg=COLORS["bg"],
            fg=COLORS["text_muted"],
            font=FONTS["small"],
        ).pack(side="left", padx=(10, 0))
        ttk.Button(top, text="✕", width=3, command=self.hide).pack(side="right")

        # Quick controls bar: Autosave switch + Snapshot Now + Favorites filter
        ctrl = tk.Frame(outer, bg=COLORS["surface_alt"], padx=10, pady=8)
        ctrl.pack(fill="x", pady=(0, 10))

        self._auto_btn = ttk.Button(ctrl, text="Autosave: OFF", command=self._toggle_autosave)
        self._auto_btn.pack(side="left", padx=(0, 8))

        self._auto_status_lbl = tk.Label(
            ctrl, text="Disabled", bg=COLORS["surface_alt"], fg=COLORS["text_muted"], font=FONTS["small"]
        )
        self._auto_status_lbl.pack(side="left", padx=(0, 14))

        ttk.Button(ctrl, text="⚡ Save & Archive Now", style="Accent.TButton", command=self._do_snapshot).pack(side="right")
        self._fav_btn = ttk.Button(ctrl, text="☆ Favorites Only: OFF", command=self._toggle_fav_filter)
        self._fav_btn.pack(side="right", padx=(0, 8))

        # Main split: left paginated save cards, right compact Save Info
        mid = tk.Frame(outer, bg=COLORS["bg"])
        mid.pack(fill="both", expand=True)

        left = tk.Frame(mid, bg=COLORS["bg"], width=410)
        left.pack(side="left", fill="both", expand=True, padx=(0, 10))

        self._cards_container = tk.Frame(left, bg=COLORS["bg"])
        self._cards_container.pack(fill="both", expand=True)

        pager = tk.Frame(left, bg=COLORS["bg"], pady=6)
        pager.pack(fill="x")
        ttk.Button(pager, text="◀ Prev", command=self._prev_page).pack(side="left")
        self._page_lbl = tk.Label(pager, text="Page 1 / 1", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["small"])
        self._page_lbl.pack(side="left", expand=True)
        ttk.Button(pager, text="Next ▶", command=self._next_page).pack(side="right")

        # Compact Save Info panel
        right = tk.Frame(mid, bg=COLORS["surface"], width=275, padx=12, pady=10)
        right.pack(side="right", fill="y")
        right.pack_propagate(False)

        tk.Label(right, text="COMPACT SAVE INFO", bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"]).pack(anchor="w", pady=(0, 6))

        for key, lbl in (
            ("name", "Save:"),
            ("slot", "Slot:"),
            ("mission", "Mission:"),
            ("completion", "Completion:"),
            ("timestamp", "Saved:"),
            ("checksum", "SHA-256:"),
            ("notes", "Notes:"),
        ):
            tk.Label(right, text=lbl, bg=COLORS["surface"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(anchor="w")
            v = tk.Label(
                right,
                text="—",
                bg=COLORS["surface"],
                fg=COLORS["text"],
                font=FONTS["body_bold"] if key == "name" else FONTS["small"],
                wraplength=245,
                justify="left",
                anchor="w",
            )
            v.pack(fill="x", pady=(0, 5))
            self._info_labels[key] = v

        self._load_btn = ttk.Button(
            right, text="Load Selected Save", style="Success.TButton", command=self._do_load
        )
        self._load_btn.pack(side="bottom", fill="x", pady=(8, 0))

        # Position overlay centered horizontally near top-center (safe for 21:9 & 16:9)
        w, h = 735, 455
        sw = win.winfo_screenwidth()
        sh = win.winfo_screenheight()
        x = (sw - w) // 2
        y = max(48, (sh - h) // 3)
        win.geometry(f"{w}x{h}+{x}+{y}")
        self._win = win

    def _schedule_tick(self) -> None:
        if not self._visible or self._win is None or not self._win.winfo_exists():
            return
        self._update_autosave_banner()
        self._tick_after_id = self._root.after(1000, self._schedule_tick)

    def _update_autosave_banner(self) -> None:
        if not self._auto_btn or not self._auto_status_lbl:
            return
        if self._autosave.enabled:
            self._auto_btn.configure(text="Autosave: ON", style="Success.TButton")
            self._auto_status_lbl.configure(
                text=f"{self._autosave.state.value}  •  Next: {self._autosave.formatted_countdown()}  ({self._autosave.active_backend_id})",
                fg=COLORS["green"],
            )
        else:
            self._auto_btn.configure(text="Autosave: OFF", style="TButton")
            self._auto_status_lbl.configure(text="Disabled", fg=COLORS["text_muted"])

    def _toggle_autosave(self) -> None:
        self._autosave.toggle()
        self._update_autosave_banner()
        self._on_refresh_main()

    def _toggle_fav_filter(self) -> None:
        self._favorites_only = not self._favorites_only
        self._page = 0
        if self._fav_btn:
            self._fav_btn.configure(
                text="★ Favorites Only: ON" if self._favorites_only else "☆ Favorites Only: OFF"
            )
        self.refresh()

    def _do_snapshot(self) -> None:
        self._on_snapshot_now()
        self.refresh()

    def _do_load(self) -> None:
        if self._selected_id:
            self._on_load_save(self._selected_id)
            self.refresh()

    def _prev_page(self) -> None:
        if self._page > 0:
            self._page -= 1
            self._render_cards()

    def _next_page(self) -> None:
        max_page = max(0, (len(self._records) - 1) // CARDS_PER_PAGE)
        if self._page < max_page:
            self._page += 1
            self._render_cards()

    def refresh(self) -> None:
        if self._win is None or not self._win.winfo_exists():
            return
        self._records = self._manager.db.list_saves(
            favorites_only=self._favorites_only, sort_by="newest", pin_favorites=True
        )
        max_page = max(0, (len(self._records) - 1) // CARDS_PER_PAGE)
        self._page = min(self._page, max_page)
        if self._records and not any(r.id == self._selected_id for r in self._records):
            self._selected_id = self._records[0].id
        elif not self._records:
            self._selected_id = None
        self._update_autosave_banner()
        self._render_cards()
        self._render_compact_info()

    def _select(self, save_id: str) -> None:
        self._selected_id = save_id
        self._render_cards()
        self._render_compact_info()

    def _render_cards(self) -> None:
        if self._cards_container is None:
            return
        for w in self._cards_container.winfo_children():
            w.destroy()

        total_pages = max(1, (len(self._records) + CARDS_PER_PAGE - 1) // CARDS_PER_PAGE)
        if self._page_lbl:
            self._page_lbl.configure(text=f"Page {self._page + 1} / {total_pages}  ({len(self._records)} saves)")

        start = self._page * CARDS_PER_PAGE
        page_items = self._records[start : start + CARDS_PER_PAGE]
        if not page_items:
            tk.Label(
                self._cards_container,
                text="No saves match this filter.",
                bg=COLORS["bg"],
                fg=COLORS["text_muted"],
                font=FONTS["body"],
                pady=30,
            ).pack(fill="both", expand=True)
            return

        for rec in page_items:
            selected = rec.id == self._selected_id
            bg = COLORS["select_bg"] if selected else COLORS["surface_alt"]
            border = COLORS["cyan"] if selected else COLORS["border"]
            card = tk.Frame(
                self._cards_container,
                bg=bg,
                padx=10,
                pady=7,
                highlightthickness=1,
                highlightbackground=border,
                cursor="hand2",
            )
            card.pack(fill="x", pady=4)

            star = "★ " if rec.is_favorite else ("🔒 " if rec.is_locked else "")
            line1 = f"{star}{rec.slot_label}  {rec.custom_name}"
            pct = f"{rec.completion_pct:.2f}%" if rec.completion_pct is not None else "—"
            line2 = f"{rec.category}  •  {rec.original_slot_id}  •  {pct}  •  {rec.save_timestamp}"

            l1 = tk.Label(card, text=line1, bg=bg, fg=COLORS["text"], font=FONTS["body_bold"], anchor="w")
            l1.pack(fill="x")
            l2 = tk.Label(card, text=line2, bg=bg, fg=COLORS["text_muted"], font=FONTS["small"], anchor="w")
            l2.pack(fill="x")

            for widget in (card, l1, l2):
                widget.bind("<Button-1>", lambda _e, sid=rec.id: self._select(sid))

    def _render_compact_info(self) -> None:
        rec = next((r for r in self._records if r.id == self._selected_id), None)
        if rec is None:
            for lbl in self._info_labels.values():
                lbl.configure(text="—")
            if self._load_btn:
                self._load_btn.configure(state="disabled")
            return

        arch_path = self._manager.get_archive_path(rec)
        info = self._parser.parse(arch_path, rec.source_type)
        self._info_labels["name"].configure(text=f"{rec.slot_label} {rec.custom_name}")
        self._info_labels["slot"].configure(text=f"{rec.original_slot_id} ({rec.category})")
        self._info_labels["mission"].configure(text=info.chapter_or_mission or rec.mission_name or UNAVAILABLE_LABEL)
        self._info_labels["completion"].configure(text=info.format_completion())
        self._info_labels["timestamp"].configure(text=rec.save_timestamp)
        self._info_labels["checksum"].configure(
            text=rec.checksum_status,
            fg=COLORS["green"] if rec.checksum_status == "Verified" else COLORS["red"],
        )
        self._info_labels["notes"].configure(text=rec.notes or "None")
        if self._load_btn:
            self._load_btn.configure(state="normal")
