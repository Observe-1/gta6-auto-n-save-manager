"""Dark-mode theme, Windows 11 dark titlebar helper, and non-blocking Toast notifications."""
from __future__ import annotations

import ctypes
import tkinter as tk
from tkinter import ttk
from typing import Optional

COLORS = {
    "bg": "#0D1017",
    "surface": "#151A24",
    "surface_alt": "#1C2331",
    "surface_hover": "#242D3F",
    "border": "#2A3447",
    "text": "#EDF2F7",
    "text_muted": "#94A3B8",
    "text_dim": "#64748B",
    "accent": "#E94560",       # Vice / Leonida coral-crimson
    "accent_hover": "#FF5A75",
    "cyan": "#38BDF8",
    "green": "#22C55E",
    "amber": "#F59E0B",
    "red": "#EF4444",
    "gold": "#FACC15",
    "purple": "#A855F7",
    "select_bg": "#25344E",
}

FONTS = {
    "title": ("Segoe UI Semibold", 15),
    "h2": ("Segoe UI Semibold", 11),
    "body": ("Segoe UI", 9),
    "body_bold": ("Segoe UI Semibold", 9),
    "small": ("Segoe UI", 8),
    "mono": ("Cascadia Mono", 9),
    "countdown": ("Segoe UI Bold", 24),
}


def enable_windows_dark_titlebar(window: tk.Misc) -> None:
    """Apply Windows 11 immersive dark mode title bar via DwmSetWindowAttribute."""
    try:
        window.update_idletasks()
        hwnd = ctypes.windll.user32.GetParent(window.winfo_id())
        if not hwnd:
            hwnd = window.winfo_id()
        val = ctypes.c_int(1)
        # DWMWA_USE_IMMERSIVE_DARK_MODE = 20 (Win10 2004+ / Win11)
        ctypes.windll.dwmapi.DwmSetWindowAttribute(
            hwnd, 20, ctypes.byref(val), ctypes.sizeof(val)
        )
    except Exception:
        pass


def apply_dark_theme(root: tk.Tk) -> ttk.Style:
    """Configure a cohesive dark-mode ttk theme across all controls."""
    root.configure(bg=COLORS["bg"])
    style = ttk.Style(root)
    style.theme_use("clam")

    style.configure(".", background=COLORS["bg"], foreground=COLORS["text"], font=FONTS["body"])
    style.configure("TFrame", background=COLORS["bg"])
    style.configure("Surface.TFrame", background=COLORS["surface"])
    style.configure("Card.TFrame", background=COLORS["surface_alt"])
    style.configure("TLabel", background=COLORS["bg"], foreground=COLORS["text"], font=FONTS["body"])
    style.configure("Surface.TLabel", background=COLORS["surface"], foreground=COLORS["text"])
    style.configure("Card.TLabel", background=COLORS["surface_alt"], foreground=COLORS["text"])
    style.configure("Muted.TLabel", background=COLORS["bg"], foreground=COLORS["text_muted"])
    style.configure("SurfaceMuted.TLabel", background=COLORS["surface"], foreground=COLORS["text_muted"])
    style.configure("Heading.TLabel", background=COLORS["surface"], foreground=COLORS["text"], font=FONTS["h2"])

    # Buttons
    style.configure(
        "TButton",
        background=COLORS["surface_alt"],
        foreground=COLORS["text"],
        bordercolor=COLORS["border"],
        darkcolor=COLORS["surface_alt"],
        lightcolor=COLORS["surface_alt"],
        focusthickness=0,
        padding=(10, 5),
        font=FONTS["body_bold"],
    )
    style.map(
        "TButton",
        background=[("active", COLORS["surface_hover"]), ("disabled", COLORS["surface"])],
        foreground=[("disabled", COLORS["text_dim"])],
    )

    style.configure(
        "Accent.TButton",
        background=COLORS["accent"],
        foreground="#FFFFFF",
        bordercolor=COLORS["accent"],
        padding=(12, 6),
        font=FONTS["body_bold"],
    )
    style.map(
        "Accent.TButton",
        background=[("active", COLORS["accent_hover"]), ("disabled", "#5A2430")],
    )

    style.configure(
        "Success.TButton",
        background="#166534",
        foreground="#FFFFFF",
        bordercolor="#22C55E",
        padding=(10, 5),
        font=FONTS["body_bold"],
    )
    style.map("Success.TButton", background=[("active", "#15803D")])

    style.configure(
        "Danger.TButton",
        background="#7F1D1D",
        foreground="#FFFFFF",
        bordercolor="#EF4444",
        padding=(10, 5),
        font=FONTS["body_bold"],
    )
    style.map("Danger.TButton", background=[("active", "#991B1B")])

    # Notebook Tabs
    style.configure(
        "TNotebook",
        background=COLORS["bg"],
        borderwidth=0,
        tabmargins=(0, 4, 0, 0),
    )
    style.configure(
        "TNotebook.Tab",
        background=COLORS["surface"],
        foreground=COLORS["text_muted"],
        padding=(14, 7),
        borderwidth=0,
        font=FONTS["body_bold"],
    )
    style.map(
        "TNotebook.Tab",
        background=[("selected", COLORS["surface_alt"]), ("active", COLORS["surface_hover"])],
        foreground=[("selected", COLORS["text"])],
    )

    # Entries & Comboboxes
    style.configure(
        "TEntry",
        fieldbackground=COLORS["surface_alt"],
        foreground=COLORS["text"],
        insertcolor=COLORS["text"],
        bordercolor=COLORS["border"],
        padding=5,
    )
    style.configure(
        "TCombobox",
        fieldbackground=COLORS["surface_alt"],
        background=COLORS["surface_alt"],
        foreground=COLORS["text"],
        arrowcolor=COLORS["text_muted"],
        bordercolor=COLORS["border"],
        padding=4,
    )
    style.map(
        "TCombobox",
        fieldbackground=[("readonly", COLORS["surface_alt"])],
        selectbackground=[("readonly", COLORS["select_bg"])],
        selectforeground=[("readonly", COLORS["text"])],
    )
    style.configure(
        "TSpinbox",
        fieldbackground=COLORS["surface_alt"],
        background=COLORS["surface_alt"],
        foreground=COLORS["text"],
        arrowcolor=COLORS["text_muted"],
        bordercolor=COLORS["border"],
    )
    style.configure(
        "TCheckbutton",
        background=COLORS["surface"],
        foreground=COLORS["text"],
        indicatorcolor=COLORS["surface_alt"],
        indicatorrelief="flat",
    )
    style.map(
        "TCheckbutton",
        background=[("active", COLORS["surface"])],
        indicatorcolor=[("selected", COLORS["accent"])],
    )

    # Treeview
    style.configure(
        "Treeview",
        background=COLORS["surface"],
        fieldbackground=COLORS["surface"],
        foreground=COLORS["text"],
        rowheight=28,
        borderwidth=0,
        font=FONTS["body"],
    )
    style.configure(
        "Treeview.Heading",
        background=COLORS["surface_alt"],
        foreground=COLORS["text_muted"],
        relief="flat",
        font=FONTS["body_bold"],
        padding=(8, 6),
    )
    style.map(
        "Treeview",
        background=[("selected", COLORS["select_bg"])],
        foreground=[("selected", "#FFFFFF")],
    )
    style.map(
        "Treeview.Heading",
        background=[("active", COLORS["surface_hover"])],
    )

    # Scrollbars
    style.configure(
        "Vertical.TScrollbar",
        background=COLORS["surface_alt"],
        troughcolor=COLORS["surface"],
        bordercolor=COLORS["surface"],
        arrowcolor=COLORS["text_muted"],
    )
    style.configure(
        "Horizontal.TScrollbar",
        background=COLORS["surface_alt"],
        troughcolor=COLORS["surface"],
        bordercolor=COLORS["surface"],
        arrowcolor=COLORS["text_muted"],
    )

    # Progressbar
    style.configure(
        "Horizontal.TProgressbar",
        background=COLORS["cyan"],
        troughcolor=COLORS["surface_alt"],
        bordercolor=COLORS["border"],
        thickness=8,
    )

    return style


