"""Unit tests for V2.1 100% Silent Background Timed Autosave Engine & VISE Native Trigger."""
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path
from typing import List

from autosave.engine import AutosaveEvent, TimedAutosaveEngine
from autosave.silent_triggers import SilentBackgroundArchiverTrigger, ViseSilentNativeTrigger
from autosave.trigger import AutosaveState
from core.manager import SaveManager
from core.models import AppConfig, SaveCategory
from tests.mock_saves import create_mock_vodka_container


class TestSilentTimedAutosave(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.live = self.root / "live"
        self.app = self.root / "app"
        self.vodka = self.root / "mock_vodka"
        self.live.mkdir()
        self.app.mkdir()
        self.vodka.mkdir()
        create_mock_vodka_container(
            self.live, slot_id="SARC0015", version=1, title="(Autosave) Buck Me", is_autosave=True, slot_index=15
        )
        cfg = AppConfig(
            active_save_root=str(self.live),
            autosave_enabled=False,
            autosave_interval_minutes=5,
            autosave_pool_limit=2,
            autosave_backend="silent_background",
            autosave_sound=False,
            autosave_warning_enabled=False,
        )
        self.mgr = SaveManager(base_dir=self.app, config=cfg)

    def tearDown(self) -> None:
        self.mgr.close()
        self._tmp.cleanup()

    def test_silent_background_never_pauses_never_blocks_and_evicts_rotating_pool(self) -> None:
        events: List[AutosaveEvent] = []
        silent_trig = SilentBackgroundArchiverTrigger(require_game_running=False)
        vise_trig = ViseSilentNativeTrigger(self.vodka)  # Not installed in mock_vodka -> falls back to silent_background

        eng = TimedAutosaveEngine(
            manager=self.mgr,
            safe_trigger=silent_trig,
            vise_trigger=vise_trig,
            on_notify=events.append,
        )

        self.assertEqual(eng.active_backend_id, "silent_background")
        self.assertEqual(eng.state, AutosaveState.DISABLED)

        eng.set_enabled(True)
        eng.set_interval_minutes(2)
        self.assertEqual(eng.state, AutosaveState.IDLE)
        self.assertEqual(eng.seconds_remaining, 120)

        # Tick 3 full intervals -> succeeds every time in background (even while moving/in combat)
        # and enforces rotating pool cap of 2 without touching Favorites/Manual!
        for _ in range(3):
            res = eng.tick(121.0)
            self.assertIsNotNone(res)
            self.assertTrue(res.success)
            self.assertFalse(res.skipped_busy)

        remaining = self.mgr.db.list_evictable_autosaves(SaveCategory.AUTOSAVE.value)
        self.assertEqual(len(remaining), 2)
        self.assertTrue(any(e.level == "success" for e in events))
        self.assertIsNotNone(eng.last_autosave_at)

    def test_vise_silent_native_trigger_selected_when_luau_present(self) -> None:
        # Simulate VISE installation (plugins/vise-luau.asi + scripts/gta6_save_manager_autosave.luau)
        (self.vodka / "plugins").mkdir(parents=True)
        (self.vodka / "plugins" / "vise-luau.asi").write_bytes(b"MZ")
        (self.vodka / "scripts").mkdir(parents=True)
        (self.vodka / "scripts" / "gta6_save_manager_autosave.luau").write_text("-- mock", encoding="utf-8")

        vise_trig = ViseSilentNativeTrigger(self.vodka)
        avail, _ = vise_trig.is_available()
        self.assertTrue(avail)

        # Writing hot-reload config updates scripts/lib/save_mgr_cfg.luau atomically
        vise_trig.write_luau_config(enabled=True, interval_minutes=5, trigger_now=True)
        cfg_file = self.vodka / "scripts" / "lib" / "save_mgr_cfg.luau"
        self.assertTrue(cfg_file.is_file())
        txt = cfg_file.read_text(encoding="utf-8")
        self.assertIn("enabled = true", txt)
        self.assertIn("request_nonce =", txt)

        eng = TimedAutosaveEngine(
            manager=self.mgr,
            safe_trigger=SilentBackgroundArchiverTrigger(require_game_running=False),
            vise_trigger=vise_trig,
        )
        self.assertEqual(eng.active_backend_id, "vise_silent_native")

    def test_optional_three_second_countdown_hud_notice(self) -> None:
        warns: List[int] = []
        eng = TimedAutosaveEngine(
            manager=self.mgr,
            safe_trigger=SilentBackgroundArchiverTrigger(require_game_running=False),
            on_warning_tick=warns.append,
        )
        eng.set_enabled(True)
        eng.set_interval_minutes(1)
        eng.set_warning_options(True, 3)

        eng.tick(57.2)  # 2.8s -> 3
        self.assertEqual(eng.state, AutosaveState.WARNING)
        eng.tick(1.0)   # 1.8s -> 2
        eng.tick(1.0)   # 0.8s -> 1
        self.assertEqual([w for w in warns if w > 0], [3, 2, 1])

        eng.set_warning_options(False, 3)
        self.assertEqual(warns[-1], 0)


if __name__ == "__main__":
    unittest.main()
