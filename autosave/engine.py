"""Configurable Timed Autosave Engine with 3-second pre-save key-release warning,
countdown, state machine, dedicated rotating pool archiving, automatic backend fallback,
and notifications.
"""
from __future__ import annotations

import logging
import math
import threading
import time
from dataclasses import dataclass
from datetime import datetime, timezone
from typing import Callable, Optional

from autosave.trigger import AutosaveState, IAutosaveTrigger, TriggerResult
from autosave.win32_input import play_sound
from core.manager import SaveManager
from core.models import SaveCategory, SaveRecord
from core.watcher import scan_live_saves

logger = logging.getLogger("gta6_save_manager.autosave")

AUTOSAVE_PRESET_MINUTES = (2, 5, 10, 15, 30)


@dataclass
class AutosaveEvent:
    level: str            # "info" | "success" | "warn" | "error"
    title: str
    message: str
    timestamp: str


class TimedAutosaveEngine:
    """
    Background timer scheduler that manages:
      - Global On/Off switch
      - Configurable interval (presets 2/5/10/15/30 min + custom integer minutes; default 5)
      - Optional 3-second Pre-Autosave Warning HUD countdown so the player can release movement/combat keys
      - Live countdown & state indicator (Idle, Warning, Waiting for Safe State, Saving, Skipped - Busy, Disabled)
      - Dedicated Rotating Autosave Pool (default cap 15; never touches Manual/Favorites/Locked)
      - Automatic fallback from Silent DLL Hook -> Safe Mode if hook signature verification fails
    """

    def __init__(
        self,
        manager: SaveManager,
        safe_trigger: IAutosaveTrigger,
        hook_trigger: Optional[IAutosaveTrigger] = None,
        vise_trigger: Optional[IAutosaveTrigger] = None,
        on_notify: Optional[Callable[[AutosaveEvent], None]] = None,
        on_state_change: Optional[Callable[[], None]] = None,
        on_archived: Optional[Callable[[SaveRecord], None]] = None,
        on_warning_tick: Optional[Callable[[int], None]] = None,
        tick_seconds: float = 0.25,
    ):
        self.manager = manager
        self.safe_trigger = safe_trigger
        self.hook_trigger = hook_trigger
        self.vise_trigger = vise_trigger
        self._on_notify = on_notify
        self._on_state_change = on_state_change
        self._on_archived = on_archived
        self._on_warning_tick = on_warning_tick
        self._tick_seconds = tick_seconds

        self._lock = threading.RLock()
        self._stop_event = threading.Event()
        self._thread: Optional[threading.Thread] = None

        self._enabled: bool = bool(manager.config.autosave_enabled)
        self._interval_minutes: int = max(1, int(manager.config.autosave_interval_minutes or 5))
        self._warning_enabled: bool = bool(manager.config.autosave_warning_enabled)
        self._warning_seconds: int = max(1, min(10, int(manager.config.autosave_warning_seconds or 3)))
        self._last_warn_displayed: int = 0

        self._state: AutosaveState = AutosaveState.IDLE if self._enabled else AutosaveState.DISABLED
        self._seconds_remaining: float = float(self._interval_minutes * 60)
        self._last_autosave_at: Optional[str] = None
        self._last_message: str = "Autosave disabled" if not self._enabled else "Waiting for timer"
        self._fallback_reason: str = ""
        self._active_trigger: IAutosaveTrigger = self._resolve_trigger()

    def _resolve_trigger(self) -> IAutosaveTrigger:
        """
        Select the highest-capability 100% silent background backend (NEVER pauses or sends keys):
          1. VISE Silent Native Engine (`MISC::_REQUEST_AUTO_SAVE`) if VISE Luau is installed
          2. Verified C++ DLL Silent Hook if explicitly verified & connected
          3. Silent Background Archiver (zero input, zero pause, works during movement & combat)
        """
        if self.vise_trigger is not None:
            avail, reason = self.vise_trigger.is_available()
            if avail:
                self._fallback_reason = ""
                return self.vise_trigger
            self._fallback_reason = reason

        if self.hook_trigger is not None:
            avail, reason = self.hook_trigger.is_available()
            if avail:
                self._fallback_reason = ""
                return self.hook_trigger
            if not self._fallback_reason:
                self._fallback_reason = reason

        return self.safe_trigger

    def refresh_backend(self) -> IAutosaveTrigger:
        with self._lock:
            self._active_trigger = self._resolve_trigger()
            self._emit_state()
            return self._active_trigger

    @property
    def enabled(self) -> bool:
        with self._lock:
            return self._enabled

    @property
    def interval_minutes(self) -> int:
        with self._lock:
            return self._interval_minutes

    @property
    def warning_enabled(self) -> bool:
        with self._lock:
            return self._warning_enabled

    @property
    def warning_seconds(self) -> int:
        with self._lock:
            return self._warning_seconds

    @property
    def state(self) -> AutosaveState:
        with self._lock:
            return self._state

    @property
    def seconds_remaining(self) -> int:
        with self._lock:
            return max(0, int(math.ceil(self._seconds_remaining)))

    @property
    def last_autosave_at(self) -> Optional[str]:
        with self._lock:
            return self._last_autosave_at

    @property
    def last_message(self) -> str:
        with self._lock:
            return self._last_message

    @property
    def active_backend_id(self) -> str:
        with self._lock:
            return self._active_trigger.backend_id

    @property
    def active_backend_name(self) -> str:
        with self._lock:
            return self._active_trigger.display_name

    @property
    def fallback_reason(self) -> str:
        with self._lock:
            return self._fallback_reason

    def formatted_countdown(self) -> str:
        if not self.enabled:
            return "--:--"
        secs = self.seconds_remaining
        mins, rem = divmod(secs, 60)
        return f"{mins:02d}:{rem:02d}"

    def set_enabled(self, enabled: bool) -> None:
        with self._lock:
            self._enabled = bool(enabled)
            self._last_warn_displayed = 0
            self.manager.config.autosave_enabled = self._enabled
            self.manager.save_config()
            if self._enabled:
                self._active_trigger = self._resolve_trigger()
                self._state = AutosaveState.IDLE
                self._seconds_remaining = float(self._interval_minutes * 60)
                self._last_message = f"Armed ({self._interval_minutes} min, {self._active_trigger.display_name})"
            else:
                self._state = AutosaveState.DISABLED
                self._last_message = "Autosave disabled"
        self._emit_warning(0)
        self._emit_state()
        logger.info("Autosave toggled: enabled=%s", self._enabled)

    def toggle(self) -> bool:
        new_val = not self.enabled
        self.set_enabled(new_val)
        return new_val

    def set_interval_minutes(self, minutes: int) -> None:
        clamped = max(1, min(240, int(minutes)))
        with self._lock:
            self._interval_minutes = clamped
            self._last_warn_displayed = 0
            self.manager.config.autosave_interval_minutes = clamped
            self.manager.save_config()
            self._seconds_remaining = float(clamped * 60)
            if self._enabled:
                self._last_message = f"Interval updated to {clamped} min"
        self._emit_warning(0)
        self._emit_state()

    def set_warning_options(self, enabled: bool, seconds: int = 3) -> None:
        clamped = max(1, min(10, int(seconds)))
        with self._lock:
            self._warning_enabled = bool(enabled)
            self._warning_seconds = clamped
            self.manager.config.autosave_warning_enabled = self._warning_enabled
            self.manager.config.autosave_warning_seconds = clamped
            self.manager.save_config()
            if not self._warning_enabled:
                self._last_warn_displayed = 0
        if not self._warning_enabled:
            self._emit_warning(0)
        self._emit_state()

    def set_pool_limit(self, limit: int) -> None:
        clamped = max(1, min(100, int(limit)))
        with self._lock:
            self.manager.config.autosave_pool_limit = clamped
            self.manager.save_config()
            self.manager.enforce_autosave_pool_cap(clamped)
        self._emit_state()

    def start(self) -> None:
        if self._thread and self._thread.is_alive():
            return
        self._stop_event.clear()
        self._thread = threading.Thread(target=self._run_loop, name="AutosaveEngine", daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._stop_event.set()
        if self._thread and self._thread.is_alive():
            self._thread.join(timeout=3.0)
        self._thread = None

    def _emit_state(self) -> None:
        if self._on_state_change:
            try:
                self._on_state_change()
            except Exception:
                pass

    def _emit_warning(self, seconds_left: int) -> None:
        if self._on_warning_tick:
            try:
                self._on_warning_tick(seconds_left)
            except Exception:
                pass

    def _notify(self, level: str, title: str, message: str) -> None:
        if self.manager.config.autosave_sound:
            sound_kind = "success" if level == "success" else ("warn" if level in ("warn", "error") else "skip")
            play_sound(sound_kind)
        if not self.manager.config.autosave_notifications:
            return
        ev = AutosaveEvent(
            level=level,
            title=title,
            message=message,
            timestamp=datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        )
        if self._on_notify:
            try:
                self._on_notify(ev)
            except Exception:
                logger.exception("Notification callback failed")

    def _snapshot_live_signatures(self) -> dict[str, tuple[str, tuple[int, int]]]:
        root = self.manager.active_save_root
        if not root or not root.exists():
            return {}
        items = scan_live_saves(root, self.manager.config.auto_archive_profile_containers)
        return {it.slot_id: (it.container_version, it.signature) for it in items}

    def trigger_once_now(self, *, archive_latest_on_success: bool = True) -> TriggerResult:
        """Execute a single timed autosave cycle immediately."""
        self._emit_warning(0)
        with self._lock:
            self._last_warn_displayed = 0
            self._active_trigger = self._resolve_trigger()
            trigger = self._active_trigger
            self._state = AutosaveState.WAITING_SAFE
            self._last_message = "Checking safe game state..."
        self._emit_state()

        can_go, reason = trigger.can_trigger_now()
        if not can_go:
            with self._lock:
                self._state = AutosaveState.SKIPPED_BUSY
                self._last_message = f"Skipped: {reason}"
                self._seconds_remaining = float(self._interval_minutes * 60)
            self._emit_state()
            self._notify("info", "Autosave Skipped", reason)
            return TriggerResult(
                success=False,
                skipped_busy=True,
                message=reason,
                backend_name=trigger.display_name,
            )

        before_sigs = self._snapshot_live_signatures()

        def wait_for_disk_change(timeout_sec: float) -> bool:
            deadline = time.monotonic() + timeout_sec
            while time.monotonic() < deadline:
                after_sigs = self._snapshot_live_signatures()
                if after_sigs != before_sigs and after_sigs:
                    return True
                time.sleep(0.25)
            return False

        with self._lock:
            self._state = AutosaveState.SAVING
            self._last_message = f"Saving via {trigger.display_name}..."
        self._emit_state()

        res = trigger.trigger_save(
            dedicated_slot_index=self.manager.config.autosave_target_slot_index,
            wait_for_disk_change_fn=wait_for_disk_change if before_sigs else None,
        )

        if res.success:
            archived_rec: Optional[SaveRecord] = None
            if archive_latest_on_success:
                archived_rec = self._archive_changed_autosave(before_sigs)
            now_iso = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
            with self._lock:
                self._last_autosave_at = now_iso
                self._state = AutosaveState.IDLE if self._enabled else AutosaveState.DISABLED
                self._seconds_remaining = float(self._interval_minutes * 60)
                self._last_message = (
                    f"Archived {archived_rec.slot_label} ({archived_rec.custom_name})"
                    if archived_rec
                    else res.message
                )
            self._emit_state()
            self._notify("success", "Timed Autosave Complete", self._last_message)
            if archived_rec and self._on_archived:
                try:
                    self._on_archived(archived_rec)
                except Exception:
                    pass
        else:
            with self._lock:
                self._state = AutosaveState.SKIPPED_BUSY if res.skipped_busy else AutosaveState.IDLE
                self._last_message = res.message or "Autosave skipped"
                self._seconds_remaining = float(self._interval_minutes * 60)
            self._emit_state()
            level = "info" if res.skipped_busy else "warn"
            self._notify(level, "Autosave Skipped" if res.skipped_busy else "Autosave Warning", self._last_message)

        return res

    def _archive_changed_autosave(self, before_sigs: dict) -> Optional[SaveRecord]:
        root = self.manager.active_save_root
        if not root or not root.exists():
            return None
        items = scan_live_saves(root, self.manager.config.auto_archive_profile_containers)
        if not items:
            return None

        changed = [
            it for it in items
            if before_sigs.get(it.slot_id) != (it.container_version, it.signature)
        ]
        target = changed[0] if changed else sorted(items, key=lambda x: x.signature[1], reverse=True)[0]
        ts_label = datetime.now().strftime("%H:%M:%S")
        try:
            rec, _ = self.manager.archive_live_save(
                target,
                category=SaveCategory.AUTOSAVE.value,
                custom_name=f"Timed Autosave ({ts_label})",
                notes=f"Captured by Timed Autosave ({self.active_backend_name})",
                allow_duplicate=True,
            )
            return rec
        except Exception as exc:
            logger.exception("Failed archiving timed autosave")
            self._notify("error", "Autosave Checksum Warning", str(exc))
            return None

    def tick(self, elapsed_seconds: float) -> Optional[TriggerResult]:
        """Advance countdown by `elapsed_seconds`, firing pre-save warning ticks before saving."""
        should_fire = False
        warn_to_emit: Optional[int] = None
        should_beep = False

        with self._lock:
            if not self._enabled:
                self._state = AutosaveState.DISABLED
                return None
            if self._state == AutosaveState.SAVING:
                return None

            self._seconds_remaining -= elapsed_seconds
            if self._seconds_remaining <= 0:
                should_fire = True
            else:
                if self._warning_enabled and self._seconds_remaining <= float(self._warning_seconds):
                    sec_left = max(1, int(math.ceil(self._seconds_remaining)))
                    self._state = AutosaveState.WARNING
                    self._last_message = f"Silent background autosave in {sec_left}s (keep playing)"
                    if sec_left != self._last_warn_displayed:
                        self._last_warn_displayed = sec_left
                        warn_to_emit = sec_left
                        should_beep = bool(self.manager.config.autosave_sound)
                elif self._state == AutosaveState.SKIPPED_BUSY and self._seconds_remaining < (
                    self._interval_minutes * 60 - 5
                ):
                    self._state = AutosaveState.IDLE

        if should_fire:
            return self.trigger_once_now()

        if warn_to_emit is not None:
            if should_beep:
                play_sound("skip")
            self._emit_warning(warn_to_emit)

        self._emit_state()
        return None

    def _run_loop(self) -> None:
        last_t = time.monotonic()
        while not self._stop_event.is_set():
            self._stop_event.wait(self._tick_seconds)
            if self._stop_event.is_set():
                break
            now = time.monotonic()
            dt = now - last_t
            last_t = now
            try:
                self.tick(dt)
            except Exception:
                logger.exception("AutosaveEngine loop error")
