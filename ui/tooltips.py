"""Reusable UX components: hover tooltips, section headers with supporting text, and KPI stat tiles."""
from __future__ import annotations

import tkinter as tk
from typing import Optional

from ui.theme import COLORS, FONTS, make_noactivate_hud


class HoverTooltip:
    """
    Smooth, non-focus-stealing dark-glass tooltip that auto-clamps inside screen bounds.
    Attach to any Tk/ttk widget via `add_tooltip(widget, "Helpful explanation...")`.
    """

    def __init__(self, widget: tk.Misc, text: str, *, delay_ms: int = 420, wrap_px: int = 300):
        self._widget = widget
        self._text = text
        self._delay_ms = delay_ms
        self._wrap_px = wrap_px
        self._after_id: Optional[str] = None
        self._tip_win: Optional[tk.Toplevel] = None

        widget.bind("<Enter>", self._on_enter, add="+")
        widget.bind("<Leave>", self._on_leave, add="+")
        widget.bind("<ButtonPress>", self._on_leave, add="+")
        widget.bind("<Destroy>", self._on_leave, add="+")

    def set_text(self, text: str) -> None:
        self._text = text

    def _on_enter(self, _event=None) -> None:
        self._cancel()
        if not self._text:
            return
        self._after_id = self._widget.after(self._delay_ms, self._show)

    def _on_leave(self, _event=None) -> None:
        self._cancel()
        self._hide()

    def _cancel(self) -> None:
        if self._after_id:
            try:
                self._widget.after_cancel(self._after_id)
            except Exception:
                pass
            self._after_id = None

    def _show(self) -> None:
        self._hide()
        try:
            if not self._widget.winfo_exists():
                return
            x = self._widget.winfo_pointerx() + 14
            y = self._widget.winfo_pointery() + 18
        except Exception:
            return

        win = tk.Toplevel(self._widget)
        win.overrideredirect(True)
        win.attributes("-topmost", True)
        try:
            win.attributes("-alpha", 0.96)
        except Exception:
            pass
        win.configure(bg=COLORS["cyan"])

        inner = tk.Frame(win, bg="#111622", padx=10, pady=7)
        inner.pack(fill="both", expand=True, padx=1, pady=1)
        tk.Label(
            inner,
            text=self._text,
            bg="#111622",
            fg=COLORS["text"],
            font=FONTS["small"],
            wraplength=self._wrap_px,
            justify="left",
            anchor="w",
        ).pack()

        win.update_idletasks()
        w = win.winfo_reqwidth()
        h = win.winfo_reqheight()
        sw = win.winfo_screenwidth()
        sh = win.winfo_screenheight()
        if x + w > sw - 12:
            x = max(12, sw - w - 12)
        if y + h > sh - 40:
            y = max(12, y - h - 26)
        win.geometry(f"+{x}+{y}")
        make_noactivate_hud(win)
        self._tip_win = win

    def _hide(self) -> None:
        if self._tip_win is not None:
            try:
                self._tip_win.destroy()
            except Exception:
                pass
            self._tip_win = None


def add_tooltip(widget: tk.Misc, text: str, *, delay_ms: int = 420, wrap_px: int = 300) -> HoverTooltip:
    """Attach a dark-glass hover tooltip to any widget."""
    return HoverTooltip(widget, text, delay_ms=delay_ms, wrap_px=wrap_px)


def build_page_header(parent: tk.Misc, title: str, subtitle: str) -> tk.Frame:
    """Standardized UX page header with clear title and plain-language supporting text."""
    hdr = tk.Frame(parent, bg=COLORS["bg"])
    hdr.pack(fill="x", pady=(0, 10))
    tk.Label(
        hdr, text=title, bg=COLORS["bg"], fg=COLORS["text"], font=("Segoe UI Semibold", 16), anchor="w"
    ).pack(fill="x")
    tk.Label(
        hdr,
        text=subtitle,
        bg=COLORS["bg"],
        fg=COLORS["text_muted"],
        font=FONTS["small"],
        anchor="w",
        wraplength=760,
        justify="left",
    ).pack(fill="x", pady=(2, 0))
    return hdr


def build_section_card(
    parent: tk.Misc,
    heading: str,
    supporting_text: str = "",
    *,
    pad_y: tuple[int, int] = (0, 10),
) -> tk.Frame:
    """Elevated card container with crisp uppercase section header and optional helper text."""
    card = tk.Frame(
        parent,
        bg=COLORS["surface"],
        padx=16,
        pady=12,
        highlightthickness=1,
        highlightbackground=COLORS["border"],
    )
    card.pack(fill="x", pady=pad_y)
    tk.Label(
        card, text=heading.upper(), bg=COLORS["surface"], fg=COLORS["cyan"], font=FONTS["small"], anchor="w"
    ).pack(fill="x")
    if supporting_text:
        tk.Label(
            card,
            text=supporting_text,
            bg=COLORS["surface"],
            fg=COLORS["text_muted"],
            font=FONTS["small"],
            anchor="w",
            wraplength=760,
            justify="left",
        ).pack(fill="x", pady=(2, 8))
    return card


def build_kpi_tile(
    parent: tk.Misc,
    label: str,
    initial_value: str = "—",
    *,
    accent: str = COLORS["text"],
    tooltip: str = "",
) -> tuple[tk.Frame, tk.Label]:
    """Compact metric card used in the Save Inspector & Library Health dashboards."""
    tile = tk.Frame(
        parent,
        bg=COLORS["surface_alt"],
        padx=10,
        pady=8,
        highlightthickness=1,
        highlightbackground=COLORS["border"],
    )
    l_lbl = tk.Label(tile, text=label.upper(), bg=COLORS["surface_alt"], fg=COLORS["text_dim"], font=("Segoe UI Semibold", 7), anchor="w")
    l_lbl.pack(fill="x")
    v_lbl = tk.Label(
        tile, text=initial_value, bg=COLORS["surface_alt"], fg=accent, font=FONTS["body_bold"], anchor="w", wraplength=155, justify="left"
    )
    v_lbl.pack(fill="x", pady=(2, 0))
    if tooltip:
        add_tooltip(tile, tooltip)
        add_tooltip(l_lbl, tooltip)
        add_tooltip(v_lbl, tooltip)
    return tile, v_lbl
