"""Abstract IAutosaveTrigger interface and Autosave state machine models."""
from __future__ import annotations

from abc import ABC, abstractmethod
from dataclasses import dataclass
from enum import Enum
from typing import Optional


class AutosaveState(str, Enum):
    DISABLED = "Disabled"
    IDLE = "Idle (Silent Background)"
    WARNING = "Countdown Notice"
    WAITING_SAFE = "Preparing Silent Save"
    SAVING = "Saving Silently"
    SKIPPED_BUSY = "Paused (Game Offline)"


@dataclass
class TriggerResult:
    """Outcome of a single autosave trigger attempt."""
    success: bool
    skipped_busy: bool = False
    message: str = ""
    backend_name: str = ""
    save_detected_on_disk: bool = False


class IAutosaveTrigger(ABC):
    """
    Abstraction over autosave execution backends:
      - MenuAutomationTrigger (Phase 3 Safe Mode, default)
      - VodkaHookTrigger (Phase 4 Silent C++ DLL Hook, optional with fallback)
    """

    @property
    @abstractmethod
    def backend_id(self) -> str:
        """Stable identifier: 'safe_mode' or 'silent_hook'."""

    @property
    @abstractmethod
    def display_name(self) -> str:
        """Human-readable label shown in UI and overlay."""

    @abstractmethod
    def is_available(self) -> tuple[bool, str]:
        """Return (available, reason). If False, engine falls back cleanly to Safe Mode."""

    @abstractmethod
    def can_trigger_now(self) -> tuple[bool, str]:
        """Check whether the game is running, focused (if required), and in a safe state."""

    @abstractmethod
    def trigger_save(
        self,
        *,
        dedicated_slot_index: int = 14,
        wait_for_disk_change_fn: Optional[callable] = None,
    ) -> TriggerResult:
        """Execute one save attempt and report whether it succeeded or was safely skipped."""
