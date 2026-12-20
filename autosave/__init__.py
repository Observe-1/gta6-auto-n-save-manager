"""Configurable Timed Autosave Engine package."""
from autosave.engine import AUTOSAVE_PRESET_MINUTES, AutosaveEvent, TimedAutosaveEngine
from autosave.safe_mode_trigger import MenuAutomationTrigger
from autosave.trigger import AutosaveState, IAutosaveTrigger, TriggerResult

__all__ = [
    "AUTOSAVE_PRESET_MINUTES",
    "AutosaveEvent",
    "AutosaveState",
    "IAutosaveTrigger",
    "TriggerResult",
    "MenuAutomationTrigger",
    "TimedAutosaveEngine",
]
