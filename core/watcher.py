"""Real-time debounced file watcher for VODKA Connected Storage containers and flat save files."""
from __future__ import annotations

import logging
import threading
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Dict, List, Optional, Tuple

from core.paths import (
    CONTAINER_PATTERN,
    find_profile_save_dir,
    get_latest_version_dir,
    is_story_save_slot,
)

logger = logging.getLogger("gta6_save_manager.watcher")

FLAT_SAVE_EXTENSIONS = {".sav", ".dat", ".bin", ".slot", ".gta6"}


@dataclass
class DetectedLiveSave:
    """Represents a live save slot discovered inside the watched save directory."""
    slot_id: str                  # e.g., SARC0000 or filename stem
    container_dir_name: str       # e.g., SARC0000~f3a9b4e1a0576c96 ("" for flat)
    container_version: str        # e.g., v7 ("" for flat)
    profile_rel_path: str         # Relative path from save_root to profile container parent
    source_type: str              # "vodka_container" | "flat_file"
    source_path: Path             # Folder (for container version dir) or file (for flat)
    signature: Tuple[int, int]    # (total_bytes, max_mtime_ns) for change detection


def scan_live_saves(
    save_root: Path,
    include_profile_containers: bool = False,
) -> List[DetectedLiveSave]:
    """
    Scan `save_root` for either VODKA v0.8.1 Connected Storage containers
    or flat save files (LARP / mock layouts).
    """
    results: List[DetectedLiveSave] = []
    if not save_root or not save_root.exists() or not save_root.is_dir():
        return results

    profile_dir = find_profile_save_dir(save_root)
    if profile_dir is not None:
        try:
            profile_rel = profile_dir.relative_to(save_root).as_posix()
            if profile_rel == ".":
                profile_rel = ""
        except ValueError:
            profile_rel = ""

        for child in sorted(profile_dir.iterdir()):
            if not child.is_dir():
                continue
            m = CONTAINER_PATTERN.match(child.name)
            if not m:
                continue
            slot_id = m.group(1)
            if not include_profile_containers and not is_story_save_slot(slot_id):
                continue
            ver_dir = get_latest_version_dir(child)
            if ver_dir is None:
                continue
            files = [p for p in ver_dir.iterdir() if p.is_file()]
            if not files:
                continue
            total_sz = sum(p.stat().st_size for p in files)
            max_mt = max(p.stat().st_mtime_ns for p in files)
            results.append(
                DetectedLiveSave(
                    slot_id=slot_id,
                    container_dir_name=child.name,
                    container_version=ver_dir.name,
                    profile_rel_path=profile_rel,
                    source_type="vodka_container",
                    source_path=ver_dir,
                    signature=(total_sz, max_mt),
                )
            )
        return results

    # Fallback: flat save directory (e.g., SGTA*, *.sav, *.bin)
    for fp in sorted(save_root.iterdir()):
        if not fp.is_file():
            continue
        if fp.name.endswith(".tmp") or fp.name.endswith(".bak"):
            continue
        if fp.suffix.lower() in FLAT_SAVE_EXTENSIONS or fp.name.upper().startswith(("SGTA", "SARC", "SAVE")):
            st = fp.stat()
            results.append(
                DetectedLiveSave(
                    slot_id=fp.name,
                    container_dir_name="",
                    container_version="",
                    profile_rel_path="",
                    source_type="flat_file",
                    source_path=fp,
                    signature=(st.st_size, st.st_mtime_ns),
                )
            )
    return results


class SaveDirectoryWatcher:
    """
    Background polling watcher with write-stability debounce.
    Never interrupts the game; waits until a modified save stops changing
    for one full poll interval before emitting `on_save_changed`.
    """

    def __init__(
        self,
        get_save_root: Callable[[], Optional[Path]],
        on_save_changed: Callable[[DetectedLiveSave], None],
        poll_interval_seconds: float = 2.0,
        include_profile_containers: bool = False,
    ):
        self._get_save_root = get_save_root
        self._on_save_changed = on_save_changed
        self._poll_interval = max(0.5, float(poll_interval_seconds))
        self._include_profile = include_profile_containers

        self._stop_event = threading.Event()
        self._pause_event = threading.Event()
        self._thread: Optional[threading.Thread] = None

        # Known stable state: key -> (version, signature)
        self._known: Dict[str, Tuple[str, Tuple[int, int]]] = {}
        # Pending changes awaiting write-stability confirmation
        self._pending: Dict[str, Tuple[DetectedLiveSave, float]] = {}

    @property
    def is_running(self) -> bool:
        return self._thread is not None and self._thread.is_alive()

    def pause(self) -> None:
        """Temporarily suspend change callbacks (e.g., during an atomic swap)."""
        self._pause_event.set()

    def resume(self, resync: bool = True) -> None:
        if resync:
            self.seed_baseline()
        self._pause_event.clear()

    def seed_baseline(self) -> None:
        """Snapshot current live save signatures so startup does not re-trigger unchanged saves."""
        root = self._get_save_root()
        self._known.clear()
        self._pending.clear()
        if not root:
            return
        for item in scan_live_saves(root, self._include_profile):
            self._known[item.slot_id] = (item.container_version, item.signature)

    def start(self) -> None:
        if self.is_running:
            return
        self._stop_event.clear()
        self.seed_baseline()
        self._thread = threading.Thread(target=self._loop, name="SaveWatcher", daemon=True)
        self._thread.start()
        logger.info("SaveDirectoryWatcher started (interval=%.1fs)", self._poll_interval)

    def stop(self) -> None:
        self._stop_event.set()
        if self._thread and self._thread.is_alive():
            self._thread.join(timeout=3.0)
        self._thread = None
        logger.info("SaveDirectoryWatcher stopped")

    def poll_once(self) -> List[DetectedLiveSave]:
        """Run one scan cycle synchronously (useful for tests)."""
        emitted: List[DetectedLiveSave] = []
        if self._pause_event.is_set():
            return emitted
        root = self._get_save_root()
        if not root or not root.exists():
            return emitted

        current = scan_live_saves(root, self._include_profile)
        now = time.monotonic()

        for item in current:
            state = (item.container_version, item.signature)
            prev = self._known.get(item.slot_id)
            if prev == state:
                self._pending.pop(item.slot_id, None)
                continue

            pend = self._pending.get(item.slot_id)
            if pend is None:
                self._pending[item.slot_id] = (item, now)
            else:
                prev_item, first_seen = pend
                if (prev_item.container_version, prev_item.signature) != state:
                    # Still being written by game; reset stability timer
                    self._pending[item.slot_id] = (item, now)
                elif (now - first_seen) >= min(self._poll_interval, 0.8):
                    # Stable! Emit and update baseline
                    self._known[item.slot_id] = state
                    self._pending.pop(item.slot_id, None)
                    emitted.append(item)
                    try:
                        self._on_save_changed(item)
                    except Exception:
                        logger.exception("Error handling live save change for %s", item.slot_id)

        return emitted

    def _loop(self) -> None:
        while not self._stop_event.is_set():
            try:
                self.poll_once()
            except Exception:
                logger.exception("SaveDirectoryWatcher poll error")
            self._stop_event.wait(self._poll_interval)
