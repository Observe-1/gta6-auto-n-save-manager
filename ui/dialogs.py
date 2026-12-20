"""Modal dialogs: Confirm Delete, Edit Notes/Tags, Snapshot Now, Compare Diff, Session Recovery."""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk
from typing import Dict, List, Optional, Tuple

from core.models import DEFAULT_TAG_COLORS, SaveCategory, SaveRecord, SessionRecoveryIssue
from parser.diff import SaveDiffSummary
from ui.theme import COLORS, FONTS, enable_windows_dark_titlebar


def _center_dialog(dlg: tk.Toplevel, parent: tk.Misc, w: int, h: int) -> None:
    dlg.update_idletasks()
    px = parent.winfo_rootx() + max(0, (parent.winfo_width() - w) // 2)
    py = parent.winfo_rooty() + max(0, (parent.winfo_height() - h) // 2)
    dlg.geometry(f"{w}x{h}+{px}+{py}")
    enable_windows_dark_titlebar(dlg)


class ConfirmDeleteDialog(tk.Toplevel):
    """
    Safety-first delete confirmation dialog showing save name, timestamp, and lock/favorite status.
    Locked/favorited saves require an explicit unlock checkbox before deletion is allowed.
    """

    def __init__(self, parent: tk.Misc, rec: SaveRecord, *, permanent: bool = False):
        super().__init__(parent)
        self.title("Confirm Permanent Delete" if permanent else "Confirm Delete to Restore Bin")
        self.configure(bg=COLORS["bg"])
        self.resizable(False, False)
        self.transient(parent)
        self.grab_set()

        self.confirmed: bool = False
        self.unlock_requested: bool = False
        self._rec = rec

        body = tk.Frame(self, bg=COLORS["bg"], padx=18, pady=16)
        body.pack(fill="both", expand=True)

        header_color = COLORS["red"] if permanent else COLORS["amber"]
        header_txt = (
            "Permanently delete this save from disk?"
            if permanent
            else "Move this save to the Restore Bin?"
        )
        tk.Label(body, text=header_txt, bg=COLORS["bg"], fg=header_color, font=FONTS["h2"], anchor="w").pack(
            fill="x", pady=(0, 10)
        )

        card = tk.Frame(body, bg=COLORS["surface_alt"], padx=12, pady=10, highlightthickness=1, highlightbackground=COLORS["border"])
        card.pack(fill="x", pady=(0, 12))

        lock_desc = []
        if rec.is_favorite:
            lock_desc.append("★ FAVORITE")
        if rec.is_locked:
            lock_desc.append("🔒 LOCKED")
        lock_str = " / ".join(lock_desc) if lock_desc else "Unlocked"
        lock_fg = COLORS["gold"] if rec.is_protected else COLORS["text_muted"]

        info_rows = [
            ("Slot:", f"{rec.slot_label}  ({rec.original_slot_id})"),
            ("Name:", rec.custom_name),
            ("Timestamp:", rec.save_timestamp),
            ("Category:", rec.category),
            ("Protection:", lock_str),
        ]
        for lbl, val in info_rows:
            r = tk.Frame(card, bg=COLORS["surface_alt"])
            r.pack(fill="x", pady=2)
            tk.Label(r, text=lbl, width=12, anchor="w", bg=COLORS["surface_alt"], fg=COLORS["text_muted"], font=FONTS["body_bold"]).pack(side="left")
            fg = lock_fg if lbl == "Protection:" else COLORS["text"]
            tk.Label(r, text=val, anchor="w", bg=COLORS["surface_alt"], fg=fg, font=FONTS["body"]).pack(side="left", fill="x", expand=True)

        self._unlock_var = tk.BooleanVar(value=False)
        if rec.is_protected and not permanent:
            warn_box = tk.Frame(body, bg="#2A1F12", padx=10, pady=8, highlightthickness=1, highlightbackground=COLORS["amber"])
            warn_box.pack(fill="x", pady=(0, 10))
            tk.Label(
                warn_box,
                text="This save is protected (Favorite / Locked) and cannot be deleted until unlocked.",
                bg="#2A1F12",
                fg=COLORS["amber"],
                font=FONTS["small"],
                wraplength=390,
                justify="left",
            ).pack(fill="x", pady=(0, 6))
            tk.Checkbutton(
                warn_box,
                text="Unlock and remove Favorite protection before deleting",
                variable=self._unlock_var,
                command=self._update_btn,
                bg="#2A1F12",
                fg=COLORS["text"],
                selectcolor=COLORS["surface"],
                activebackground="#2A1F12",
                activeforeground=COLORS["text"],
            ).pack(anchor="w")
        else:
            note = (
                "This action cannot be undone. The archived files will be permanently erased."
                if permanent
                else "Deleted saves are kept in the Restore Bin (up to 30 days / last 20 saves) and can be restored anytime."
            )
            tk.Label(body, text=note, bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["small"], wraplength=410, justify="left").pack(
                fill="x", pady=(0, 12)
            )

        btns = tk.Frame(body, bg=COLORS["bg"])
        btns.pack(fill="x")
        ttk.Button(btns, text="Cancel", command=self.destroy).pack(side="right", padx=(8, 0))
        self._del_btn = ttk.Button(
            btns,
            text="Delete Permanently" if permanent else "Move to Restore Bin",
            style="Danger.TButton",
            command=self._on_confirm,
        )
        self._del_btn.pack(side="right")
        self._update_btn()

        _center_dialog(self, parent, 460, 340 if rec.is_protected else 285)

    def _update_btn(self) -> None:
        if self._rec.is_protected and not self._unlock_var.get():
            self._del_btn.configure(state="disabled")
        else:
            self._del_btn.configure(state="normal")

    def _on_confirm(self) -> None:
        self.unlock_requested = bool(self._unlock_var.get())
        self.confirmed = True
        self.destroy()


class EditSaveDialog(tk.Toplevel):
    """Edit custom name, category, free-text notes, and color-coded tags (sidecar only)."""

    def __init__(self, parent: tk.Misc, rec: SaveRecord):
        super().__init__(parent)
        self.title(f"Edit Save {rec.slot_label}")
        self.configure(bg=COLORS["bg"])
        self.resizable(False, False)
        self.transient(parent)
        self.grab_set()

        self.result: Optional[Dict] = None

        body = tk.Frame(self, bg=COLORS["bg"], padx=18, pady=16)
        body.pack(fill="both", expand=True)

        tk.Label(body, text="Custom Name", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["body_bold"]).pack(anchor="w")
        self._name_var = tk.StringVar(value=rec.custom_name)
        ttk.Entry(body, textvariable=self._name_var).pack(fill="x", pady=(3, 10))

        tk.Label(body, text="Category", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["body_bold"]).pack(anchor="w")
        cats = [c.value for c in SaveCategory]
        self._cat_var = tk.StringVar(value=rec.category)
        ttk.Combobox(body, textvariable=self._cat_var, values=cats, state="readonly").pack(fill="x", pady=(3, 10))

        tk.Label(body, text="Color-Coded Tags", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["body_bold"]).pack(anchor="w")
        tag_frame = tk.Frame(body, bg=COLORS["surface_alt"], padx=8, pady=8)
        tag_frame.pack(fill="x", pady=(3, 8))

        self._tag_vars: Dict[str, tk.BooleanVar] = {}
        existing_set = set(rec.tags)
        all_tags = list(DEFAULT_TAG_COLORS.keys()) + [t for t in rec.tags if t not in DEFAULT_TAG_COLORS]
        for idx, tag in enumerate(all_tags):
            var = tk.BooleanVar(value=(tag in existing_set))
            self._tag_vars[tag] = var
            color = DEFAULT_TAG_COLORS.get(tag, COLORS["cyan"])
            cb = tk.Checkbutton(
                tag_frame,
                text=tag,
                variable=var,
                bg=COLORS["surface_alt"],
                fg=color,
                selectcolor=COLORS["surface"],
                activebackground=COLORS["surface_alt"],
                activeforeground=color,
                font=FONTS["body_bold"],
            )
            cb.grid(row=idx // 3, column=idx % 3, sticky="w", padx=6, pady=2)

        custom_row = tk.Frame(body, bg=COLORS["bg"])
        custom_row.pack(fill="x", pady=(0, 10))
        tk.Label(custom_row, text="Extra Tags (comma-separated):", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["small"]).pack(anchor="w")
        self._extra_tags_var = tk.StringVar(value="")
        ttk.Entry(custom_row, textvariable=self._extra_tags_var).pack(fill="x", pady=(2, 0))

        tk.Label(body, text="Notes (sidecar only — binary save never modified)", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["body_bold"]).pack(anchor="w")
        self._notes_txt = tk.Text(
            body,
            height=5,
            bg=COLORS["surface_alt"],
            fg=COLORS["text"],
            insertbackground=COLORS["text"],
            relief="flat",
            highlightthickness=1,
            highlightbackground=COLORS["border"],
            font=FONTS["body"],
            wrap="word",
        )
        self._notes_txt.insert("1.0", rec.notes)
        self._notes_txt.pack(fill="both", expand=True, pady=(3, 12))

        btns = tk.Frame(body, bg=COLORS["bg"])
        btns.pack(fill="x")
        ttk.Button(btns, text="Cancel", command=self.destroy).pack(side="right", padx=(8, 0))
        ttk.Button(btns, text="Save Changes", style="Accent.TButton", command=self._save).pack(side="right")

        _center_dialog(self, parent, 460, 445)

    def _save(self) -> None:
        tags = [t for t, v in self._tag_vars.items() if v.get()]
        for extra in self._extra_tags_var.get().split(","):
            s = extra.strip()
            if s and s not in tags:
                tags.append(s)
        self.result = {
            "custom_name": self._name_var.get().strip() or "Unnamed Save",
            "category": self._cat_var.get(),
            "tags": tags,
            "notes": self._notes_txt.get("1.0", "end-1c").strip(),
        }
        self.destroy()


class SnapshotDialog(tk.Toplevel):
    """One-click Snapshot Now dialog with optional label, note, category, and tags."""

    def __init__(self, parent: tk.Misc, available_slots: List[str]):
        super().__init__(parent)
        self.title("Snapshot Live Save Now")
        self.configure(bg=COLORS["bg"])
        self.resizable(False, False)
        self.transient(parent)
        self.grab_set()
        self.result: Optional[Dict] = None

        body = tk.Frame(self, bg=COLORS["bg"], padx=18, pady=16)
        body.pack(fill="both", expand=True)

        tk.Label(body, text="Create Verified Instant Backup", bg=COLORS["bg"], fg=COLORS["cyan"], font=FONTS["h2"]).pack(anchor="w", pady=(0, 8))

        tk.Label(body, text="Live Slot to Snapshot", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["body_bold"]).pack(anchor="w")
        choices = ["Latest Modified Slot"] + available_slots
        self._slot_var = tk.StringVar(value=choices[0])
        ttk.Combobox(body, textvariable=self._slot_var, values=choices, state="readonly").pack(fill="x", pady=(3, 8))

        tk.Label(body, text="Custom Name (optional)", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["body_bold"]).pack(anchor="w")
        self._name_var = tk.StringVar(value="")
        ttk.Entry(body, textvariable=self._name_var).pack(fill="x", pady=(3, 8))

        tk.Label(body, text="Category", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["body_bold"]).pack(anchor="w")
        self._cat_var = tk.StringVar(value=SaveCategory.MANUAL.value)
        ttk.Combobox(
            body,
            textvariable=self._cat_var,
            values=[SaveCategory.MANUAL.value, SaveCategory.MISSION_BACKUP.value],
            state="readonly",
        ).pack(fill="x", pady=(3, 8))

        tk.Label(body, text="Quick Note (optional)", bg=COLORS["bg"], fg=COLORS["text_muted"], font=FONTS["body_bold"]).pack(anchor="w")
        self._note_var = tk.StringVar(value="")
        ttk.Entry(body, textvariable=self._note_var).pack(fill="x", pady=(3, 6))

        # V3 QoL: One-click Quick-Note Templates
        tpl_row = tk.Frame(body, bg=COLORS["bg"])
        tpl_row.pack(fill="x", pady=(0, 8))
        tk.Label(tpl_row, text="Templates:", bg=COLORS["bg"], fg=COLORS["text_dim"], font=FONTS["small"]).pack(side="left", padx=(0, 4))
        for tpl_lbl, tpl_txt in (
            ("Pre-Mission", "Before mission choice"),
            ("Heist Prep", "Pre-heist safety checkpoint"),
            ("Free Roam", "Free roam cash & garage snapshot"),
            ("Mod Test", "Before testing mods"),
        ):
            ttk.Button(
                tpl_row,
                text=tpl_lbl,
                command=lambda t=tpl_txt, n=tpl_lbl: (self._note_var.set(t), self._name_var.set(self._name_var.get() or n)),
            ).pack(side="left", padx=(0, 4))

        tag_row = tk.Frame(body, bg=COLORS["bg"])
        tag_row.pack(fill="x", pady=(0, 12))
        self._tag_vars: Dict[str, tk.BooleanVar] = {}
        for tag in ("Story", "Free Roam", "100% Grind", "Experimental"):
            v = tk.BooleanVar(value=False)
            self._tag_vars[tag] = v
            tk.Checkbutton(
                tag_row,
                text=tag,
                variable=v,
                bg=COLORS["bg"],
                fg=DEFAULT_TAG_COLORS[tag],
                selectcolor=COLORS["surface_alt"],
                activebackground=COLORS["bg"],
                activeforeground=DEFAULT_TAG_COLORS[tag],
                font=FONTS["small"],
            ).pack(side="left", padx=(0, 8))

        btns = tk.Frame(body, bg=COLORS["bg"])
        btns.pack(fill="x")
        ttk.Button(btns, text="Cancel", command=self.destroy).pack(side="right", padx=(8, 0))
        ttk.Button(btns, text="Snapshot Now", style="Accent.TButton", command=self._ok).pack(side="right")

        _center_dialog(self, parent, 480, 385)

    def _ok(self) -> None:
        slot = self._slot_var.get()
        self.result = {
            "slot_id": None if slot == "Latest Modified Slot" else slot,
            "custom_name": self._name_var.get().strip(),
            "category": self._cat_var.get(),
            "notes": self._note_var.get().strip(),
            "tags": [t for t, v in self._tag_vars.items() if v.get()],
        }
        self.destroy()


class CompareSavesDialog(tk.Toplevel):
    """Side-by-side Compare / Diff viewer between two archived saves."""

    def __init__(self, parent: tk.Misc, summary: SaveDiffSummary):
        super().__init__(parent)
        self.title("Compare Saves (Side-by-Side Diff)")
        self.configure(bg=COLORS["bg"])
        self.transient(parent)

        body = tk.Frame(self, bg=COLORS["bg"], padx=16, pady=14)
        body.pack(fill="both", expand=True)

        hdr = tk.Frame(body, bg=COLORS["bg"])
        hdr.pack(fill="x", pady=(0, 10))
        tk.Label(hdr, text="Save Compare / Diff", bg=COLORS["bg"], fg=COLORS["cyan"], font=FONTS["title"]).pack(side="left")
        badge_txt = "IDENTICAL BYTES" if summary.identical_bytes else "DIFFERENT SAVES"
        badge_bg = "#14532D" if summary.identical_bytes else "#3B1D38"
        tk.Label(hdr, text=badge_txt, bg=badge_bg, fg="#FFFFFF", font=FONTS["small"], padx=8, pady=3).pack(side="right")

        cols = ("field", "left", "right", "delta")
        tree = ttk.Treeview(body, columns=cols, show="headings", height=16)
        tree.heading("field", text="Field")
        tree.heading("left", text=f"Save A: {summary.left_label}")
        tree.heading("right", text=f"Save B: {summary.right_label}")
        tree.heading("delta", text="Delta / Diff")

        tree.column("field", width=175, anchor="w")
        tree.column("left", width=230, anchor="w")
        tree.column("right", width=230, anchor="w")
        tree.column("delta", width=155, anchor="w")

        tree.tag_configure("changed", background="#242238", foreground="#FDE68A")
        tree.tag_configure("same", background=COLORS["surface"], foreground=COLORS["text_muted"])

        for row in summary.rows:
            tag = "changed" if row.changed else "same"
            tree.insert("", "end", values=(row.field_name, row.left_value, row.right_value, row.delta), tags=(tag,))

        sb = ttk.Scrollbar(body, orient="vertical", command=tree.yview)
        tree.configure(yscrollcommand=sb.set)
        tree.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")

        footer = tk.Frame(self, bg=COLORS["bg"], padx=16, pady=10)
        footer.pack(fill="x")
        ttk.Button(footer, text="Close", command=self.destroy).pack(side="right")

        _center_dialog(self, parent, 840, 560)


class SessionRecoveryDialog(tk.Toplevel):
    """Startup Session Recovery Check report when live saves differ or show corruption."""

    def __init__(self, parent: tk.Misc, issues: List[SessionRecoveryIssue]):
        super().__init__(parent)
        self.title("Session Recovery Check")
        self.configure(bg=COLORS["bg"])
        self.transient(parent)
        self.grab_set()
        self.archive_now: bool = False

        body = tk.Frame(self, bg=COLORS["bg"], padx=18, pady=16)
        body.pack(fill="both", expand=True)

        has_corrupt = any(i.status in ("corrupt_live", "archive_mismatch") for i in issues)
        fg = COLORS["red"] if has_corrupt else COLORS["amber"]
        title = (
            "⚠ Save Integrity Warning Detected"
            if has_corrupt
            else "Session Recovery: Unarchived Live Saves Found"
        )
        tk.Label(body, text=title, bg=COLORS["bg"], fg=fg, font=FONTS["h2"]).pack(anchor="w", pady=(0, 8))

        box = tk.Frame(body, bg=COLORS["surface"], padx=10, pady=8)
        box.pack(fill="both", expand=True, pady=(0, 12))

        for issue in issues:
            if issue.status == "ok":
                continue
            color = COLORS["red"] if issue.status in ("corrupt_live", "archive_mismatch") else COLORS["amber"]
            tk.Label(
                box,
                text=f"[{issue.status.upper()}] {issue.slot_id}: {issue.message}",
                bg=COLORS["surface"],
                fg=color,
                font=FONTS["small"],
                anchor="w",
                wraplength=500,
                justify="left",
            ).pack(fill="x", pady=3)

        btns = tk.Frame(body, bg=COLORS["bg"])
        btns.pack(fill="x")
        ttk.Button(btns, text="Dismiss", command=self.destroy).pack(side="right", padx=(8, 0))
        if any(i.status == "unarchived_newer" for i in issues):
            ttk.Button(
                btns,
                text="Archive Newer Live Saves Now",
                style="Accent.TButton",
                command=self._archive,
            ).pack(side="right")

        _center_dialog(self, parent, 560, 310)

    def _archive(self) -> None:
        self.archive_now = True
        self.destroy()
