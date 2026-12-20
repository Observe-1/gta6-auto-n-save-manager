"""ISaveParser interface and structured read-only SaveInfoSnapshot model."""
from __future__ import annotations

from abc import ABC, abstractmethod
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Dict, List, Optional

UNAVAILABLE_LABEL = "Unavailable for this build"


@dataclass
class SaveInfoSnapshot:
    """
    Read-only snapshot returned by ISaveParser.
    Fields that cannot be extracted from the current binary build remain None
    and render gracefully as 'Unavailable for this build'.
    """
    parser_name: str
    format_label: str = UNAVAILABLE_LABEL
    is_encrypted_payload: bool = False
    is_autosave: Optional[bool] = None
    slot_index: Optional[int] = None
    container_slot_name: Optional[str] = None
    save_timestamp: Optional[str] = None          # ISO-8601 UTC
    # Gameplay fields
    mission_name: Optional[str] = None
    chapter_or_mission: Optional[str] = None
    completion_pct: Optional[float] = None
    money: Optional[int] = None
    in_game_location: Optional[str] = None
    playtime_seconds: Optional[int] = None
    wanted_status: Optional[str] = None
    garage_vehicles: Optional[List[str]] = None
    outfit_loadout: Optional[str] = None
    # Technical header metadata
    asav_version: Optional[int] = None
    save_type_label: Optional[str] = None
    compressed_size: Optional[int] = None
    uncompressed_size: Optional[int] = None
    internal_checksum_hex: Optional[str] = None
    progress_flags_hex: Optional[str] = None
    header_hash_hex: Optional[str] = None
    parse_warnings: List[str] = field(default_factory=list)
    raw_fields: Dict[str, Any] = field(default_factory=dict)

    def format_playtime(self) -> str:
        if self.playtime_seconds is None:
            return UNAVAILABLE_LABEL
        hrs = self.playtime_seconds // 3600
        mins = (self.playtime_seconds % 3600) // 60
        secs = self.playtime_seconds % 60
        return f"{hrs}h {mins:02d}m {secs:02d}s"

    def format_money(self) -> str:
        if self.money is None:
            return UNAVAILABLE_LABEL
        return f"${self.money:,}"

    def format_completion(self) -> str:
        if self.completion_pct is None:
            return UNAVAILABLE_LABEL
        return f"{self.completion_pct:.2f}%"

    def format_garage(self) -> str:
        if self.garage_vehicles is None:
            return UNAVAILABLE_LABEL
        if not self.garage_vehicles:
            return "None"
        return ", ".join(self.garage_vehicles)

    def to_manager_dict(self) -> Dict[str, Any]:
        """Extract quick-cache fields stored in sidecar SQLite for fast sorting/filtering."""
        return {
            "is_autosave": self.is_autosave,
            "save_timestamp": self.save_timestamp,
            "mission_name": self.mission_name or "",
            "completion_pct": self.completion_pct,
            "playtime_seconds": self.playtime_seconds,
            "money": self.money,
            "in_game_location": self.in_game_location or "",
            "extra_meta": {
                "parser_name": self.parser_name,
                "format_label": self.format_label,
                "is_encrypted_payload": self.is_encrypted_payload,
                "slot_index": self.slot_index,
                "asav_version": self.asav_version,
                "save_type_label": self.save_type_label,
                "compressed_size": self.compressed_size,
                "uncompressed_size": self.uncompressed_size,
                "internal_checksum_hex": self.internal_checksum_hex,
                "progress_flags_hex": self.progress_flags_hex,
                "wanted_status": self.wanted_status,
                "garage_vehicles": self.garage_vehicles,
                "outfit_loadout": self.outfit_loadout,
            },
        }


class ISaveParser(ABC):
    """Modular read-only parser interface for GTA 6 saves."""

    @property
    @abstractmethod
    def name(self) -> str:
        """Human-readable parser identifier."""

    @abstractmethod
    def can_parse(self, path: Path, source_type: str = "vodka_container") -> bool:
        """Return True if this parser recognizes the save file or container folder."""

    @abstractmethod
    def parse(self, path: Path, source_type: str = "vodka_container") -> SaveInfoSnapshot:
        """Parse metadata read-only; never raise on unknown/future binary layouts."""
