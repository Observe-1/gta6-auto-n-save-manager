"""Helper to install, inspect, and uninstall GTA6SaveManager.asi in VODKA's official Mods folder.

IMPORTANT (VODKA v0.8.1 Safety):
  Never places any files inside VODKA's launcher root directory!
  Installs ONLY `GTA6SaveManager.asi` into VODKA's official `mods/` subfolder
  (`%LOCALAPPDATA%\\VODKA\\mods\\` or the user's configured `modsDir`) so
  `vodka-launcher.exe` lists it cleanly inside its Mods tab with an On/Off toggle.
"""
from __future__ import annotations

import shutil
from pathlib import Path
from typing import Optional, Tuple

from core.paths import detect_environment
from vodka_mod.build_asi import build_default_asi

ASI_FILENAME = "GTA6SaveManager.asi"


def get_vodka_mods_dir() -> Optional[Path]:
    env = detect_environment()
    if env.vodka_dir:
        return Path(env.vodka_dir) / "mods"
    return None


def get_mod_status(base_dir: Path) -> Tuple[bool, str]:
    mods_dir = get_vodka_mods_dir()
    if mods_dir is None:
        return False, "VODKA installation directory not detected."
    target = mods_dir / ASI_FILENAME
    if target.is_file():
        return (
            True,
            f"Installed in VODKA Mods folder: {target}  "
            "(Refresh VODKA Launcher -> Mods tab to toggle On/Off; auto-starts In-Game Menu with vodka.exe)",
        )
    return (
        False,
        f"Not yet installed in {mods_dir}. Click Install to add GTA6SaveManager.asi to VODKA's Mods section.",
    )


def install_vodka_mod(base_dir: Path) -> Tuple[bool, str]:
    mods_dir = get_vodka_mods_dir()
    if mods_dir is None:
        return False, "VODKA installation directory not found."
    src_asi = build_default_asi(base_dir)
    mods_dir.mkdir(parents=True, exist_ok=True)
    dst_asi = mods_dir / ASI_FILENAME
    shutil.copy2(src_asi, dst_asi)
    return (
        True,
        f"Installed {ASI_FILENAME} into {mods_dir} ({dst_asi.stat().st_size} bytes). "
        "Open VODKA Launcher -> Mods to see & toggle it!",
    )


def uninstall_vodka_mod() -> Tuple[bool, str]:
    mods_dir = get_vodka_mods_dir()
    if mods_dir is None:
        return False, "VODKA installation directory not found."
    dst_asi = mods_dir / ASI_FILENAME
    if dst_asi.is_file():
        dst_asi.unlink()
        return True, f"Removed {dst_asi}"
    return True, "Mod was not installed."
