"""Dark-mode theme, Windows 11 dark titlebar & custom icon helpers, File Explorer opener,
non-blocking Toast notifications, and non-focus-stealing 3-second Pre-Autosave HUD Warning Banner.
"""
from __future__ import annotations

import ctypes
import os
import subprocess
import tkinter as tk
from pathlib import Path
from tkinter import ttk
from typing import Optional

from version import APP_ID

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
    "hud_warn": ("Segoe UI Bold", 13),
}

GWL_EXSTYLE = -20
WS_EX_TOPMOST = 0x00000008
WS_EX_TOOLWINDOW = 0x00000080
WS_EX_NOACTIVATE = 0x08000000


def set_windows_app_id(app_id: str = APP_ID) -> None:
    """Assign a custom AppUserModelID so Windows 11 taskbar shows our custom icon, not Python's."""
    try:
        ctypes.windll.shell32.SetCurrentProcessExplicitAppUserModelID(app_id)
    except Exception:
        pass


def apply_app_icon(window: tk.Misc, assets_dir: Path) -> Optional[tk.PhotoImage]:
    """Apply custom .ico and .png icon to a Tk/Toplevel window."""
    ico_path = assets_dir / "app_icon.ico"
    png_path = assets_dir / "app_icon.png"
    photo: Optional[tk.PhotoImage] = None
    try:
        if ico_path.is_file():
            window.iconbitmap(default=str(ico_path))
    except Exception:
        pass
    try:
        png_64 = assets_dir / "app_icon_64.png"
        if png_64.is_file():
            photo = tk.PhotoImage(file=str(png_64))
            window.iconphoto(True, photo)
            window._app_icon_ref = photo  # prevent GC
        elif png_path.is_file():
            from PIL import Image, ImageTk

            img = Image.open(png_path).resize((64, 64), Image.Resampling.LANCZOS)
            photo = ImageTk.PhotoImage(img)
            window.iconphoto(True, photo)
            window._app_icon_ref = photo  # prevent GC
    except Exception:
        pass
    return photo


def open_in_explorer(path: Path) -> bool:
    """Open a directory (or highlight a file) cleanly in Windows File Explorer."""
    try:
        target = Path(path)
        if not target.exists():
            target.mkdir(parents=True, exist_ok=True)
        if target.is_dir():
            os.startfile(str(target))
        else:
            subprocess.Popen(["explorer", "/select,", str(target)])
        return True
    except Exception:
        return False


def make_noactivate_hud(win: tk.Toplevel) -> None:
    """Mark a Toplevel HUD window WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW so it never steals focus from vodka.exe."""
    try:
        win.update_idletasks()
        hwnd = ctypes.windll.user32.GetParent(win.winfo_id()) or win.winfo_id()
        style = ctypes.windll.user32.GetWindowLongW(hwnd, GWL_EXSTYLE)
        ctypes.windll.user32.SetWindowLongW(
            hwnd, GWL_EXSTYLE, style | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST
        )
    except Exception:
        pass


def enable_windows_dark_titlebar(window: tk.Misc) -> None:
    """Apply Windows 11 immersive dark mode title bar via DwmSetWindowAttribute."""
    try:
        window.update_idletasks()
        hwnd = ctypes.windll.user32.GetParent(window.winfo_id())
        if not hwnd:
            hwnd = window.winfo_id()
        val = ctypes.c_int(1)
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

    style.configure("TNotebook", background=COLORS["bg"], borderwidth=0, tabmargins=(0, 4, 0, 0))
    style.configure(
        "TNotebook.Tab",
        background=COLORS["surface"],
        foreground=COLORS["text_muted"],
        padding=(13, 7),
        borderwidth=0,
        font=FONTS["body_bold"],
    )
    style.map(
        "TNotebook.Tab",
        background=[("selected", COLORS["surface_alt"]), ("active", COLORS["surface_hover"])],
        foreground=[("selected", COLORS["text"])],
    )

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
    style.map("Treeview.Heading", background=[("active", COLORS["surface_hover"])])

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

    return style


class ToastManager:
    """Subtle non-blocking, non-focus-stealing bottom-right toast popup."""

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
        make_noactivate_hud(win)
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


class PreAutosaveWarningBanner:
    """
    Prominent, non-focus-stealing top-center HUD banner shown 3 seconds before an autosave
    so the player can let go of movement/combat keys before Safe Mode pauses the game.
    """

    def __init__(self, root: tk.Tk):
        self._root = root
        self._win: Optional[tk.Toplevel] = None
        self._lbl_main: Optional[tk.Label] = None
        self._lbl_sub: Optional[tk.Label] = None

    def update_countdown(self, seconds_left: int) -> None:
        self._root.after(0, lambda: self._render(seconds_left))

    def _render(self, seconds_left: int) -> None:
        if seconds_left <= 0:
            self.hide()
            return
        if self._win is None or not self._win.winfo_exists():
            win = tk.Toplevel(self._root)
            win.overrideredirect(True)
            win.attributes("-topmost", True)
            try:
                win.attributes("-alpha", 0.94)
            except Exception:
                pass
            win.configure(bg=COLORS["amber"])

            box = tk.Frame(win, bg="#1C150C", padx=22, pady=12)
            box.pack(fill="both", expand=True, padx=2, pady=2)

            self._lbl_main = tk.Label(
                box,
                text="",
                bg="#1C150C",
                fg=COLORS["gold"],
                font=FONTS["hud_warn"],
            )
            self._lbl_main.pack()
            self._lbl_sub = tk.Label(
                box,
                text="100% silent background save — keep moving & playing (zero pause menu)",
                bg="#1C150C",
                fg=COLORS["text"],
                font=FONTS["small"],
            )
            self._lbl_sub.pack(pady=(2, 0))

            win.update_idletasks()
            w = 480
            h = 74
            sw = win.winfo_screenwidth()
            win.geometry(f"{w}x{h}+{(sw - w) // 2}+32")
            make_noactivate_hud(win)
            self._win = win

        if self._lbl_main is not None:
            self._lbl_main.configure(text=f"⏱  SILENT AUTOSAVE IN {seconds_left}s")
        self._win.deiconify()

    def hide(self) -> None:
        if self._win is not None:
            try:
                self._win.destroy()
            except Exception:
                pass
            self._win = None
            self._lbl_main = None
            self._lbl_sub = None
