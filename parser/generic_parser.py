"""Fallback generic/JSON parser and modular CompositeSaveParser registry."""
from __future__ import annotations

import json
from datetime import datetime, timezone
from pathlib import Path
from typing import List

from parser.asav_parser import VodkaAsavParser
from parser.interface import ISaveParser, SaveInfoSnapshot


class GenericSaveParser(ISaveParser):
    """
    Graceful fallback parser for unknown/future binary builds or JSON mock saves.
    Never crashes; returns Unavailable for unparseable gameplay fields.
    """

    @property
    def name(self) -> str:
        return "Generic Fallback Parser"

    def can_parse(self, path: Path, source_type: str = "vodka_container") -> bool:
        return path.exists()

    def parse(self, path: Path, source_type: str = "vodka_container") -> SaveInfoSnapshot:
        snap = SaveInfoSnapshot(parser_name=self.name, format_label="Generic / Unrecognized Build")
        target: Path | None = None
        if path.is_file():
            target = path
        elif path.is_dir():
            candidates = [
                p for p in sorted(path.iterdir())
                if p.is_file() and p.name != "_save_manager_sidecar.json"
            ]
            if candidates:
                target = candidates[0]

        if target is None:
            snap.parse_warnings.append("No save payload file found.")
            return snap

        try:
            st = target.stat()
            snap.save_timestamp = datetime.fromtimestamp(st.st_mtime, tz=timezone.utc).strftime(
                "%Y-%m-%dT%H:%M:%SZ"
            )
            raw = target.read_bytes()
            # If the file happens to be JSON (e.g., mock test save), parse nicely
            if raw.lstrip().startswith(b"{"):
                obj = json.loads(raw.decode("utf-8"))
                snap.format_label = "JSON Save Fixture"
                snap.mission_name = obj.get("mission_name")
                snap.chapter_or_mission = obj.get("chapter_or_mission") or snap.mission_name
                if obj.get("completion_pct") is not None:
                    snap.completion_pct = float(obj["completion_pct"])
                if obj.get("money") is not None:
                    snap.money = int(obj["money"])
                snap.in_game_location = obj.get("in_game_location")
                if obj.get("playtime_seconds") is not None:
                    snap.playtime_seconds = int(obj["playtime_seconds"])
                snap.wanted_status = obj.get("wanted_status")
                if isinstance(obj.get("garage_vehicles"), list):
                    snap.garage_vehicles = [str(x) for x in obj["garage_vehicles"]]
                snap.outfit_loadout = obj.get("outfit_loadout")
                snap.is_autosave = obj.get("is_autosave")
            else:
                snap.parse_warnings.append(
                    "Binary format unrecognized for this build; gameplay fields unavailable."
                )
        except Exception as exc:
            snap.parse_warnings.append(f"Fallback parser note: {exc}")

        return snap


class CompositeSaveParser(ISaveParser):
    """Dispatches to the first matching ISaveParser plugin, falling back cleanly."""

    def __init__(self, parsers: List[ISaveParser]):
        self._parsers = list(parsers)

    @property
    def name(self) -> str:
        return "Composite Save Parser"

    def can_parse(self, path: Path, source_type: str = "vodka_container") -> bool:
        return any(p.can_parse(path, source_type) for p in self._parsers)

    def parse(self, path: Path, source_type: str = "vodka_container") -> SaveInfoSnapshot:
        for parser in self._parsers:
            try:
                if parser.can_parse(path, source_type):
                    return parser.parse(path, source_type)
            except Exception as exc:
                # Never allow a plugin crash to break core save management
                fallback = SaveInfoSnapshot(
                    parser_name=parser.name,
                    format_label="Parse Error (Fallback Active)",
                    parse_warnings=[f"Parser {parser.name} failed safely: {exc}"],
                )
                return fallback
        return SaveInfoSnapshot(
            parser_name=self.name,
            parse_warnings=["No parser matched this save."],
        )


def create_default_parser() -> CompositeSaveParser:
    return CompositeSaveParser([VodkaAsavParser(), GenericSaveParser()])
