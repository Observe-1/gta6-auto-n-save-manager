"""Sidecar SQLite metadata store for GTA 6 Enhanced Save Manager.

Raw binary save files are NEVER modified; all custom names, notes, tags,
favorite/lock flags, checksums, and Restore Bin records live exclusively here.
"""
from __future__ import annotations

import json
import sqlite3
import threading
from datetime import datetime, timedelta, timezone
from pathlib import Path
from typing import Any, Dict, List, Optional

from core.models import SaveFileEntry, SaveRecord


SCHEMA_SQL = """
CREATE TABLE IF NOT EXISTS saves (
    id TEXT PRIMARY KEY,
    slot_number INTEGER NOT NULL UNIQUE,
    custom_name TEXT NOT NULL,
    original_slot_id TEXT NOT NULL,
    container_dir_name TEXT NOT NULL DEFAULT '',
    container_version TEXT NOT NULL DEFAULT '',
    profile_rel_path TEXT NOT NULL DEFAULT '',
    source_type TEXT NOT NULL DEFAULT 'vodka_container',
    category TEXT NOT NULL,
    created_at TEXT NOT NULL,
    save_timestamp TEXT NOT NULL,
    size_bytes INTEGER NOT NULL DEFAULT 0,
    bundle_sha256 TEXT NOT NULL,
    checksum_status TEXT NOT NULL DEFAULT 'Verified',
    archive_rel_path TEXT NOT NULL,
    files_json TEXT NOT NULL DEFAULT '[]',
    notes TEXT NOT NULL DEFAULT '',
    tags_json TEXT NOT NULL DEFAULT '[]',
    is_favorite INTEGER NOT NULL DEFAULT 0,
    is_locked INTEGER NOT NULL DEFAULT 0,
    is_deleted INTEGER NOT NULL DEFAULT 0,
    deleted_at TEXT,
    mission_name TEXT NOT NULL DEFAULT '',
    completion_pct REAL,
    playtime_seconds INTEGER,
    money INTEGER,
    in_game_location TEXT NOT NULL DEFAULT '',
    extra_meta_json TEXT NOT NULL DEFAULT '{}'
);

CREATE INDEX IF NOT EXISTS idx_saves_category ON saves(category);
CREATE INDEX IF NOT EXISTS idx_saves_deleted ON saves(is_deleted);
CREATE INDEX IF NOT EXISTS idx_saves_favorite ON saves(is_favorite);
CREATE INDEX IF NOT EXISTS idx_saves_hash ON saves(bundle_sha256);

CREATE TABLE IF NOT EXISTS meta_kv (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL
);
"""


