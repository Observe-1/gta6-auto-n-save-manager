"""Auto-detection for VODKA v0.8.1 and LARP GTA 6 save directories and executables."""
from __future__ import annotations

import json
import os
import re
from pathlib import Path
from typing import List, Optional, Tuple

from core.models import DetectedEnvironment

# Matches VODKA Xbox Connected Storage containers like SARC0000~f3a9b4e1a0576c96
CONTAINER_PATTERN = re.compile(r"^([A-Za-z0-9_\-]+)~([0-9a-fA-F]{8,32})$")
VERSION_DIR_PATTERN = re.compile(r"^v(\d+)$", re.IGNORECASE)
GAME_SAVE_SLOT_PATTERN = re.compile(r"^SARC(\d{4})$", re.IGNORECASE)


def _expand(p: str) -> Path:
    return Path(os.path.expandvars(p))


def find_vodka_launcher_config() -> Optional[Path]:
    candidates = [
        _expand(r"%APPDATA%\app.skuza.vodka\launcher-config.json"),
        _expand(r"%LOCALAPPDATA%\VODKA\launcher-config.json"),
        _expand(r"%LOCALAPPDATA%\app.skuza.vodka\launcher-config.json"),
    ]
    for c in candidates:
        if c.is_file():
            return c
    return None


def find_profile_save_dir(save_root: Path) -> Optional[Path]:
    """
    Given a VODKA `saves` root (e.g. ...\\data\\7952987A\\saves) or a direct profile dir,
    locate the deepest directory holding Connected Storage containers (e.g., SARC0000~...).
    """
    if not save_root.exists() or not save_root.is_dir():
        return None

    # Check if save_root itself directly contains containers
    try:
        for child in save_root.iterdir():
            if child.is_dir() and CONTAINER_PATTERN.match(child.name):
                return save_root
    except OSError:
        return None

    # Walk up to depth 4 to find container folders
    queue: List[Tuple[Path, int]] = [(save_root, 0)]
    while queue:
        cur, depth = queue.pop(0)
        if depth > 4:
            continue
        try:
            children = list(cur.iterdir())
        except OSError:
            continue
        for child in children:
            if child.is_dir():
                if CONTAINER_PATTERN.match(child.name):
                    return cur
                queue.append((child, depth + 1))
    return None


def is_vodka_save_root(path: Path) -> bool:
    return find_profile_save_dir(path) is not None


def detect_environment() -> DetectedEnvironment:
    """Discover VODKA v0.8.1 / LARP install, launcher config, executable, and live save root."""
    env = DetectedEnvironment()
    detected_save_roots: List[str] = []

    cfg_path = find_vodka_launcher_config()
    if cfg_path:
        env.launcher_config_path = str(cfg_path)
        env.runtime_name = "VODKA v0.8.1"
        try:
            cfg = json.loads(cfg_path.read_text(encoding="utf-8"))
            paths = cfg.get("paths", {})
            env.game_dir = paths.get("gameDir", "") or ""
            larp_exe = paths.get("larpExe", "") or ""
            if larp_exe and Path(larp_exe).exists():
                env.vodka_exe = larp_exe
                env.vodka_dir = str(Path(larp_exe).parent)
                launcher_candidate = Path(larp_exe).parent / "vodka-launcher.exe"
                if launcher_candidate.exists():
                    env.vodka_launcher_exe = str(launcher_candidate)

            data_dir = paths.get("dataDir", "") or ""
            if data_dir and Path(data_dir).is_dir():
                # Scan title-id subfolders inside dataDir (e.g. 7952987A/saves)
                for sub in sorted(Path(data_dir).iterdir()):
                    if sub.is_dir():
                        saves_candidate = sub / "saves"
                        if saves_candidate.is_dir():
                            detected_save_roots.append(str(saves_candidate))
        except Exception:
            pass

    # Fallback probe for VODKA / LARP locations
    fallback_exe_dirs = [
        _expand(r"%LOCALAPPDATA%\VODKA"),
        _expand(r"%LOCALAPPDATA%\LARP"),
        Path(r"C:\Grand Theft Auto VI"),
    ]
    if not env.vodka_exe:
        for d in fallback_exe_dirs:
            for exe_name in ("vodka.exe", "larp.exe"):
                cand = d / exe_name
                if cand.is_file():
                    env.vodka_exe = str(cand)
                    env.vodka_dir = str(d)
                    if env.runtime_name == "Unknown":
                        env.runtime_name = "VODKA" if exe_name == "vodka.exe" else "LARP"
                    lc = d / "vodka-launcher.exe"
                    if lc.is_file():
                        env.vodka_launcher_exe = str(lc)
                    break
            if env.vodka_exe:
                break

    fallback_save_roots = [
        _expand(r"%APPDATA%\app.skuza.vodka\data"),
        _expand(r"%APPDATA%\larp\data"),
        _expand(r"%LOCALAPPDATA%\larp\data"),
        _expand(r"%USERPROFILE%\Documents\Rockstar Games\GTA VI\Profiles"),
    ]
    for base in fallback_save_roots:
        if not base.is_dir():
            continue
        if (base / "saves").is_dir() and str(base / "saves") not in detected_save_roots:
            detected_save_roots.append(str(base / "saves"))
        try:
            for sub in base.iterdir():
                if sub.is_dir() and (sub / "saves").is_dir():
                    s = str(sub / "saves")
                    if s not in detected_save_roots:
                        detected_save_roots.append(s)
        except OSError:
            pass

    env.detected_paths = detected_save_roots
    if detected_save_roots:
        env.save_root = detected_save_roots[0]
        prof = find_profile_save_dir(Path(env.save_root))
        if prof:
            env.profile_save_dir = str(prof)

    return env


def get_latest_version_dir(container_dir: Path) -> Optional[Path]:
    """Return the highest `v<N>` version subdirectory inside a VODKA Connected Storage container."""
    best_num = -1
    best_path: Optional[Path] = None
    try:
        for child in container_dir.iterdir():
            if not child.is_dir():
                continue
            m = VERSION_DIR_PATTERN.match(child.name)
            if m:
                num = int(m.group(1))
                if num > best_num:
                    best_num = num
                    best_path = child
    except OSError:
        return None
    return best_path


def parse_version_number(ver_name: str) -> int:
    m = VERSION_DIR_PATTERN.match(ver_name or "")
    return int(m.group(1)) if m else 0


def is_story_save_slot(slot_name: str) -> bool:
    """True for SARC0000..SARC0015 story/autosave slots (excludes Player & SettingsProfileSettings)."""
    return bool(GAME_SAVE_SLOT_PATTERN.match(slot_name))


def is_autosave_slot_name(slot_name: str) -> bool:
    """SARC0015 is GTA 6's dedicated autosave container slot."""
    return slot_name.upper() == "SARC0015"