class ToastManager:
    """Subtle non-blocking bottom-right toast popup for autosave and checksum events."""

    def __init__(self, root: tk.Tk):
        self._root = root
        self._active: Optional[tk.Toplevel] = None
        self._after_id: Optional[str] = None

    def show(self, title: str, message: str, level: str = "info", duration_ms: int = 3800) -> None:
        self._root.after(0, lambda: self._render(title, message, level, duration_ms))

    def _render(self, title: str, message: str, level: str, duration_ms: int) -> None:
        self.dismiss()
        accent_map = {
            "success": COLORS["green"],
            "warn": COLORS["amber"],
            "error": COLORS["red"],
            "info": COLORS["cyan"],
        }
        accent = accent_map.get(level, COLORS["cyan"])

        win = tk.Toplevel(self._root)
        win.overrideredirect(True)
        win.attributes("-topmost", True)
        try:
            win.attributes("-alpha", 0.94)
        except Exception:
            pass
        win.configure(bg=COLORS["border"])

        inner = tk.Frame(win, bg=COLORS["surface_alt"], padx=12, pady=9)
        inner.pack(fill="both", expand=True, padx=1, pady=1)

        stripe = tk.Frame(inner, bg=accent, width=4)
        stripe.pack(side="left", fill="y", padx=(0, 10))

        body = tk.Frame(inner, bg=COLORS["surface_alt"])
        body.pack(side="left", fill="both", expand=True)

        tk.Label(
            body, text=title, bg=COLORS["surface_alt"], fg=accent, font=FONTS["body_bold"], anchor="w"
        ).pack(fill="x")
        tk.Label(
            body,
            text=message,
            bg=COLORS["surface_alt"],
            fg=COLORS["text"],
            font=FONTS["small"],
            anchor="w",
            wraplength=310,
            justify="left",
        ).pack(fill="x", pady=(2, 0))

        win.update_idletasks()
        w = max(280, win.winfo_reqwidth())
        h = win.winfo_reqheight()
        sw = win.winfo_screenwidth()
        sh = win.winfo_screenheight()
        win.geometry(f"{w}x{h}+{sw - w - 24}+{sh - h - 68}")
        win.bind("<Button-1>", lambda _e: self.dismiss())

        self._active = win
        self._after_id = self._root.after(duration_ms, self.dismiss)

    def dismiss(self) -> None:
        if self._after_id:
            try:
                self._root.after_cancel(self._after_id)
            except Exception:
                pass
            self._after_id = None
        if self._active:
            try:
                self._active.destroy()
            except Exception:
                pass
            self._active = None