class MetadataDatabase:
    """Thread-safe SQLite sidecar store for SaveRecord entries."""

    def __init__(self, db_path: Path):
        self.db_path = db_path
        self.db_path.parent.mkdir(parents=True, exist_ok=True)
        self._lock = threading.RLock()
        self._conn = sqlite3.connect(str(self.db_path), check_same_thread=False)
        self._conn.row_factory = sqlite3.Row
        with self._lock:
            self._conn.execute("PRAGMA journal_mode=WAL;")
            self._conn.execute("PRAGMA foreign_keys=ON;")
            self._conn.executescript(SCHEMA_SQL)
            self._conn.commit()

    def close(self) -> None:
        with self._lock:
            self._conn.close()

    def next_slot_number(self) -> int:
        """Monotonically increasing slot number (#001, #002, ...) persisted even across deletes."""
        with self._lock:
            row = self._conn.execute(
                "SELECT value FROM meta_kv WHERE key = 'last_slot_number'"
            ).fetchone()
            stored = int(row["value"]) if row else 0
            max_row = self._conn.execute(
                "SELECT COALESCE(MAX(slot_number), 0) AS m FROM saves"
            ).fetchone()
            nxt = max(stored, int(max_row["m"])) + 1
            self._conn.execute(
                "INSERT INTO meta_kv(key, value) VALUES('last_slot_number', ?) "
                "ON CONFLICT(key) DO UPDATE SET value = excluded.value",
                (str(nxt),),
            )
            self._conn.commit()
            return nxt

    @staticmethod
    def _row_to_record(row: sqlite3.Row) -> SaveRecord:
        files_raw = json.loads(row["files_json"] or "[]")
        files = [SaveFileEntry(**f) for f in files_raw]
        tags = json.loads(row["tags_json"] or "[]")
        extra = json.loads(row["extra_meta_json"] or "{}")
        return SaveRecord(
            id=row["id"],
            slot_number=int(row["slot_number"]),
            custom_name=row["custom_name"],
            original_slot_id=row["original_slot_id"],
            container_dir_name=row["container_dir_name"] or "",
            container_version=row["container_version"] or "",
            profile_rel_path=row["profile_rel_path"] or "",
            source_type=row["source_type"] or "vodka_container",
            category=row["category"],
            created_at=row["created_at"],
            save_timestamp=row["save_timestamp"],
            size_bytes=int(row["size_bytes"]),
            bundle_sha256=row["bundle_sha256"],
            checksum_status=row["checksum_status"],
            archive_rel_path=row["archive_rel_path"],
            files=files,
            notes=row["notes"] or "",
            tags=tags,
            is_favorite=bool(row["is_favorite"]),
            is_locked=bool(row["is_locked"]),
            is_deleted=bool(row["is_deleted"]),
            deleted_at=row["deleted_at"],
            mission_name=row["mission_name"] or "",
            completion_pct=row["completion_pct"],
            playtime_seconds=row["playtime_seconds"],
            money=row["money"],
            in_game_location=row["in_game_location"] or "",
            extra_meta=extra,
        )

    def insert(self, rec: SaveRecord) -> None:
        with self._lock:
            self._conn.execute(
                """
                INSERT INTO saves (
                    id, slot_number, custom_name, original_slot_id,
                    container_dir_name, container_version, profile_rel_path, source_type,
                    category, created_at, save_timestamp, size_bytes,
                    bundle_sha256, checksum_status, archive_rel_path, files_json,
                    notes, tags_json, is_favorite, is_locked, is_deleted, deleted_at,
                    mission_name, completion_pct, playtime_seconds, money,
                    in_game_location, extra_meta_json
                ) VALUES (
                    ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?,
                    ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?
                )
                """,
                (
                    rec.id,
                    rec.slot_number,
                    rec.custom_name,
                    rec.original_slot_id,
                    rec.container_dir_name,
                    rec.container_version,
                    rec.profile_rel_path,
                    rec.source_type,
                    rec.category,
                    rec.created_at,
                    rec.save_timestamp,
                    rec.size_bytes,
                    rec.bundle_sha256,
                    rec.checksum_status,
                    rec.archive_rel_path,
                    json.dumps([f.__dict__ for f in rec.files]),
                    rec.notes,
                    json.dumps(rec.tags),
                    int(rec.is_favorite),
                    int(rec.is_locked),
                    int(rec.is_deleted),
                    rec.deleted_at,
                    rec.mission_name,
                    rec.completion_pct,
                    rec.playtime_seconds,
                    rec.money,
                    rec.in_game_location,
                    json.dumps(rec.extra_meta),
                ),
            )
            self._conn.commit()

    def update(self, rec: SaveRecord) -> None:
        with self._lock:
            self._conn.execute(
                """
                UPDATE saves SET
                    custom_name = ?, category = ?, checksum_status = ?,
                    notes = ?, tags_json = ?, is_favorite = ?, is_locked = ?,
                    is_deleted = ?, deleted_at = ?, archive_rel_path = ?,
                    mission_name = ?, completion_pct = ?, playtime_seconds = ?,
                    money = ?, in_game_location = ?, extra_meta_json = ?
                WHERE id = ?
                """,
                (
                    rec.custom_name,
                    rec.category,
                    rec.checksum_status,
                    rec.notes,
                    json.dumps(rec.tags),
                    int(rec.is_favorite),
                    int(rec.is_locked),
                    int(rec.is_deleted),
                    rec.deleted_at,
                    rec.archive_rel_path,
                    rec.mission_name,
                    rec.completion_pct,
                    rec.playtime_seconds,
                    rec.money,
                    rec.in_game_location,
                    json.dumps(rec.extra_meta),
                    rec.id,
                ),
            )
            self._conn.commit()

    def get(self, save_id: str) -> Optional[SaveRecord]:
        with self._lock:
            row = self._conn.execute(
                "SELECT * FROM saves WHERE id = ?", (save_id,)
            ).fetchone()
            return self._row_to_record(row) if row else None

    def delete_permanently(self, save_id: str) -> None:
        with self._lock:
            self._conn.execute("DELETE FROM saves WHERE id = ?", (save_id,))
            self._conn.commit()

    def find_by_hash_and_slot(
        self, bundle_sha256: str, original_slot_id: str, include_deleted: bool = False
    ) -> Optional[SaveRecord]:
        with self._lock:
            sql = "SELECT * FROM saves WHERE bundle_sha256 = ? AND original_slot_id = ?"
            params: List[Any] = [bundle_sha256, original_slot_id]
            if not include_deleted:
                sql += " AND is_deleted = 0"
            sql += " ORDER BY created_at DESC LIMIT 1"
            row = self._conn.execute(sql, params).fetchone()
            return self._row_to_record(row) if row else None

    def latest_for_slot(self, original_slot_id: str) -> Optional[SaveRecord]:
        with self._lock:
            row = self._conn.execute(
                """
                SELECT * FROM saves
                WHERE original_slot_id = ? AND is_deleted = 0
                ORDER BY save_timestamp DESC, created_at DESC
                LIMIT 1
                """,
                (original_slot_id,),
            ).fetchone()
            return self._row_to_record(row) if row else None

    def list_saves(
        self,
        *,
        include_deleted: bool = False,
        only_deleted: bool = False,
        category: Optional[str] = None,
        favorites_only: bool = False,
        tag: Optional[str] = None,
        search_query: str = "",
        sort_by: str = "newest",
        pin_favorites: bool = False,
    ) -> List[SaveRecord]:
        clauses: List[str] = []
        params: List[Any] = []

        if only_deleted:
            clauses.append("is_deleted = 1")
        elif not include_deleted:
            clauses.append("is_deleted = 0")

        if category and category != "All":
            clauses.append("category = ?")
            params.append(category)

        if favorites_only:
            clauses.append("is_favorite = 1")

        where_sql = ("WHERE " + " AND ".join(clauses)) if clauses else ""

        sort_map = {
            "newest": "save_timestamp DESC, created_at DESC, slot_number DESC",
            "oldest": "save_timestamp ASC, created_at ASC, slot_number ASC",
            "playtime": "COALESCE(playtime_seconds, -1) DESC, save_timestamp DESC",
            "completion": "COALESCE(completion_pct, -1.0) DESC, save_timestamp DESC",
            "slot_desc": "slot_number DESC",
            "slot_asc": "slot_number ASC",
            "name": "LOWER(custom_name) ASC",
            "deleted_newest": "deleted_at DESC",
        }
        order_expr = sort_map.get(sort_by, sort_map["newest"])
        if pin_favorites and not only_deleted:
            order_expr = f"is_favorite DESC, {order_expr}"

        with self._lock:
            rows = self._conn.execute(
                f"SELECT * FROM saves {where_sql} ORDER BY {order_expr}",
                params,
            ).fetchall()

        records = [self._row_to_record(r) for r in rows]

        if tag and tag != "All":
            tag_low = tag.lower()
            records = [r for r in records if any(t.lower() == tag_low for t in r.tags)]

        q = (search_query or "").strip().lower()
        if q:
            def matches(r: SaveRecord) -> bool:
                hay = " ".join([
                    r.slot_label,
                    r.custom_name,
                    r.original_slot_id,
                    r.category,
                    r.mission_name,
                    r.notes,
                    r.in_game_location,
                    " ".join(r.tags),
                ]).lower()
                return q in hay
            records = [r for r in records if matches(r)]

        return records

    def list_evictable_autosaves(self, category_value: str) -> List[SaveRecord]:
        """Return unlocked, non-favorite rotating autosaves ordered oldest-first."""
        with self._lock:
            rows = self._conn.execute(
                """
                SELECT * FROM saves
                WHERE is_deleted = 0
                  AND category = ?
                  AND is_favorite = 0
                  AND is_locked = 0
                ORDER BY created_at ASC, slot_number ASC
                """,
                (category_value,),
            ).fetchall()
        return [self._row_to_record(r) for r in rows]

    def list_expired_restore_bin(self, max_days: int, max_items: int) -> List[SaveRecord]:
        """Identify deleted records past retention age or exceeding max count."""
        with self._lock:
            rows = self._conn.execute(
                """
                SELECT * FROM saves
                WHERE is_deleted = 1
                ORDER BY COALESCE(deleted_at, created_at) DESC
                """
            ).fetchall()
        deleted = [self._row_to_record(r) for r in rows]
        cutoff = datetime.now(timezone.utc) - timedelta(days=max_days)
        expired: List[SaveRecord] = []
        for idx, rec in enumerate(deleted):
            too_many = idx >= max_items
            too_old = False
            if rec.deleted_at:
                try:
                    dt = datetime.fromisoformat(rec.deleted_at.replace("Z", "+00:00"))
                    if dt.tzinfo is None:
                        dt = dt.replace(tzinfo=timezone.utc)
                    too_old = dt < cutoff
                except ValueError:
                    too_old = False
            if too_many or too_old:
                expired.append(rec)
        return expired

    def export_sidecar_json(self, output_path: Path) -> None:
        """Write a human-readable JSON snapshot of all metadata records."""
        records = self.list_saves(include_deleted=True)
        payload = {
            "schema_version": 1,
            "exported_at": datetime.now(timezone.utc).isoformat(),
            "records": [r.to_dict() for r in records],
        }
        tmp = output_path.with_suffix(".tmp")
        tmp.write_text(json.dumps(payload, indent=2), encoding="utf-8")
        tmp.replace(output_path)
