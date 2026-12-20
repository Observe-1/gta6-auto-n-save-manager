"""Unit tests for Phase 3 Timed Autosave Engine & Safe Mode Trigger."""
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path
from typing import List

from autosave.engine import AutosaveEvent, TimedAutosaveEngine
from autosave.safe_mode_trigger import MenuAutomationTrigger
from autosave.trigger import AutosaveState, IAutosaveTrigger, TriggerResult
from core.manager import SaveManager
from core.models import AppConfig, SaveCategory
from tests.mock_saves import create_mock_vodka_container


class _MockUnavailableHook(IAutosaveTrigger):
    @property
    def backend_id(self) -> str:
        return "silent_hook"

    @property
    def display_name(self) -> str:
        return "Mock Silent Hook"

    def is_available(self) -> tuple[bool, str]:
        return False, "Offsets unverified"

    def can_trigger_now(self) -> tuple[bool, str]:
        return False, "Offsets unverified"

    def trigger_save(self, *, dedicated_slot_index: int = 14, wait_for_disk_change_fn=None) -> TriggerResult:
        return TriggerResult(success=False, skipped_busy=True, message="Unavailable")


class TestTimedAutosave(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.live = self.root / "live"
        self.app = self.root / "app"
        self.live.mkdir()
        self.app.mkdir()
        create_mock_vodka_container(
            self.live, slot_id="SARC0015", version=1, title="(Autosave) Buck Me", is_autosave=True, slot_index=15
        )
        cfg = AppConfig(
            active_save_root=str(self.live),
            autosave_enabled=False,
            autosave_interval_minutes=5,
            autosave_pool_limit=2,
            autosave_backend="silent_hook",  # Should auto-fallback to Safe Mode!
            autosave_sound=False,
        )
        self.mgr = SaveManager(base_dir=self.app, config=cfg)

    def tearDown(self) -> None:
        self.mgr.close()
        self._tmp.cleanup()

    def test_safe_mode_skips_when_unfocused_or_busy(self) -> None:
        sent_keys: List[int] = []
        trig_unfocused = MenuAutomationTrigger(
            focus_check_fn=lambda: (False, "vodka.exe not focused"),
            busy_input_fn=lambda: False,
            send_key_fn=sent_keys.append,
            step_delay=0.0,
            menu_open_delay=0.0,
            save_settle_timeout=0.0,
        )
        res = trig_unfocused.trigger_save()
        self.assertFalse(res.success)
        self.assertTrue(res.skipped_busy)
        self.assertEqual(len(sent_keys), 0)

        trig_busy = MenuAutomationTrigger(
            focus_check_fn=lambda: (True, "vodka.exe focused"),
            busy_input_fn=lambda: True,
            send_key_fn=sent_keys.append,
            step_delay=0.0,
            menu_open_delay=0.0,
            save_settle_timeout=0.0,
        )
        res2 = trig_busy.trigger_save()
        self.assertFalse(res2.success)
        self.assertTrue(res2.skipped_busy)
        self.assertEqual(len(sent_keys), 0)

    def test_engine_fallback_countdown_and_rotating_pool(self) -> None:
        events: List[AutosaveEvent] = []
        sent_keys: List[int] = []
        ver_counter = {"v": 2}

        def simulate_game_disk_write(vk: int) -> None:
            sent_keys.append(vk)

        safe_trig = MenuAutomationTrigger(
            focus_check_fn=lambda: (True, "vodka.exe focused"),
            busy_input_fn=lambda: False,
            send_key_fn=simulate_game_disk_write,
            step_delay=0.0,
            menu_open_delay=0.0,
            save_settle_timeout=0.05,
        )

        # Override trigger_save slightly to simulate a new container version landing on disk
        orig_trigger = safe_trig.trigger_save

        def trigger_with_disk_write(*, dedicated_slot_index=14, wait_for_disk_change_fn=None):
            create_mock_vodka_container(
                self.live,
                slot_id="SARC0015",
                version=ver_counter["v"],
                title=f"(Autosave) Tick {ver_counter['v']}",
                is_autosave=True,
                slot_index=15,
            )
            ver_counter["v"] += 1
            return orig_trigger(
                dedicated_slot_index=dedicated_slot_index,
                wait_for_disk_change_fn=wait_for_disk_change_fn,
            )

        safe_trig.trigger_save = trigger_with_disk_write  # type: ignore[method-assign]

        eng = TimedAutosaveEngine(
            manager=self.mgr,
            safe_trigger=safe_trig,
            hook_trigger=_MockUnavailableHook(),
            on_notify=events.append,
        )

        # Requested silent_hook -> automatically fell back to safe_mode
        self.assertEqual(eng.active_backend_id, "safe_mode")
        self.assertEqual(eng.state, AutosaveState.DISABLED)

        eng.set_enabled(True)
        eng.set_interval_minutes(2)
        self.assertEqual(eng.state, AutosaveState.IDLE)
        self.assertEqual(eng.seconds_remaining, 120)

        # Tick 3 full intervals -> creates 3 rotating autosaves, pool cap 2 evicts oldest!
        for _ in range(3):
            res = eng.tick(121.0)
            self.assertIsNotNone(res)
            self.assertTrue(res.success)

        remaining = self.mgr.db.list_evictable_autosaves(SaveCategory.AUTOSAVE.value)
        self.assertEqual(len(remaining), 2)
        self.assertTrue(any(e.level == "success" for e in events))
        self.assertIsNotNone(eng.last_autosave_at)

    def test_three_second_pre_autosave_warning_countdown(self) -> None:
        warns: List[int] = []
        safe_trig = MenuAutomationTrigger(
            focus_check_fn=lambda: (False, "not focused"),
            busy_input_fn=lambda: False,
            send_key_fn=lambda _vk: None,
            step_delay=0.0,
            menu_open_delay=0.0,
            save_settle_timeout=0.0,
        )
        eng = TimedAutosaveEngine(
            manager=self.mgr,
            safe_trigger=safe_trig,
            on_warning_tick=warns.append,
        )
        eng.set_enabled(True)
        eng.set_interval_minutes(1)  # 60s
        eng.set_warning_options(True, 3)

        # Advance to 3s, 2s, 1s remaining -> should fire 3, 2, 1 warnings & WARNING state
        eng.tick(57.2)  # 2.8s remaining -> ceil = 3
        self.assertEqual(eng.state, AutosaveState.WARNING)
        eng.tick(1.0)   # 1.8s remaining -> ceil = 2
        eng.tick(1.0)   # 0.8s remaining -> ceil = 1
        self.assertEqual([w for w in warns if w > 0], [3, 2, 1])

        # Disable warning option -> clears warning banner cleanly (emits 0)
        eng.set_warning_options(False, 3)
        self.assertEqual(warns[-1], 0)


if __name__ == "__main__":
    unittest.main()
