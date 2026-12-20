"""Phase 3 Safe Mode autosave backend (MenuAutomationTrigger).

Runs an external pause-menu save sequence ONLY when vodka.exe is focused and
the user is not actively holding movement/combat keys:
  Pause (Esc) -> Game tab -> Save Game -> Dedicated Auto Slot -> Confirm -> Resume (Esc)

If the game loses focus mid-sequence or saving is locked (e.g. mid-mission),
it aborts cleanly, resumes safely, and reports Skipped - Busy.
"""
from __future__ import annotations

import logging
import time
from typing import Callable, Optional

from autosave.trigger import IAutosaveTrigger, TriggerResult
from autosave.win32_input import (
    VK_DOWN,
    VK_ESCAPE,
    VK_RETURN,
    VK_RIGHT,
    is_game_focused,
    is_player_actively_pressing_combat_or_movement,
    send_key_tap,
)

logger = logging.getLogger("gta6_save_manager.safe_mode")


class MenuAutomationTrigger(IAutosaveTrigger):
    """Default Safe Mode backend using focus-verified pause-menu automation."""

    def __init__(
        self,
        *,
        focus_check_fn: Callable[[], tuple[bool, str]] = is_game_focused,
        busy_input_fn: Callable[[], bool] = is_player_actively_pressing_combat_or_movement,
        send_key_fn: Callable[[int], None] = send_key_tap,
        step_delay: float = 0.28,
        menu_open_delay: float = 0.65,
        save_settle_timeout: float = 4.0,
        game_tab_steps: int = 3,
    ):
        self._focus_check = focus_check_fn
        self._busy_input = busy_input_fn
        self._send_key = send_key_fn
        self._step_delay = step_delay
        self._menu_open_delay = menu_open_delay
        self._save_settle_timeout = save_settle_timeout
        self._game_tab_steps = game_tab_steps

    @property
    def backend_id(self) -> str:
        return "safe_mode"

    @property
    def display_name(self) -> str:
        return "Safe Mode (Pause-Menu Automation)"

    def is_available(self) -> tuple[bool, str]:
        return True, "Safe Mode external automation ready"

    def can_trigger_now(self) -> tuple[bool, str]:
        focused, reason = self._focus_check()
        if not focused:
            return False, reason
        if self._busy_input():
            return False, "Player input active (movement/combat keys held)"
        return True, "vodka.exe focused and input idle"

    def _still_focused(self) -> bool:
        ok, _ = self._focus_check()
        return ok

    def trigger_save(
        self,
        *,
        dedicated_slot_index: int = 14,
        wait_for_disk_change_fn: Optional[Callable[[float], bool]] = None,
    ) -> TriggerResult:
        ok, reason = self.can_trigger_now()
        if not ok:
            return TriggerResult(
                success=False,
                skipped_busy=True,
                message=f"Skipped: {reason}",
                backend_name=self.display_name,
            )

        try:
            # 1. Open Pause Menu
            self._send_key(VK_ESCAPE)
            time.sleep(self._menu_open_delay)
            if not self._still_focused():
                return TriggerResult(
                    success=False,
                    skipped_busy=True,
                    message="Skipped: vodka.exe lost focus after Pause",
                    backend_name=self.display_name,
                )

            # 2. Navigate to Game tab
            for _ in range(self._game_tab_steps):
                self._send_key(VK_RIGHT)
                time.sleep(self._step_delay)

            # 3. Enter Game tab -> Select Save Game
            self._send_key(VK_RETURN)
            time.sleep(self._step_delay * 1.4)
            self._send_key(VK_RETURN)
            time.sleep(self._step_delay * 1.4)

            if not self._still_focused():
                return TriggerResult(
                    success=False,
                    skipped_busy=True,
                    message="Skipped: vodka.exe lost focus in Save menu",
                    backend_name=self.display_name,
                )

            # 4. Move down to dedicated rotating auto slot (clamped 0..14)
            slot_steps = max(0, min(14, int(dedicated_slot_index)))
            slot_delay = min(0.08, self._step_delay)
            for _ in range(slot_steps):
                self._send_key(VK_DOWN)
                if slot_delay > 0:
                    time.sleep(slot_delay)

            # 5. Confirm save + overwrite confirmation prompt
            self._send_key(VK_RETURN)
            time.sleep(self._step_delay * 1.5)
            self._send_key(VK_RETURN)

            # 6. Wait briefly to observe whether a save file was written to disk
            disk_saved = False
            if wait_for_disk_change_fn is not None:
                disk_saved = bool(wait_for_disk_change_fn(self._save_settle_timeout))
            else:
                time.sleep(min(self._save_settle_timeout, 1.0))

            # 7. Resume game cleanly
            if self._still_focused():
                self._send_key(VK_ESCAPE)
                time.sleep(0.20)
                self._send_key(VK_ESCAPE)

            if wait_for_disk_change_fn is not None and not disk_saved:
                return TriggerResult(
                    success=False,
                    skipped_busy=True,
                    message="Save option unavailable or locked (e.g. mid-mission/cutscene); skipped safely.",
                    backend_name=self.display_name,
                    save_detected_on_disk=False,
                )

            return TriggerResult(
                success=True,
                skipped_busy=False,
                message="Safe Mode autosave completed and archived.",
                backend_name=self.display_name,
                save_detected_on_disk=disk_saved,
            )
        except Exception as exc:
            logger.exception("Safe Mode autosave sequence error")
            return TriggerResult(
                success=False,
                skipped_busy=True,
                message=f"Safe Mode sequence aborted safely: {exc}",
                backend_name=self.display_name,
            )
