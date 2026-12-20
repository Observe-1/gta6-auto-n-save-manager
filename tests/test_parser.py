"""Unit tests for Phase 2 Read-Only Save Info Parser and Compare/Diff engine."""
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from core.manager import SaveManager
from core.models import AppConfig
from parser.diff import compare_saves
from parser.generic_parser import create_default_parser
from parser.interface import UNAVAILABLE_LABEL
from tests.mock_saves import create_mock_vodka_container


class TestSaveParserAndDiff(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.parser = create_default_parser()

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def test_parse_asav_encrypted_graceful_fallback(self) -> None:
        vdir = create_mock_vodka_container(
            self.root,
            slot_id="SARC0000",
            version=7,
            title="Buck Me",
            completion_pct=13.86,
            unix_ts=1797700957,
            is_autosave=False,
            slot_index=0,
        )
        snap = self.parser.parse(vdir, "vodka_container")
        self.assertEqual(snap.mission_name, "Buck Me")
        self.assertEqual(snap.chapter_or_mission, "Buck Me")
        self.assertAlmostEqual(snap.completion_pct, 13.86, places=2)
        self.assertFalse(snap.is_autosave)
        self.assertEqual(snap.slot_index, 0)
        self.assertTrue(snap.is_encrypted_payload)
        # Encrypted fields degrade gracefully to Unavailable
        self.assertEqual(snap.format_money(), UNAVAILABLE_LABEL)
        self.assertEqual(snap.format_playtime(), UNAVAILABLE_LABEL)
        self.assertEqual(snap.format_garage(), UNAVAILABLE_LABEL)

    def test_parse_decrypted_extended_gameplay_and_diff(self) -> None:
        live = self.root / "live"
        app = self.root / "app"
        live.mkdir()
        app.mkdir()
        mgr = SaveManager(
            base_dir=app,
            config=AppConfig(active_save_root=str(live)),
            parser_fn=lambda p, st: self.parser.parse(p, st).to_manager_dict(),
        )
        try:
            create_mock_vodka_container(
                live,
                slot_id="SARC0000",
                version=5,
                title="Feng Shui",
                completion_pct=10.89,
                unix_ts=1797680000,
                decrypted_meta={
                    "money": 12500,
                    "playtime_seconds": 7200,
                    "in_game_location": "Vice Beach Motel",
                    "wanted_status": "Clear (0 Stars)",
                    "garage_vehicles": ["Banshee GTS"],
                    "outfit_loadout": "Vice Casual / 9mm Pistol",
                },
            )
            rec_a = mgr.sync_all_live_saves()[0]

            create_mock_vodka_container(
                live,
                slot_id="SARC0001",
                slot_hash="aabbccdd11223344",
                version=7,
                title="Buck Me",
                completion_pct=13.86,
                unix_ts=1797700957,
                slot_index=1,
                decrypted_meta={
                    "money": 48900,
                    "playtime_seconds": 14400,
                    "in_game_location": "Leonida Keys Safehouse",
                    "wanted_status": "Clear (0 Stars)",
                    "garage_vehicles": ["Banshee GTS", "Cheetah Classic"],
                    "outfit_loadout": "Tactical Vest / Carbine Rifle",
                },
            )
            rec_b = mgr.sync_all_live_saves()[0]

            info_a = self.parser.parse(mgr.get_archive_path(rec_a), rec_a.source_type)
            info_b = self.parser.parse(mgr.get_archive_path(rec_b), rec_b.source_type)

            self.assertEqual(info_b.money, 48900)
            self.assertEqual(info_b.format_playtime(), "4h 00m 00s")
            self.assertIn("Cheetah Classic", info_b.garage_vehicles)

            diff = compare_saves(rec_a, info_a, rec_b, info_b)
            self.assertFalse(diff.identical_bytes)
            by_field = {r.field_name: r for r in diff.rows}
            self.assertEqual(by_field["Completion %"].delta, "+2.97%")
            self.assertEqual(by_field["Money / Cash"].delta, "+$36,400")
            self.assertEqual(by_field["Playtime"].delta, "+2h 0m 0s")
            self.assertEqual(by_field["Chapter / Last Mission"].delta, "New Mission")
        finally:
            mgr.close()

    def test_unknown_future_binary_format_never_crashes(self) -> None:
        weird = self.root / "future_v9.sav"
        weird.write_bytes(b"FUTURE_FORMAT_9999" + b"\x00\xFF" * 32)
        snap = self.parser.parse(weird, "flat_file")
        self.assertIsNone(snap.completion_pct)
        self.assertEqual(snap.format_money(), UNAVAILABLE_LABEL)
        self.assertTrue(len(snap.parse_warnings) > 0)

    def test_real_vodka_readonly_safety_backup_parses_cleanly(self) -> None:
        """Read-only verification against a local VODKA v0.8.1 safety backup (if present)."""
        import os
        env_dir = os.environ.get("GTA6_SAFETY_BACKUP_DIR", "").strip()
        if env_dir:
            backup_parent = Path(env_dir)
        else:
            parents = Path(__file__).resolve().parents
            backup_parent = (parents[3] / "GTA6_Backup") if len(parents) > 3 else Path("__none__")
        backups = sorted(backup_parent.glob("GTA6_LiveSaves_ReadOnlyBackup_*")) if backup_parent.is_dir() else []
        if not backups:
            self.skipTest("No safety backup directory found")
        prof = backups[-1] / "saves" / "0009000000000001" / "00000000-0000-0000-0000-00007952987a"
        sarc0 = prof / "SARC0000~f3a9b4e1a0576c96" / "v7"
        sarc15 = prof / "SARC0015~f3ad35e1a05a7da0" / "v177"
        if not sarc0.is_dir():
            self.skipTest("Expected SARC0000 container not in backup")

        snap0 = self.parser.parse(sarc0, "vodka_container")
        self.assertEqual(snap0.mission_name, "Buck Me")
        self.assertAlmostEqual(snap0.completion_pct, 13.86, places=2)
        self.assertFalse(snap0.is_autosave)
        self.assertEqual(snap0.asav_version, 2)
        self.assertFalse(snap0.is_encrypted_payload)
        # V2 full read-only AES-256-CTR + LZ4 + JSAV v3 decode assertions!
        self.assertEqual(snap0.money, 10020)
        self.assertGreater(snap0.playtime_seconds, 20000)
        self.assertIn("Leonida Keys", snap0.in_game_location)
        self.assertIn("Airboat 09", snap0.garage_vehicles)
        self.assertIn("Montagne", snap0.garage_vehicles)
        self.assertIn("HP 240", snap0.wanted_status)
        self.assertIn("Jason:", snap0.outfit_loadout)

        snap15 = self.parser.parse(sarc15, "vodka_container")
        self.assertEqual(snap15.mission_name, "(Autosave) Buck Me")
        self.assertEqual(snap15.chapter_or_mission, "Buck Me")
        self.assertTrue(snap15.is_autosave)
        self.assertEqual(snap15.slot_index, 15)
        self.assertIsNotNone(snap15.money)
        self.assertIsNotNone(snap15.playtime_seconds)


if __name__ == "__main__":
    unittest.main()
