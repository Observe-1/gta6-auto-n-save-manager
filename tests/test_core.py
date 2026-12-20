"""Unit tests for Phase 1 Core Save Manager (using isolated mock saves ONLY)."""
from __future__ import annotations

import shutil
import tempfile
import time
import unittest
from pathlib import Path

from core.manager import (
    ChecksumMismatchError,
    ProtectedSaveError,
    SaveManager,
)
from core.models import AppConfig, ChecksumStatus, SaveCategory
from core.watcher import SaveDirectoryWatcher, scan_live_saves
from parser.generic_parser import create_default_parser
from tests.mock_saves import create_mock_vodka_container


class TestCoreSaveManager(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.live_saves = self.root / "mock_live_saves"
        self.app_dir = self.root / "save_manager_app"
        self.live_saves.mkdir(parents=True)
        self.app_dir.mkdir(parents=True)

        self.parser = create_default_parser()
        cfg = AppConfig(active_save_root=str(self.live_saves), autosave_pool_limit=3)
        self.mgr = SaveManager(
            base_dir=self.app_dir,
            config=cfg,
            parser_fn=lambda p, st: self.parser.parse(p, st).to_manager_dict(),
        )

    def tearDown(self) -> None:
        self.mgr.close()
        self._tmp.cleanup()

    def test_archive_sha256_and_duplicate_suppression(self) -> None:
        create_mock_vodka_container(self.live_saves, slot_id="SARC0000", version=7, title="Buck Me", completion_pct=13.86)
        added = self.mgr.sync_all_live_saves()
        self.assertEqual(len(added), 1)
        rec = added[0]
        self.assertEqual(rec.slot_label, "#001")
        self.assertEqual(rec.checksum_status, ChecksumStatus.VERIFIED.value)
        self.assertAlmostEqual(rec.completion_pct, 13.86, places=2)
        self.assertEqual(rec.mission_name, "Buck Me")

        # Re-syncing identical live save should not duplicate
        added_again = self.mgr.sync_all_live_saves()
        self.assertEqual(len(added_again), 0)

        # Snapshot Now forces a new archive even if identical
        snaps = self.mgr.snapshot_now(custom_name="Before Heist Choice", notes="Keep safe", tags=["Story", "Heist Choice"])
        self.assertEqual(len(snaps), 1)
        self.assertEqual(snaps[0].slot_label, "#002")
        self.assertEqual(snaps[0].notes, "Keep safe")
        self.assertIn("Story", snaps[0].tags)

    def test_atomic_swap_backs_up_live_first_and_bumps_version(self) -> None:
        # Archive v7 ("Feng Shui", 10.89%)
        v7 = create_mock_vodka_container(
            self.live_saves, slot_id="SARC0000", version=7, title="Feng Shui", completion_pct=10.89, unix_ts=1797680000
        )
        old_bytes = (v7 / "0").read_bytes()
        rec_old = self.mgr.sync_all_live_saves()[0]

        # Simulate game advancing to v8 ("Buck Me", 13.86%)
        shutil.rmtree(v7)
        v8 = create_mock_vodka_container(
            self.live_saves, slot_id="SARC0000", version=8, title="Buck Me", completion_pct=13.86, unix_ts=1797700957
        )
        new_bytes = (v8 / "0").read_bytes()
        self.assertNotEqual(old_bytes, new_bytes)

        # Atomically load rec_old back into live saves
        restored_dir, pre_swap = self.mgr.load_save_atomic(rec_old.id, backup_live_first=True)
        self.assertIsNotNone(pre_swap)
        self.assertEqual(pre_swap.category, SaveCategory.PRE_SWAP.value)
        self.assertEqual(restored_dir.name, "v9")  # Bumped v8 -> v9 cleanly
        self.assertFalse(v8.exists())              # Old v8 cleaned up after verified swap
        self.assertEqual((restored_dir / "0").read_bytes(), old_bytes)  # Zero mutation of binary save!

        # Verify pre-swap backup preserved v8 byte-for-byte
        pre_swap_path = self.mgr.get_archive_path(pre_swap)
        self.assertEqual((pre_swap_path / "0").read_bytes(), new_bytes)

    def test_favorites_and_lock_overwrite_and_delete_protection(self) -> None:
        create_mock_vodka_container(
            self.live_saves, slot_id="SARC0015", version=10, title="(Autosave) Buck Me", is_autosave=True, slot_index=15
        )
        rec = self.mgr.sync_all_live_saves()[0]
        self.assertEqual(rec.category, SaveCategory.AUTOSAVE.value)

        # Favorite automatically locks
        fav = self.mgr.set_favorite(rec.id, True)
        self.assertTrue(fav.is_favorite)
        self.assertTrue(fav.is_locked)

        # Attempting to soft-delete a protected favorite must raise ProtectedSaveError
        with self.assertRaises(ProtectedSaveError):
            self.mgr.soft_delete(rec.id)

        # Unlocking allows soft-delete -> Restore Bin
        self.mgr.set_locked(rec.id, False)
        deleted = self.mgr.soft_delete(rec.id)
        self.assertTrue(deleted.is_deleted)

        # Restoring from Restore Bin brings it back verified
        restored = self.mgr.restore_from_bin(rec.id)
        self.assertFalse(restored.is_deleted)
        self.assertEqual(restored.checksum_status, ChecksumStatus.VERIFIED.value)

    def test_rotating_autosave_pool_never_touches_favorites_or_manual(self) -> None:
        # Pool cap is 3. Create 1 Manual save + 1 Favorited Autosave + 5 unlocked Autosaves
        create_mock_vodka_container(self.live_saves, slot_id="SARC0000", version=1, title="Manual Save")
        manual = self.mgr.sync_all_live_saves()[0]

        create_mock_vodka_container(
            self.live_saves, slot_id="SARC0015", version=1, title="(Autosave) Fav", is_autosave=True, slot_index=15, unix_ts=1797700001
        )
        fav_auto = self.mgr.sync_all_live_saves()[0]
        self.mgr.set_favorite(fav_auto.id, True)

        created_autos = []
        for i in range(2, 7):  # 5 unlocked rotating autosaves
            live = scan_live_saves(self.live_saves)
            auto_live = [x for x in live if x.slot_id == "SARC0015"][0]
            rec, _ = self.mgr.archive_live_save(
                auto_live,
                category=SaveCategory.AUTOSAVE.value,
                custom_name=f"Auto #{i}",
                allow_duplicate=True,
            )
            created_autos.append(rec)

        # Manual and Favorited autosave MUST still exist
        self.assertIsNotNone(self.mgr.db.get(manual.id))
        self.assertIsNotNone(self.mgr.db.get(fav_auto.id))

        # Only the newest 3 unlocked autosaves should remain (pool cap = 3)
        remaining_unlocked = self.mgr.db.list_evictable_autosaves(SaveCategory.AUTOSAVE.value)
        self.assertEqual(len(remaining_unlocked), 3)
        remaining_names = [r.custom_name for r in remaining_unlocked]
        self.assertEqual(remaining_names, ["Auto #4", "Auto #5", "Auto #6"])

    def test_checksum_mismatch_blocks_load_and_export(self) -> None:
        create_mock_vodka_container(self.live_saves, slot_id="SARC0000", version=1, title="Clean")
        rec = self.mgr.sync_all_live_saves()[0]

        # Corrupt one byte in the archived blob '0'
        arch_blob = self.mgr.get_archive_path(rec) / "0"
        data = bytearray(arch_blob.read_bytes())
        data[-1] ^= 0xFF
        arch_blob.write_bytes(bytes(data))

        ok, _ = self.mgr.verify_record(rec.id)
        self.assertFalse(ok)
        self.assertEqual(self.mgr.db.get(rec.id).checksum_status, ChecksumStatus.MISMATCH.value)

        with self.assertRaises(ChecksumMismatchError):
            self.mgr.load_save_atomic(rec.id)

        with self.assertRaises(ChecksumMismatchError):
            self.mgr.export_zip_bundle(rec.id, self.root / "bad.zip")

    def test_zip_export_and_import_and_session_recovery(self) -> None:
        create_mock_vodka_container(self.live_saves, slot_id="SARC0000", version=2, title="Exportable")
        rec = self.mgr.sync_all_live_saves()[0]
        self.mgr.update_metadata(rec.id, notes="Shareable bundle", tags=["Free Roam"])

        # Session recovery should report OK right after sync
        issues = self.mgr.run_session_recovery_check()
        self.assertEqual(len(issues), 1)
        self.assertEqual(issues[0].status, "ok")

        # Export & re-import .zip bundle
        zpath = self.root / "bundle.zip"
        self.mgr.export_zip_bundle(rec.id, zpath)
        self.assertTrue(zpath.is_file())
        imported = self.mgr.import_zip_bundle(zpath)
        self.assertEqual(imported.notes, "Shareable bundle")
        self.assertEqual(imported.bundle_sha256, rec.bundle_sha256)
        self.assertEqual(imported.checksum_status, ChecksumStatus.VERIFIED.value)

        # Corrupt live save and verify Session Recovery flags it
        live = scan_live_saves(self.live_saves)[0]
        (live.source_path / "0").write_bytes(b"CORRUPT")
        issues2 = self.mgr.run_session_recovery_check()
        self.assertEqual(issues2[0].status, "corrupt_live")

    def test_watcher_detects_new_version_after_stability(self) -> None:
        create_mock_vodka_container(self.live_saves, slot_id="SARC0000", version=1, title="Initial")
        seen = []
        watcher = SaveDirectoryWatcher(
            get_save_root=lambda: self.live_saves,
            on_save_changed=lambda item: seen.append(item),
            poll_interval_seconds=0.5,
        )
        watcher.seed_baseline()
        # Simulate new save version written by game
        create_mock_vodka_container(self.live_saves, slot_id="SARC0000", version=2, title="Updated")
        watcher.poll_once()  # Marks pending
        self.assertEqual(len(seen), 0)
        time.sleep(0.55)
        watcher.poll_once()  # Now stable -> emits!
        self.assertEqual(len(seen), 1)
        self.assertEqual(seen[0].container_version, "v2")


if __name__ == "__main__":
    unittest.main()
