"""Read-only Save Info parser package."""
from parser.asav_parser import VodkaAsavParser
from parser.diff import SaveDiffRow, SaveDiffSummary, compare_saves
from parser.generic_parser import CompositeSaveParser, GenericSaveParser, create_default_parser
from parser.interface import UNAVAILABLE_LABEL, ISaveParser, SaveInfoSnapshot

__all__ = [
    "UNAVAILABLE_LABEL",
    "ISaveParser",
    "SaveInfoSnapshot",
    "VodkaAsavParser",
    "GenericSaveParser",
    "CompositeSaveParser",
    "create_default_parser",
    "SaveDiffRow",
    "SaveDiffSummary",
    "compare_saves",
]
