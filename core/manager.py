"""Core SaveManager: unlimited archive slots, atomic swap, SHA-256 verification,
Favorites/Lock protection, Restore Bin, rotating autosave pool, zip export/import,
disk monitor, and startup session recovery check.
"""
from __future__ import annotations

import json
import logging
import os
import shutil
import tempfile
import uuid
import zipfile
from datetime import datetime, timezone
from pathlib import Path
from typing import Callable, Dict, List, Optional, Tuple

from core.database import MetadataDatabase
from core.hashing import hash_directory_bundle, verify_directory_bundle
from core.models import (
    AppConfig,
    ChecksumStatus,
    SaveCategory,
    SaveFileEntry,
    SaveRecord,
    SessionRecoveryIssue,
)
from core.paths import (
    find_profile_save_dir,
    get_latest_version_dir,
    is_autosave_slot_name,
    parse_version_number,
)
from core.watcher import DetectedLiveSave, scan_live_saves

logger = logging.getLogger("gta6_save_manager.manager")


class SaveManagerError(Exception):
    """Base error for save manager operations."""


class ProtectedSaveError(SaveManagerError):
    """Raised when attempting to overwrite or delete a favorited or locked save."""


class ChecksumMismatchError(SaveManagerError):
    """Raised when SHA-256 verification fails during archive, restore, or import."""


def _utc_now_iso() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def _safe_folder_slug(text: str) -> str:
    cleaned = "".join(ch if ch.isalnum() or ch in ("-", "_") else "_" for ch in text)
    return cleaned.strip("_")[:48] or "save"


