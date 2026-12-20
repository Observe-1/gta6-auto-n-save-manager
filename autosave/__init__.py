"""Configurable 100% Silent Background Timed Autosave Engine package."""
from autosave.engine import AUTOSAVE_PRESET_MINUTES, AutosaveEvent, TimedAutosaveEngine
from autosave.silent_triggers import SilentBackgroundArchiverTrigger, ViseSilentNativeTrigger
from autosave.trigger import AutosaveState, IAutosaveTrigger, TriggerResult

__all__ = [
    "AUTOSAVE_PRESET_MINUTES",
    "AutosaveEvent",
    "AutosaveState",
    "IAutosaveTrigger",
    "TriggerResult",
    "SilentBackgroundArchiverTrigger",
    "ViseSilentNativeTrigger",
    "TimedAutosaveEngine",
]
