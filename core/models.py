"""Data models and enums for GTA 6 Enhanced Save Manager."""
from __future__ import annotations

from dataclasses import dataclass, field, asdict
from enum import Enum
from typing import Any, Dict, List, Optional


class SaveCategory(str, Enum):
    MANUAL = "Manual"
    MISSION_BACKUP = "Mission Backup"
    AUTOSAVE = "Autosave (Rotating)"
    PRE_SWAP = "Pre-Swap Backup"
    IMPORTED = "Imported"


class ChecksumStatus(str, Enum):
    VERIFIED = "Verified"
    MISMATCH = "Mismatch"
    MISSING = "Missing"
    PENDING = "Pending"


DEFAULT_TAG_COLORS: Dict[str, str] = {
    "Story": "#4EA8DE",
    "Free Roam": "#52B788",
    "100% Grind": "#F4A261",
    "Experimental": "#E76F51",
    "Heist Choice": "#B5179E",
    "Milestone": "#FFD166",
}


@dataclass
class SaveFileEntry:
    """One file inside an archived save bundle (e.g., VODKA container blob '0', '1', 'blobs', 'manifest')."""
    relative_path: str
    size_bytes: int
    sha256: str


@dataclass
class SaveRecord:
    """Sidecar metadata record for a single archived save slot."""
    id: str
    slot_number: int                     # Displayed as #001, #002, ...
    custom_name: str
    original_slot_id: str                # e.g., SARC0000, SARC0015, or filename
    container_dir_name: str              # e.g., SARC0000~f3a9b4e1a0576c96 (or "" for flat files)
    container_version: str               # e.g., v7 (or "" for flat files)
    profile_rel_path: str                # e.g., 0009000000000001\00000000-0000-0000-0000-00007952987a
    source_type: str                     # "vodka_container" | "flat_file"
    category: str                        # SaveCategory value
    created_at: str                      # ISO-8601 UTC when archived
    save_timestamp: str                  # ISO-8601 UTC from save file/header
    size_bytes: int
    bundle_sha256: str                   # Combined deterministic SHA-256 of all files
    checksum_status: str                 # ChecksumStatus value
    archive_rel_path: str                # Folder relative to archives/
    files: List[SaveFileEntry] = field(default_factory=list)
    notes: str = ""
    tags: List[str] = field(default_factory=list)
    is_favorite: bool = False
    is_locked: bool = False
    is_deleted: bool = False
    deleted_at: Optional[str] = None
    # Cached quick-sort fields populated by ISaveParser (read-only)
    mission_name: str = ""
    completion_pct: Optional[float] = None
    playtime_seconds: Optional[int] = None
    money: Optional[int] = None
    in_game_location: str = ""
    extra_meta: Dict[str, Any] = field(default_factory=dict)

    @property
    def slot_label(self) -> str:
        return f"#{self.slot_number:03d}"

    @property
    def is_protected(self) -> bool:
        """Favorites and explicitly locked saves cannot be overwritten or deleted without unlocking."""
        return bool(self.is_favorite or self.is_locked)

    def to_dict(self) -> Dict[str, Any]:
        d = asdict(self)
        return d

    @classmethod
    def from_dict(cls, d: Dict[str, Any]) -> "SaveRecord":
        files = [
            f if isinstance(f, SaveFileEntry) else SaveFileEntry(**f)
            for f in d.get("files", [])
        ]
        copy = dict(d)
        copy["files"] = files
        return cls(**copy)


@dataclass
class DetectedEnvironment:
    """Auto-discovered VODKA / LARP runtime and save paths."""
    runtime_name: str = "Unknown"
    vodka_dir: str = ""
    vodka_exe: str = ""
    vodka_launcher_exe: str = ""
    launcher_config_path: str = ""
    game_dir: str = ""
    save_root: str = ""
    profile_save_dir: str = ""
    detected_paths: List[str] = field(default_factory=list)


@dataclass
class SessionRecoveryIssue:
    """Represents a live save state vs. latest archive comparison finding at startup."""
    slot_id: str
    live_path: str
    status: str                          # "ok" | "unarchived_newer" | "corrupt_live" | "archive_mismatch"
    message: str
    live_sha256: str = ""
    archive_id: Optional[str] = None
    archive_sha256: str = ""


@dataclass
class AppConfig:
    """Persistent application configuration stored in data/config.json."""
    active_save_root: str = ""
    custom_save_paths: List[str] = field(default_factory=list)
    vodka_exe_path: str = ""
    autosave_enabled: bool = False
    autosave_interval_minutes: int = 5
    autosave_pool_limit: int = 15
    autosave_backend: str = "silent_background"  # "vise_silent_native" | "silent_background" | "silent_hook"
    autosave_notifications: bool = True
    autosave_sound: bool = False
    autosave_warning_enabled: bool = False
    autosave_warning_seconds: int = 3
    autosave_target_slot_index: int = 14  # Dedicated slot index in pause menu (0-based)
    start_in_game_only: bool = True       # V3 default: in-game menu primary, companion app optional
    last_pre_swap_backup_id: str = ""     # Enables one-click Undo Last Load / Swap
    auto_tag_milestones: bool = True      # Automatically tag first archive of a new mission as Milestone
    restore_bin_max_days: int = 30
    restore_bin_max_items: int = 20
    watcher_enabled: bool = True
    watcher_poll_seconds: float = 2.0
    overlay_hotkey: str = "F2"
    overlay_controller_combo: bool = True
    overlay_opacity: float = 0.90
    auto_archive_profile_containers: bool = False  # Ignore Player/SettingsProfileSettings unless user wants them

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: Dict[str, Any]) -> "AppConfig":
        valid = {k: v for k, v in data.items() if k in cls.__dataclass_fields__}
        return cls(**valid)
