"""Unit tests for V3.0.0 QoL Suite: Undo Last Swap, Timeline, Dedup, Full Backup, Verify All, Batch Ops."""
from __future__ import annotations

import shutil
import tempfile
import unittest
import zipfile
from pathlib import Path

from core.manager import SaveManager
from core.models import AppConfig, SaveCategory
from parser.generic_parser import create_default_parser
from tests.mock_saves import create_mock_vodka_container


class TestV3QoLSuite(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.live = self.root / "live"
        self.app = self.root / "app"
        self.live.mkdir()
        self.app.mkdir()
        self.parser = create_default_parser()
        cfg = AppConfig(active_save_root=str(self.live), auto_tag_milestones=True)
        self.mgr = SaveManager(
            base_dir=self.app,
            config=cfg,
            parser_fn=lambda p, st: self.parser.parse(p, st).to_manager_dict(),
        )

    def tearDown(self) -> None:
        self.mgr.close()
        self._tmp.cleanup()

    def test_undo_last_swap_restores_previous_live_state(self) -> None:
        v1 = create_mock_vodka_container(
            self.live, slot_id="SARC0000", version=1, title="Feng Shui", completion_pct=10.89, unix_ts=1797680000
        )
        old_bytes = (v1 / "0").read_bytes()
        rec_old = self.mgr.sync_all_live_saves()[0]
        self.assertIn("Milestone", rec_old.tags)

        shutil.rmtree(v1)
        v2 = create_mock_vodka_container(
            self.live, slot_id="SARC0000", version=2, title="Buck Me", completion_pct=13.86, unix_ts=1797700957
        )
        cur_bytes = (v2 / "0").read_bytes()

        # Load older save -> auto-creates Pre-Swap Backup and enables Undo Last Swap
        self.mgr.load_save_atomic(rec_old.id, backup_live_first=True)
        undo_rec = self.mgr.get_last_undo_record()
        self.assertIsNotNone(undo_rec)
        self.assertEqual(undo_rec.category, SaveCategory.PRE_SWAP.value)

        # Undo Last Swap -> restores cur_bytes back to live slot!
        restored_dir, _ = self.mgr.undo_last_swap()
        self.assertEqual((restored_dir / "0").read_bytes(), cur_bytes)
        self.assertNotEqual((restored_dir / "0").read_bytes(), old_bytes)

    def test_story_timeline_and_auto_milestone_tagging(self) -> None:
        v1 = create_mock_vodka_container(
            self.live,
            slot_id="SARC0000",
            version=1,
            title="Feng Shui",
            completion_pct=10.89,
            unix_ts=1797680000,
            decrypted_meta={"money": 5000, "playtime_seconds": 3600, "in_game_location": "Leonida Keys"},
        )
        r1 = self.mgr.sync_all_live_saves()[0]
        self.assertIn("Milestone", r1.tags)

        shutil.rmtree(v1)
        create_mock_vodka_container(
            self.live,
            slot_id="SARC0000",
            version=2,
            title="Buck Me",
            completion_pct=13.86,
            unix_ts=1797700957,
            decrypted_meta={"money": 10020, "playtime_seconds": 7200, "in_game_location": "Vice City"},
        )
        r2 = self.mgr.sync_all_live_saves()[0]
        self.assertIn("Milestone", r2.tags)

        tl = self.mgr.get_story_timeline()
        self.assertEqual(len(tl), 2)
        self.assertEqual(tl[0]["mission"], "Buck Me")
        self.assertAlmostEqual(tl[0]["completion_delta"], 2.97, places=2)
        self.assertEqual(tl[0]["money_delta"], 5020)

    def test_verify_all_deduplicate_batch_ops_full_backup_and_live_inspector(self) -> None:
        create_mock_vodka_container(
            self.live,
            slot_id="SARC0000",
            version=5,
            title="Buck Me",
            completion_pct=13.86,
            decrypted_meta={"money": 10020, "playtime_seconds": 9000, "in_game_location": "Leonida Keys"},
        )
        r1 = self.mgr.snapshot_now(custom_name="Snap 1")[0]
        r2 = self.mgr.snapshot_now(custom_name="Snap 2 (Dup)")[0]
        r3 = self.mgr.snapshot_now(custom_name="Snap 3 (Fav Dup)")[0]
        self.mgr.set_favorite(r3.id, True)

        # Live inspector detects active slot as already archived
        live_info = self.mgr.inspect_live_slots()
        self.assertEqual(len(live_info), 1)
        self.assertTrue(live_info[0]["is_archived"])
        self.assertEqual(live_info[0]["money"], 10020)

        # Verify all archives
        verified, failures = self.mgr.verify_all_archives()
        self.assertEqual(verified, 3)
        self.assertEqual(len(failures), 0)

        # Batch tag & batch delete (r3 is favorite -> skipped safely)
        self.assertEqual(self.mgr.batch_add_tag([r1.id, r2.id], "Free Roam"), 2)
        self.assertIn("Free Roam", self.mgr.db.get(r1.id).tags)

        # Deduplicate: keeps newest (r3) + skips protected; moves older unlocked duplicates to Restore Bin
        moved, reclaimed = self.mgr.deduplicate_unlocked_archives()
        self.assertGreaterEqual(moved, 1)
        self.assertGreater(reclaimed, 0)
        self.assertFalse(self.mgr.db.get(r3.id).is_deleted)

        # Full Library Backup .zip
        full_zip = self.root / "full_backup.zip"
        out, count = self.mgr.export_full_library_zip(full_zip)
        self.assertTrue(out.is_file())
        self.assertGreaterEqual(count, 1)
        with zipfile.ZipFile(out, "r") as zf:
            self.assertIn("library_manifest.json", zf.namelist())

        # Refresh parsed metadata runs cleanly
        self.mgr.refresh_all_parsed_metadata()


if __name__ == "__main__":
    unittest.main()