class SaveManager:
    """Safety-first coordinator over archives/, Restore Bin, and sidecar SQLite DB."""

    def __init__(
        self,
        base_dir: Path,
        config: AppConfig,
        parser_fn: Optional[Callable[[Path, str], Dict]] = None,
    ):
        self.base_dir = base_dir
        self.config = config
        self.parser_fn = parser_fn

        self.data_dir = base_dir / "data"
        self.archives_dir = base_dir / "archives"
        self.active_archives_dir = self.archives_dir / "slots"
        self.restore_bin_dir = self.archives_dir / "restore_bin"
        self.staging_dir = self.archives_dir / "_staging"

        for d in (self.data_dir, self.active_archives_dir, self.restore_bin_dir, self.staging_dir):
            d.mkdir(parents=True, exist_ok=True)

        self.config_path = self.data_dir / "config.json"
        self.db = MetadataDatabase(self.data_dir / "save_manager.db")

    def close(self) -> None:
        self.db.close()

    def save_config(self) -> None:
        tmp = self.config_path.with_suffix(".tmp")
        tmp.write_text(json.dumps(self.config.to_dict(), indent=2), encoding="utf-8")
        tmp.replace(self.config_path)

    @property
    def active_save_root(self) -> Optional[Path]:
        if not self.config.active_save_root:
            return None
        return Path(self.config.active_save_root)

    def get_archive_path(self, rec: SaveRecord) -> Path:
        return self.archives_dir / Path(rec.archive_rel_path)

    # ------------------------------------------------------------------
    # Archiving (Never modifies live saves)
    # ------------------------------------------------------------------

    def archive_live_save(
        self,
        live: DetectedLiveSave,
        *,
        category: Optional[str] = None,
        custom_name: Optional[str] = None,
        notes: str = "",
        tags: Optional[List[str]] = None,
        is_favorite: bool = False,
        is_locked: bool = False,
        allow_duplicate: bool = False,
    ) -> Tuple[SaveRecord, bool]:
        """
        Copy a live save (VODKA container version dir or flat file) into staging,
        compute & verify SHA-256 checksums, move atomically into archives/slots/,
        and store sidecar metadata.
        Returns (SaveRecord, created_new).
        """
        if not live.source_path.exists():
            raise SaveManagerError(f"Live save path not found: {live.source_path}")

        stage_id = f"stage_{uuid.uuid4().hex[:12]}"
        stage_path = self.staging_dir / stage_id
        stage_path.mkdir(parents=True, exist_ok=True)

        try:
            # 1. Copy source files into staging
            if live.source_type == "vodka_container":
                for src_file in sorted(live.source_path.iterdir()):
                    if src_file.is_file():
                        shutil.copy2(src_file, stage_path / src_file.name)
            else:
                shutil.copy2(live.source_path, stage_path / live.source_path.name)

            # 2. Hash staged copy AND verify against live source hashes
            staged_entries, staged_bundle_hash, total_size = hash_directory_bundle(stage_path)
            if not staged_entries:
                raise SaveManagerError(f"No files found inside {live.source_path}")

            # Verify staged copy matches source byte-for-byte
            if live.source_type == "vodka_container":
                src_entries, src_bundle_hash, _ = hash_directory_bundle(live.source_path)
                if src_bundle_hash != staged_bundle_hash:
                    raise ChecksumMismatchError(
                        f"Live save changed during copy for {live.slot_id}; aborting unsafe archive."
                    )
            else:
                ok, reason = verify_directory_bundle(
                    live.source_path.parent,
                    [SaveFileEntry(live.source_path.name, staged_entries[0].size_bytes, staged_entries[0].sha256)],
                    "",
                )
                if not ok:
                    raise ChecksumMismatchError(f"Copy verification failed: {reason}")

            # 3. Duplicate suppression (unless explicitly forced via Snapshot Now)
            if not allow_duplicate:
                existing = self.db.find_by_hash_and_slot(staged_bundle_hash, live.slot_id)
                if existing is not None:
                    shutil.rmtree(stage_path, ignore_errors=True)
                    return existing, False

            # 4. Run optional read-only parser to enrich metadata
            parsed: Dict = {}
            if self.parser_fn is not None:
                try:
                    parsed = self.parser_fn(stage_path, live.source_type) or {}
                except Exception:
                    logger.exception("Read-only parser failed on staged save %s (continuing safely)", live.slot_id)
                    parsed = {}

            # 5. Determine category, name, timestamp
            if category is None:
                if is_autosave_slot_name(live.slot_id) or parsed.get("is_autosave"):
                    category = SaveCategory.AUTOSAVE.value
                else:
                    category = SaveCategory.MANUAL.value

            save_ts = parsed.get("save_timestamp")
            if not save_ts:
                mtime = live.source_path.stat().st_mtime
                save_ts = datetime.fromtimestamp(mtime, tz=timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")

            mission_name = str(parsed.get("mission_name") or "")
            slot_num = self.db.next_slot_number()
            save_id = uuid.uuid4().hex

            if not custom_name:
                if mission_name:
                    custom_name = mission_name
                else:
                    custom_name = f"{live.slot_id} ({category})"

            ts_slug = datetime.now(timezone.utc).strftime("%Y%m%d_%H%M%S")
            folder_name = f"{slot_num:04d}_{ts_slug}_{_safe_folder_slug(live.slot_id)}_{save_id[:8]}"
            final_rel = f"slots/{folder_name}"
            final_dir = self.archives_dir / final_rel

            # 6. Atomic move from staging -> final archive folder
            shutil.move(str(stage_path), str(final_dir))

            # 7. Final post-move SHA-256 verification
            ok, reason = verify_directory_bundle(final_dir, staged_entries, staged_bundle_hash)
            if not ok:
                shutil.rmtree(final_dir, ignore_errors=True)
                raise ChecksumMismatchError(f"Post-move verification failed: {reason}")

            rec = SaveRecord(
                id=save_id,
                slot_number=slot_num,
                custom_name=custom_name,
                original_slot_id=live.slot_id,
                container_dir_name=live.container_dir_name,
                container_version=live.container_version,
                profile_rel_path=live.profile_rel_path,
                source_type=live.source_type,
                category=category,
                created_at=_utc_now_iso(),
                save_timestamp=save_ts,
                size_bytes=total_size,
                bundle_sha256=staged_bundle_hash,
                checksum_status=ChecksumStatus.VERIFIED.value,
                archive_rel_path=final_rel,
                files=staged_entries,
                notes=notes,
                tags=list(tags or []),
                is_favorite=is_favorite,
                is_locked=is_locked,
                mission_name=mission_name,
                completion_pct=parsed.get("completion_pct"),
                playtime_seconds=parsed.get("playtime_seconds"),
                money=parsed.get("money"),
                in_game_location=str(parsed.get("in_game_location") or ""),
                extra_meta=parsed.get("extra_meta") or {},
            )

            # V3 QoL: Automatically tag the first time a new mission appears as a Milestone
            if self.config.auto_tag_milestones and mission_name:
                clean_m = mission_name.replace("(Autosave)", "").strip().lower()
                if clean_m:
                    existing_all = self.db.list_saves(include_deleted=False)
                    seen_before = any(
                        (r.mission_name or "").replace("(Autosave)", "").strip().lower() == clean_m
                        for r in existing_all
                    )
                    if not seen_before and "Milestone" not in rec.tags:
                        rec.tags.append("Milestone")

            # Write sidecar manifest inside archive folder too for portability
            (final_dir / "_save_manager_sidecar.json").write_text(
                json.dumps(rec.to_dict(), indent=2), encoding="utf-8"
            )

            self.db.insert(rec)
            logger.info(
                "Archived %s -> %s (%s, %d bytes, sha256=%s...)",
                live.slot_id,
                rec.slot_label,
                rec.category,
                rec.size_bytes,
                rec.bundle_sha256[:12],
            )

            # 8. Enforce rotating autosave pool cap if this was a rotating autosave
            if rec.category == SaveCategory.AUTOSAVE.value:
                self.enforce_autosave_pool_cap()

            return rec, True
        except Exception:
            if stage_path.exists():
                shutil.rmtree(stage_path, ignore_errors=True)
            raise

    def sync_all_live_saves(self, save_root: Optional[Path] = None) -> List[SaveRecord]:
        """Archive any unarchived live saves currently in the save folder."""
        root = save_root or self.active_save_root
        if not root or not root.exists():
            return []
        newly_archived: List[SaveRecord] = []
        live_items = scan_live_saves(root, self.config.auto_archive_profile_containers)
        for item in live_items:
            try:
                rec, created = self.archive_live_save(item, allow_duplicate=False)
                if created:
                    newly_archived.append(rec)
            except Exception:
                logger.exception("Failed to archive live save %s", item.slot_id)
        return newly_archived

    def snapshot_now(
        self,
        *,
        custom_name: str = "",
        notes: str = "",
        category: str = SaveCategory.MANUAL.value,
        tags: Optional[List[str]] = None,
        save_root: Optional[Path] = None,
        slot_id: Optional[str] = None,
    ) -> List[SaveRecord]:
        """
        One-click manual backup: immediately archive the most recent (or specified) live save(s)
        even if identical to a previous archive.
        """
        root = save_root or self.active_save_root
        if not root or not root.exists():
            raise SaveManagerError("No active save directory configured or directory does not exist.")

        live_items = scan_live_saves(root, self.config.auto_archive_profile_containers)
        if not live_items:
            raise SaveManagerError(f"No live saves found in {root}")

        if slot_id:
            targets = [x for x in live_items if x.slot_id == slot_id]
            if not targets:
                raise SaveManagerError(f"Live slot {slot_id} not found.")
        else:
            # Snapshot the most recently modified live save
            live_items.sort(key=lambda x: x.signature[1], reverse=True)
            targets = [live_items[0]]

        created_recs: List[SaveRecord] = []
        for item in targets:
            rec, _ = self.archive_live_save(
                item,
                category=category,
                custom_name=custom_name or None,
                notes=notes,
                tags=tags,
                allow_duplicate=True,
            )
            created_recs.append(rec)
        return created_recs

    # ------------------------------------------------------------------
    # Atomic Copy / Swap (Load Archived Save -> Live Slot)
    # ------------------------------------------------------------------

    def verify_record(self, save_id: str) -> Tuple[bool, str]:
        """Recompute SHA-256 on disk and update the record's checksum status."""
        rec = self.db.get(save_id)
        if rec is None:
            raise SaveManagerError(f"Save record not found: {save_id}")
        arch_dir = self.get_archive_path(rec)
        ok, reason = verify_directory_bundle(arch_dir, rec.files, rec.bundle_sha256)
        new_status = (
            ChecksumStatus.VERIFIED.value
            if ok
            else (ChecksumStatus.MISSING.value if "missing" in reason.lower() else ChecksumStatus.MISMATCH.value)
        )
        if rec.checksum_status != new_status:
            rec.checksum_status = new_status
            self.db.update(rec)
        return ok, reason

    def load_save_atomic(
        self,
        save_id: str,
        *,
        save_root: Optional[Path] = None,
        backup_live_first: bool = True,
    ) -> Tuple[Path, Optional[SaveRecord]]:
        """
        Atomically activate/restore an archived save into the live save directory.
        Safety guarantees:
          1. Verifies archive SHA-256 BEFORE touching live saves.
          2. Backs up the currently active live slot FIRST (if it exists).
          3. Stages files into a temp sibling path, verifies SHA-256 of staged copy.
          4. Performs atomic swap (bumps v<N+1> for VODKA containers, os.replace for flat files).
          5. Never mutates raw save bytes.
        Returns (restored_live_path, pre_swap_backup_record_or_None).
        """
        root = save_root or self.active_save_root
        if not root or not root.exists():
            raise SaveManagerError("Live save directory does not exist.")

        rec = self.db.get(save_id)
        if rec is None:
            raise SaveManagerError(f"Archive not found: {save_id}")
        if rec.is_deleted:
            raise SaveManagerError("Cannot load a save from the Restore Bin. Restore it first.")

        # 1. Verify archive integrity first
        ok, reason = self.verify_record(save_id)
        if not ok:
            raise ChecksumMismatchError(f"Refusing to load corrupted archive {rec.slot_label}: {reason}")

        arch_dir = self.get_archive_path(rec)
        pre_swap_backup: Optional[SaveRecord] = None

        if rec.source_type == "vodka_container":
            profile_dir = (root / Path(rec.profile_rel_path)) if rec.profile_rel_path else (find_profile_save_dir(root) or root)
            profile_dir.mkdir(parents=True, exist_ok=True)
            container_name = rec.container_dir_name or rec.original_slot_id
            container_dir = profile_dir / container_name
            container_dir.mkdir(parents=True, exist_ok=True)

            existing_ver = get_latest_version_dir(container_dir)
            if backup_live_first and existing_ver is not None:
                live_files = [p for p in existing_ver.iterdir() if p.is_file()]
                if live_files:
                    sig = (
                        sum(p.stat().st_size for p in live_files),
                        max(p.stat().st_mtime_ns for p in live_files),
                    )
                    live_obj = DetectedLiveSave(
                        slot_id=rec.original_slot_id,
                        container_dir_name=container_name,
                        container_version=existing_ver.name,
                        profile_rel_path=rec.profile_rel_path,
                        source_type="vodka_container",
                        source_path=existing_ver,
                        signature=sig,
                    )
                    pre_swap_backup, _ = self.archive_live_save(
                        live_obj,
                        category=SaveCategory.PRE_SWAP.value,
                        custom_name=f"Pre-Swap Backup ({rec.original_slot_id})",
                        notes=f"Auto-backed up before loading {rec.slot_label} ({rec.custom_name})",
                        allow_duplicate=False,
                    )

            # Compute next version number (or v1 if new)
            cur_num = parse_version_number(existing_ver.name) if existing_ver else 0
            arch_num = parse_version_number(rec.container_version)
            next_num = max(cur_num, arch_num) + 1
            target_ver_dir = container_dir / f"v{next_num}"
            tmp_dir = container_dir / f".tmp_swap_{uuid.uuid4().hex[:8]}"
            tmp_dir.mkdir(parents=True, exist_ok=True)

            try:
                for entry in rec.files:
                    src = arch_dir / Path(entry.relative_path)
                    dst = tmp_dir / Path(entry.relative_path)
                    dst.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(src, dst)

                # Verify staged files BEFORE swapping
                st_ok, st_reason = verify_directory_bundle(tmp_dir, rec.files, rec.bundle_sha256)
                if not st_ok:
                    raise ChecksumMismatchError(f"Staged swap verification failed: {st_reason}")

                # Atomic directory rename into v<N+1>
                os.replace(str(tmp_dir), str(target_ver_dir))

                # Clean up older version directories now that v<N+1> is verified on disk
                for sibling in list(container_dir.iterdir()):
                    if sibling.is_dir() and sibling != target_ver_dir and sibling.name.startswith("v"):
                        shutil.rmtree(sibling, ignore_errors=True)

                logger.info(
                    "Atomically loaded %s (%s) -> %s",
                    rec.slot_label,
                    rec.custom_name,
                    target_ver_dir,
                )
                if pre_swap_backup is not None:
                    self.config.last_pre_swap_backup_id = pre_swap_backup.id
                    self.save_config()
                return target_ver_dir, pre_swap_backup
            except Exception:
                if tmp_dir.exists():
                    shutil.rmtree(tmp_dir, ignore_errors=True)
                raise

        else:
            # Flat file atomic swap
            if not rec.files:
                raise SaveManagerError("Archive contains no files.")
            target_filename = rec.files[0].relative_path
            target_file = root / target_filename

            if backup_live_first and target_file.is_file():
                st = target_file.stat()
                live_obj = DetectedLiveSave(
                    slot_id=target_file.name,
                    container_dir_name="",
                    container_version="",
                    profile_rel_path="",
                    source_type="flat_file",
                    source_path=target_file,
                    signature=(st.st_size, st.st_mtime_ns),
                )
                pre_swap_backup, _ = self.archive_live_save(
                    live_obj,
                    category=SaveCategory.PRE_SWAP.value,
                    custom_name=f"Pre-Swap Backup ({target_file.name})",
                    notes=f"Auto-backed up before loading {rec.slot_label} ({rec.custom_name})",
                    allow_duplicate=False,
                )

            tmp_file = root / f".{target_filename}.swap_{uuid.uuid4().hex[:8]}.tmp"
            try:
                shutil.copy2(arch_dir / target_filename, tmp_file)
                st_ok, st_reason = verify_directory_bundle(
                    root,
                    [SaveFileEntry(tmp_file.name, rec.files[0].size_bytes, rec.files[0].sha256)],
                    "",
                )
                if not st_ok:
                    raise ChecksumMismatchError(f"Staged file verification failed: {st_reason}")
                os.replace(str(tmp_file), str(target_file))
                logger.info("Atomically loaded flat save %s -> %s", rec.slot_label, target_file)
                if pre_swap_backup is not None:
                    self.config.last_pre_swap_backup_id = pre_swap_backup.id
                    self.save_config()
                return target_file, pre_swap_backup
            except Exception:
                if tmp_file.exists():
                    tmp_file.unlink(missing_ok=True)
                raise

    # ------------------------------------------------------------------
    # Metadata Organization, Favorites & Lock Protection
    # ------------------------------------------------------------------

    def update_metadata(
        self,
        save_id: str,
        *,
        custom_name: Optional[str] = None,
        notes: Optional[str] = None,
        tags: Optional[List[str]] = None,
        category: Optional[str] = None,
    ) -> SaveRecord:
        rec = self.db.get(save_id)
        if rec is None:
            raise SaveManagerError(f"Save not found: {save_id}")
        if custom_name is not None and custom_name.strip():
            rec.custom_name = custom_name.strip()
        if notes is not None:
            rec.notes = notes
        if tags is not None:
            rec.tags = sorted({t.strip() for t in tags if t.strip()})
        if category is not None:
            rec.category = category
        self.db.update(rec)
        self._sync_sidecar_file(rec)
        return rec

    def set_favorite(self, save_id: str, is_favorite: bool) -> SaveRecord:
        rec = self.db.get(save_id)
        if rec is None:
            raise SaveManagerError(f"Save not found: {save_id}")
        rec.is_favorite = bool(is_favorite)
        if rec.is_favorite:
            # Favoriting automatically enables lock protection as well
            rec.is_locked = True
        self.db.update(rec)
        self._sync_sidecar_file(rec)
        return rec

    def set_locked(self, save_id: str, is_locked: bool) -> SaveRecord:
        rec = self.db.get(save_id)
        if rec is None:
            raise SaveManagerError(f"Save not found: {save_id}")
        rec.is_locked = bool(is_locked)
        if not is_locked and rec.is_favorite:
            # Explicit unlock removes favorite-pin protection too only if user unlocks;
            # keep favorite flag clear or allow separate unlock? Spec says:
            # "Locked/favorited saves cannot be overwritten or deleted without unlocking first."
            rec.is_favorite = False
        self.db.update(rec)
        self._sync_sidecar_file(rec)
        return rec

    def _sync_sidecar_file(self, rec: SaveRecord) -> None:
        arch_dir = self.get_archive_path(rec)
        if arch_dir.is_dir():
            (arch_dir / "_save_manager_sidecar.json").write_text(
                json.dumps(rec.to_dict(), indent=2), encoding="utf-8"
            )

    # ------------------------------------------------------------------
    # Soft-Delete Restore Bin & Permanent Deletion
    # ------------------------------------------------------------------

    def soft_delete(self, save_id: str) -> SaveRecord:
        """
        Move an unlocked, non-favorite save to the local Restore Bin.
        Raises ProtectedSaveError if locked or favorited.
        """
        rec = self.db.get(save_id)
        if rec is None:
            raise SaveManagerError(f"Save not found: {save_id}")
        if rec.is_deleted:
            return rec
        if rec.is_protected:
            raise ProtectedSaveError(
                f"Save {rec.slot_label} ('{rec.custom_name}') is locked/favorited. Unlock it before deleting."
            )

        src_dir = self.get_archive_path(rec)
        new_rel = f"restore_bin/{src_dir.name}"
        dst_dir = self.archives_dir / new_rel
        if src_dir.exists():
            if dst_dir.exists():
                shutil.rmtree(dst_dir, ignore_errors=True)
            shutil.move(str(src_dir), str(dst_dir))

        rec.is_deleted = True
        rec.deleted_at = _utc_now_iso()
        rec.archive_rel_path = new_rel
        self.db.update(rec)
        self._sync_sidecar_file(rec)
        self.purge_expired_restore_bin()
        logger.info("Soft-deleted %s -> Restore Bin", rec.slot_label)
        return rec

    def restore_from_bin(self, save_id: str) -> SaveRecord:
        """Restore a soft-deleted save from the Restore Bin back to active slots."""
        rec = self.db.get(save_id)
        if rec is None:
            raise SaveManagerError(f"Save not found: {save_id}")
        if not rec.is_deleted:
            return rec

        src_dir = self.get_archive_path(rec)
        new_rel = f"slots/{src_dir.name}"
        dst_dir = self.archives_dir / new_rel
        if src_dir.exists():
            if dst_dir.exists():
                shutil.rmtree(dst_dir, ignore_errors=True)
            shutil.move(str(src_dir), str(dst_dir))

        rec.is_deleted = False
        rec.deleted_at = None
        rec.archive_rel_path = new_rel
        self.db.update(rec)
        self._sync_sidecar_file(rec)
        self.verify_record(save_id)
        logger.info("Restored %s from Restore Bin", rec.slot_label)
        return self.db.get(save_id) or rec

    def permanently_delete(self, save_id: str) -> None:
        """Permanently remove a save (must already be in Restore Bin or unlocked)."""
        rec = self.db.get(save_id)
        if rec is None:
            return
        if rec.is_protected and not rec.is_deleted:
            raise ProtectedSaveError(
                f"Save {rec.slot_label} is locked/favorited. Unlock it first."
            )
        arch_dir = self.get_archive_path(rec)
        if arch_dir.exists():
            shutil.rmtree(arch_dir, ignore_errors=True)
        self.db.delete_permanently(save_id)
        logger.info("Permanently deleted %s", rec.slot_label)

    def purge_expired_restore_bin(self) -> int:
        """Enforce 30-day / last-20 Restore Bin retention policy."""
        expired = self.db.list_expired_restore_bin(
            self.config.restore_bin_max_days, self.config.restore_bin_max_items
        )
        for rec in expired:
            self.permanently_delete(rec.id)
        return len(expired)

    def empty_restore_bin(self) -> int:
        items = self.db.list_saves(only_deleted=True)
        for rec in items:
            self.permanently_delete(rec.id)
        return len(items)

    # ------------------------------------------------------------------
    # Rotating Autosave Pool Policy
    # ------------------------------------------------------------------

    def enforce_autosave_pool_cap(self, max_autosaves: Optional[int] = None) -> List[SaveRecord]:
        """
        Roll off oldest unlocked, non-favorite rotating autosaves exceeding the pool cap.
        Locked/favorited saves and all non-autosave categories are NEVER touched.
        """
        cap = max(1, int(max_autosaves if max_autosaves is not None else self.config.autosave_pool_limit))
        evictable = self.db.list_evictable_autosaves(SaveCategory.AUTOSAVE.value)
        evicted: List[SaveRecord] = []
        excess = len(evictable) - cap
        if excess > 0:
            for rec in evictable[:excess]:
                self.permanently_delete(rec.id)
                evicted.append(rec)
            logger.info("Rotating Autosave Pool evicted %d oldest unlocked autosave(s)", len(evicted))
        return evicted

    def prune_unlocked_autosaves(self, keep_latest: int = 3) -> int:
        """Safe disk-cleanup action: remove older unlocked rotating autosaves, keeping `keep_latest`."""
        evicted = self.enforce_autosave_pool_cap(max_autosaves=max(0, keep_latest))
        return len(evicted)

    # ------------------------------------------------------------------
    # Export / Import .zip Bundle
    # ------------------------------------------------------------------

    def export_zip_bundle(self, save_id: str, destination_zip: Path) -> Path:
        """Package an archived save + sidecar metadata JSON into a verifiable .zip bundle."""
        rec = self.db.get(save_id)
        if rec is None:
            raise SaveManagerError(f"Save not found: {save_id}")
        ok, reason = self.verify_record(save_id)
        if not ok:
            raise ChecksumMismatchError(f"Cannot export corrupted save: {reason}")

        arch_dir = self.get_archive_path(rec)
        destination_zip.parent.mkdir(parents=True, exist_ok=True)
        tmp_zip = destination_zip.with_suffix(".zip.tmp")

        try:
            with zipfile.ZipFile(tmp_zip, "w", compression=zipfile.ZIP_DEFLATED) as zf:
                zf.writestr("metadata.json", json.dumps(rec.to_dict(), indent=2))
                for entry in rec.files:
                    src = arch_dir / Path(entry.relative_path)
                    zf.write(src, arcname=f"payload/{entry.relative_path}")
            os.replace(str(tmp_zip), str(destination_zip))
            logger.info("Exported %s to %s", rec.slot_label, destination_zip)
            return destination_zip
        except Exception:
            if tmp_zip.exists():
                tmp_zip.unlink(missing_ok=True)
            raise

    def import_zip_bundle(self, zip_path: Path) -> SaveRecord:
        """Import a .zip save bundle, verifying SHA-256 checksums before adding to library."""
        if not zip_path.is_file():
            raise SaveManagerError(f"Bundle not found: {zip_path}")

        stage_path = self.staging_dir / f"import_{uuid.uuid4().hex[:12]}"
        payload_dir = stage_path / "payload"
        payload_dir.mkdir(parents=True, exist_ok=True)

        try:
            with zipfile.ZipFile(zip_path, "r") as zf:
                if "metadata.json" not in zf.namelist():
                    raise SaveManagerError("Invalid bundle: missing metadata.json")
                meta = json.loads(zf.read("metadata.json").decode("utf-8"))
                for info in zf.infolist():
                    if info.is_dir() or not info.filename.startswith("payload/"):
                        continue
                    rel = info.filename[len("payload/"):]
                    # Prevent path traversal
                    target = (payload_dir / rel).resolve()
                    if not str(target).startswith(str(payload_dir.resolve())):
                        raise SaveManagerError(f"Unsafe zip path: {info.filename}")
                    target.parent.mkdir(parents=True, exist_ok=True)
                    with zf.open(info, "r") as src_f, target.open("wb") as dst_f:
                        shutil.copyfileobj(src_f, dst_f)

            expected_files = [SaveFileEntry(**f) for f in meta.get("files", [])]
            expected_hash = meta.get("bundle_sha256", "")
            ok, reason = verify_directory_bundle(payload_dir, expected_files, expected_hash)
            if not ok:
                raise ChecksumMismatchError(f"Imported bundle failed SHA-256 check: {reason}")

            slot_num = self.db.next_slot_number()
            new_id = uuid.uuid4().hex
            ts_slug = datetime.now(timezone.utc).strftime("%Y%m%d_%H%M%S")
            orig_slot = meta.get("original_slot_id", "IMPORTED")
            final_rel = f"slots/{slot_num:04d}_{ts_slug}_{_safe_folder_slug(orig_slot)}_{new_id[:8]}"
            final_dir = self.archives_dir / final_rel
            shutil.move(str(payload_dir), str(final_dir))

            rec = SaveRecord(
                id=new_id,
                slot_number=slot_num,
                custom_name=meta.get("custom_name") or f"Imported {orig_slot}",
                original_slot_id=orig_slot,
                container_dir_name=meta.get("container_dir_name", ""),
                container_version=meta.get("container_version", ""),
                profile_rel_path=meta.get("profile_rel_path", ""),
                source_type=meta.get("source_type", "vodka_container"),
                category=meta.get("category") or SaveCategory.IMPORTED.value,
                created_at=_utc_now_iso(),
                save_timestamp=meta.get("save_timestamp") or _utc_now_iso(),
                size_bytes=int(meta.get("size_bytes", 0)),
                bundle_sha256=expected_hash,
                checksum_status=ChecksumStatus.VERIFIED.value,
                archive_rel_path=final_rel,
                files=expected_files,
                notes=meta.get("notes", ""),
                tags=list(meta.get("tags", [])),
                is_favorite=False,
                is_locked=False,
                mission_name=meta.get("mission_name", ""),
                completion_pct=meta.get("completion_pct"),
                playtime_seconds=meta.get("playtime_seconds"),
                money=meta.get("money"),
                in_game_location=meta.get("in_game_location", ""),
                extra_meta=meta.get("extra_meta") or {},
            )
            (final_dir / "_save_manager_sidecar.json").write_text(
                json.dumps(rec.to_dict(), indent=2), encoding="utf-8"
            )
            self.db.insert(rec)
            logger.info("Imported zip bundle %s -> %s", zip_path.name, rec.slot_label)
            return rec
        finally:
            if stage_path.exists():
                shutil.rmtree(stage_path, ignore_errors=True)

    # ------------------------------------------------------------------
    # Disk Usage Monitor & Session Recovery Check
    # ------------------------------------------------------------------

    def get_disk_usage(self) -> Dict[str, int]:
        """Compute total archive disk footprint broken down by active slots vs Restore Bin."""
        def dir_size(p: Path) -> int:
            if not p.exists():
                return 0
            return sum(f.stat().st_size for f in p.rglob("*") if f.is_file())

        slots_bytes = dir_size(self.active_archives_dir)
        bin_bytes = dir_size(self.restore_bin_dir)
        db_bytes = dir_size(self.data_dir)
        return {
            "active_slots_bytes": slots_bytes,
            "restore_bin_bytes": bin_bytes,
            "database_bytes": db_bytes,
            "total_bytes": slots_bytes + bin_bytes + db_bytes,
        }

    def run_session_recovery_check(self, save_root: Optional[Path] = None) -> List[SessionRecoveryIssue]:
        """
        Startup Session Recovery Check:
        Compares every live save against the latest verified archive and flags:
        - Corrupt/truncated live save (e.g., 0-byte file or missing ASAV magic)
        - Unarchived newer live save (changed while Save Manager was closed)
        - Archive checksum mismatch on latest archived slot
        """
        issues: List[SessionRecoveryIssue] = []
        root = save_root or self.active_save_root
        if not root or not root.exists():
            return issues

        live_items = scan_live_saves(root, self.config.auto_archive_profile_containers)
        for item in live_items:
            # Hash live save read-only
            try:
                if item.source_type == "vodka_container":
                    entries, live_hash, total_sz = hash_directory_bundle(item.source_path)
                    blob0 = item.source_path / "0"
                    corrupt_reason = ""
                    if not blob0.is_file() or blob0.stat().st_size < 64:
                        corrupt_reason = "Live container blob '0' is missing or truncated."
                    else:
                        with blob0.open("rb") as fh:
                            magic = fh.read(4)
                        if magic != b"ASAV":
                            corrupt_reason = f"Unexpected save header magic {magic!r} (expected b'ASAV')."
                else:
                    entries = [SaveFileEntry(item.source_path.name, item.source_path.stat().st_size, "")]
                    with tempfile.TemporaryDirectory():
                        # Hash single file directly
                        from core.hashing import sha256_file
                        h = sha256_file(item.source_path)
                        total_sz = item.source_path.stat().st_size
                        import hashlib
                        live_hash = hashlib.sha256(
                            f"{item.source_path.name}:{total_sz}:{h}\n".encode("utf-8")
                        ).hexdigest()
                    corrupt_reason = "Live save file is 0 bytes." if total_sz == 0 else ""
            except Exception as exc:
                issues.append(
                    SessionRecoveryIssue(
                        slot_id=item.slot_id,
                        live_path=str(item.source_path),
                        status="corrupt_live",
                        message=f"Could not read live save {item.slot_id}: {exc}",
                    )
                )
                continue

            latest = self.db.latest_for_slot(item.slot_id)
            if corrupt_reason:
                issues.append(
                    SessionRecoveryIssue(
                        slot_id=item.slot_id,
                        live_path=str(item.source_path),
                        status="corrupt_live",
                        message=corrupt_reason,
                        live_sha256=live_hash,
                        archive_id=latest.id if latest else None,
                        archive_sha256=latest.bundle_sha256 if latest else "",
                    )
                )
                continue

            if latest is None:
                issues.append(
                    SessionRecoveryIssue(
                        slot_id=item.slot_id,
                        live_path=str(item.source_path),
                        status="unarchived_newer",
                        message=f"Live slot {item.slot_id} has not been archived yet.",
                        live_sha256=live_hash,
                    )
                )
                continue

            arch_ok, arch_reason = self.verify_record(latest.id)
            if not arch_ok:
                issues.append(
                    SessionRecoveryIssue(
                        slot_id=item.slot_id,
                        live_path=str(item.source_path),
                        status="archive_mismatch",
                        message=f"Latest archive {latest.slot_label} failed SHA-256 check: {arch_reason}",
                        live_sha256=live_hash,
                        archive_id=latest.id,
                        archive_sha256=latest.bundle_sha256,
                    )
                )
            elif latest.bundle_sha256 != live_hash:
                issues.append(
                    SessionRecoveryIssue(
                        slot_id=item.slot_id,
                        live_path=str(item.source_path),
                        status="unarchived_newer",
                        message=(
                            f"Live slot {item.slot_id} differs from latest archive "
                            f"{latest.slot_label} (saved while manager was closed)."
                        ),
                        live_sha256=live_hash,
                        archive_id=latest.id,
                        archive_sha256=latest.bundle_sha256,
                    )
                )
            else:
                issues.append(
                    SessionRecoveryIssue(
                        slot_id=item.slot_id,
                        live_path=str(item.source_path),
                        status="ok",
                        message=f"Live slot {item.slot_id} matches verified archive {latest.slot_label}.",
                        live_sha256=live_hash,
                        archive_id=latest.id,
                        archive_sha256=latest.bundle_sha256,
                    )
                )

        return issues

    # ------------------------------------------------------------------
    # V3.0 QoL Suite: Undo Last Swap, Health Audit, Dedup, Full Backup,
    # Metadata Refresh, Batch Ops, Story Timeline & Live Slot Inspector
    # ------------------------------------------------------------------

    def get_last_undo_record(self) -> Optional[SaveRecord]:
        """Return the Pre-Swap Backup record available for instant one-click Undo, if still active."""
        uid = self.config.last_pre_swap_backup_id
        if not uid:
            return None
        rec = self.db.get(uid)
        if rec is None or rec.is_deleted:
            return None
        return rec

    def undo_last_swap(self, save_root: Optional[Path] = None) -> Tuple[Path, SaveRecord]:
        """One-click rollback: atomically restore the automatic Pre-Swap Backup from the last Load."""
        rec = self.get_last_undo_record()
        if rec is None:
            raise SaveManagerError("No recent Pre-Swap Backup available to undo.")
        restored_path, _ = self.load_save_atomic(rec.id, save_root=save_root, backup_live_first=True)
        return restored_path, rec

    def verify_all_archives(self) -> Tuple[int, List[Tuple[SaveRecord, str]]]:
        """Audit SHA-256 checksums across every active archive slot."""
        records = self.db.list_saves(include_deleted=False)
        verified = 0
        failures: List[Tuple[SaveRecord, str]] = []
        for rec in records:
            ok, reason = self.verify_record(rec.id)
            if ok:
                verified += 1
            else:
                failures.append((rec, reason))
        return verified, failures

    def deduplicate_unlocked_archives(self) -> Tuple[int, int]:
        """
        Safely remove duplicate archives sharing an identical (original_slot_id, bundle_sha256).
        Always keeps the newest copy AND never touches any Favorite or Locked save.
        Duplicates are moved safely to the Restore Bin (never hard-deleted immediately).
        Returns (moved_count, reclaimed_bytes).
        """
        records = self.db.list_saves(include_deleted=False, sort_by="newest")
        seen_keys: set[tuple[str, str]] = set()
        moved = 0
        reclaimed = 0
        for rec in records:
            key = (rec.original_slot_id, rec.bundle_sha256)
            if key not in seen_keys:
                seen_keys.add(key)
                continue
            if rec.is_protected:
                continue
            reclaimed += rec.size_bytes
            self.soft_delete(rec.id)
            moved += 1
        return moved, reclaimed

    def refresh_all_parsed_metadata(self) -> int:
        """Re-parse all active archived saves through the latest read-only parser to populate V3 fields."""
        if self.parser_fn is None:
            return 0
        records = self.db.list_saves(include_deleted=False)
        updated_count = 0
        for rec in records:
            arch_dir = self.get_archive_path(rec)
            if not arch_dir.exists():
                continue
            try:
                parsed = self.parser_fn(arch_dir, rec.source_type) or {}
                changed = False
                for attr, key in (
                    ("mission_name", "mission_name"),
                    ("completion_pct", "completion_pct"),
                    ("playtime_seconds", "playtime_seconds"),
                    ("money", "money"),
                    ("in_game_location", "in_game_location"),
                ):
                    val = parsed.get(key)
                    if val is not None and val != "" and getattr(rec, attr) != val:
                        setattr(rec, attr, val)
                        changed = True
                if parsed.get("extra_meta"):
                    rec.extra_meta = parsed["extra_meta"]
                    changed = True
                if changed:
                    self.db.update(rec)
                    self._sync_sidecar_file(rec)
                    updated_count += 1
            except Exception:
                logger.exception("Failed refreshing metadata for %s", rec.slot_label)
        return updated_count

    def export_full_library_zip(self, destination_zip: Path) -> Tuple[Path, int]:
        """Package ALL active archived saves + sidecar metadata JSON into one disaster-recovery .zip."""
        records = self.db.list_saves(include_deleted=False)
        destination_zip.parent.mkdir(parents=True, exist_ok=True)
        tmp_zip = destination_zip.with_suffix(".zip.tmp")
        exported_slots = 0
        try:
            with zipfile.ZipFile(tmp_zip, "w", compression=zipfile.ZIP_DEFLATED) as zf:
                zf.writestr(
                    "library_manifest.json",
                    json.dumps(
                        {
                            "schema_version": 3,
                            "exported_at": _utc_now_iso(),
                            "slot_count": len(records),
                            "records": [r.to_dict() for r in records],
                        },
                        indent=2,
                    ),
                )
                for rec in records:
                    arch_dir = self.get_archive_path(rec)
                    if not arch_dir.is_dir():
                        continue
                    for entry in rec.files:
                        src = arch_dir / Path(entry.relative_path)
                        if src.is_file():
                            zf.write(src, arcname=f"archives/{rec.archive_rel_path}/{entry.relative_path}")
                    exported_slots += 1
            os.replace(str(tmp_zip), str(destination_zip))
            return destination_zip, exported_slots
        except Exception:
            if tmp_zip.exists():
                tmp_zip.unlink(missing_ok=True)
            raise

    def batch_add_tag(self, save_ids: List[str], tag: str) -> int:
        tag_clean = tag.strip()
        if not tag_clean:
            return 0
        count = 0
        for sid in save_ids:
            rec = self.db.get(sid)
            if rec and not rec.is_deleted and tag_clean not in rec.tags:
                rec.tags = sorted(set(rec.tags + [tag_clean]))
                self.db.update(rec)
                self._sync_sidecar_file(rec)
                count += 1
        return count

    def batch_set_favorite(self, save_ids: List[str], is_favorite: bool) -> int:
        count = 0
        for sid in save_ids:
            rec = self.db.get(sid)
            if rec and not rec.is_deleted:
                self.set_favorite(sid, is_favorite)
                count += 1
        return count

    def batch_soft_delete(self, save_ids: List[str]) -> Tuple[int, int]:
        """Move unlocked saves to Restore Bin; skip protected Favorites/Locked safely. Returns (deleted, skipped)."""
        deleted = 0
        skipped = 0
        for sid in save_ids:
            try:
                self.soft_delete(sid)
                deleted += 1
            except ProtectedSaveError:
                skipped += 1
        return deleted, skipped

    def get_story_timeline(self) -> List[Dict]:
        """
        Build a chronological Story Progression Timeline from archived saves, highlighting
        each unique mission/completion milestone along with deltas from the previous milestone.
        """
        records = self.db.list_saves(include_deleted=False, sort_by="oldest")
        timeline: List[Dict] = []
        seen_sig: set[tuple[str, Optional[float]]] = set()
        prev_rec: Optional[SaveRecord] = None

        for rec in records:
            clean_mission = (rec.mission_name or rec.custom_name).replace("(Autosave)", "").strip()
            pct_round = round(rec.completion_pct, 2) if rec.completion_pct is not None else None
            sig = (clean_mission.lower(), pct_round)
            if sig in seen_sig and not rec.is_favorite and "Milestone" not in rec.tags:
                continue
            seen_sig.add(sig)

            pct_delta = (
                round(rec.completion_pct - prev_rec.completion_pct, 2)
                if (prev_rec and rec.completion_pct is not None and prev_rec.completion_pct is not None)
                else None
            )
            money_delta = (
                rec.money - prev_rec.money
                if (prev_rec and rec.money is not None and prev_rec.money is not None)
                else None
            )
            play_delta = (
                rec.playtime_seconds - prev_rec.playtime_seconds
                if (prev_rec and rec.playtime_seconds is not None and prev_rec.playtime_seconds is not None)
                else None
            )
            timeline.append(
                {
                    "record": rec,
                    "mission": clean_mission or "Unknown Mission",
                    "completion_delta": pct_delta,
                    "money_delta": money_delta,
                    "playtime_delta": play_delta,
                }
            )
            prev_rec = rec

        timeline.reverse()  # Most recent milestone at top
        return timeline

    def inspect_live_slots(self, save_root: Optional[Path] = None) -> List[Dict]:
        """Read-only summary of what is currently live in GTA 6's active save directory."""
        root = save_root or self.active_save_root
        if not root or not root.exists():
            return []
        live_items = scan_live_saves(root, self.config.auto_archive_profile_containers)
        out: List[Dict] = []
        for item in live_items:
            parsed = {}
            if self.parser_fn is not None:
                try:
                    parsed = self.parser_fn(item.source_path, item.source_type) or {}
                except Exception:
                    parsed = {}
            try:
                _, live_hash, total_sz = hash_directory_bundle(item.source_path) if item.source_type == "vodka_container" else ([], "", item.source_path.stat().st_size)
            except Exception:
                live_hash, total_sz = "", 0
            archived = bool(live_hash and self.db.find_by_hash_and_slot(live_hash, item.slot_id))
            out.append(
                {
                    "slot_id": item.slot_id,
                    "version": item.container_version,
                    "mission": parsed.get("mission_name") or item.slot_id,
                    "completion_pct": parsed.get("completion_pct"),
                    "money": parsed.get("money"),
                    "location": parsed.get("in_game_location") or "",
                    "size_bytes": total_sz,
                    "is_archived": archived,
                }
            )
        return out
