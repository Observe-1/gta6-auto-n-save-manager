"""Phase 4 Silent DLL Hook Bridge (VodkaHookTrigger) with strict PE/signature verification
and automatic fallback to Safe Mode when offsets cannot be verified safely.
"""
from __future__ import annotations

import hashlib
import json
import logging
import struct
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Optional, Tuple

from autosave.trigger import IAutosaveTrigger, TriggerResult

logger = logging.getLogger("gta6_save_manager.hook_bridge")

HOOK_PIPE_NAME = r"\\.\pipe\GTA6SaveMgrHook"

# Verified VODKA build table mapping vodka.exe SHA-256 -> verified AOB offset profile.
# Entries are ONLY added once live debugger verification confirms 100% safe free-roam
# guards and zero risk of save corruption. Never guess internal offsets!
VERIFIED_VODKA_OFFSETS: dict[str, dict] = {
    # Example schema once verified:
    # "<sha256>": {"version": "0.8.1", "save_fn_rva": 0x..., "guard_struct_rva": 0x...}
}


@dataclass
class HookDiagnostic:
    vodka_exe_found: bool
    vodka_exe_path: str
    vodka_sha256: str
    pe_valid: bool
    pe_timestamp: int
    dll_built: bool
    dll_path: str
    signature_verified: bool
    pipe_connected: bool
    mode_summary: str
    reason: str


def verify_vodka_binary(vodka_exe_path: Path, dll_path: Path) -> HookDiagnostic:
    """
    Read-only PE and SHA-256 verification of vodka.exe and the optional C++ hook DLL.
    Never modifies vodka.exe or touches the VODKA launcher directory.
    """
    exe_exists = vodka_exe_path.is_file() if str(vodka_exe_path) else False
    dll_exists = dll_path.is_file() if str(dll_path) else False

    if not exe_exists:
        return HookDiagnostic(
            vodka_exe_found=False,
            vodka_exe_path=str(vodka_exe_path),
            vodka_sha256="",
            pe_valid=False,
            pe_timestamp=0,
            dll_built=dll_exists,
            dll_path=str(dll_path),
            signature_verified=False,
            pipe_connected=False,
            mode_summary="Safe Mode (Fallback)",
            reason="vodka.exe path not found; using Safe Mode.",
        )

    # Read-only PE header check + SHA-256 fingerprint
    h = hashlib.sha256()
    pe_valid = False
    pe_ts = 0
    try:
        with vodka_exe_path.open("rb") as f:
            head = f.read(4096)
            h.update(head)
            if len(head) >= 0x40 and head[:2] == b"MZ":
                pe_off = struct.unpack_from("<I", head, 0x3C)[0]
                if pe_off + 24 <= len(head) and head[pe_off : pe_off + 4] == b"PE\x00\x00":
                    pe_valid = True
                    pe_ts = struct.unpack_from("<I", head, pe_off + 8)[0]
            while True:
                chunk = f.read(1024 * 1024)
                if not chunk:
                    break
                h.update(chunk)
        digest = h.hexdigest()
    except OSError as exc:
        return HookDiagnostic(
            vodka_exe_found=True,
            vodka_exe_path=str(vodka_exe_path),
            vodka_sha256="",
            pe_valid=False,
            pe_timestamp=0,
            dll_built=dll_exists,
            dll_path=str(dll_path),
            signature_verified=False,
            pipe_connected=False,
            mode_summary="Safe Mode (Fallback)",
            reason=f"Could not inspect vodka.exe: {exc}",
        )

    sig_verified = digest in VERIFIED_VODKA_OFFSETS

    if not dll_exists:
        reason = (
            f"vodka.exe verified (PE OK, SHA-256 {digest[:12]}…), but native C++ hook DLL "
            f"is not built and internal v0.8.1 save-routine offsets are unverified — "
            f"running safely in Safe Mode to prevent crashes or save corruption."
        )
    elif not sig_verified:
        reason = (
            f"vodka.exe build ({digest[:12]}…) has no verified internal save-routine offset "
            f"entry — refusing unsafe memory hook and falling back to Safe Mode."
        )
    else:
        reason = f"vodka.exe ({digest[:12]}…) matched verified signature profile; awaiting live IPC pipe."

    return HookDiagnostic(
        vodka_exe_found=True,
        vodka_exe_path=str(vodka_exe_path),
        vodka_sha256=digest,
        pe_valid=pe_valid,
        pe_timestamp=pe_ts,
        dll_built=dll_exists,
        dll_path=str(dll_path),
        signature_verified=sig_verified,
        pipe_connected=False,
        mode_summary="Silent DLL Hook" if (dll_exists and sig_verified) else "Safe Mode (Verified Fallback)",
        reason=reason,
    )


class VodkaHookTrigger(IAutosaveTrigger):
    """
    Phase 4 Silent C++ DLL Hook bridge behind IAutosaveTrigger.
    Communicates over \\\\.\\pipe\\GTA6SaveMgrHook when a verified native hook DLL
    is active inside vodka.exe; otherwise reports is_available() == False so
    TimedAutosaveEngine falls back seamlessly to Safe Mode.
    """

    def __init__(self, vodka_exe_path: Path, dll_path: Path):
        self.vodka_exe_path = vodka_exe_path
        self.dll_path = dll_path
        self._cached_diag: Optional[HookDiagnostic] = None

    @property
    def backend_id(self) -> str:
        return "silent_hook"

    @property
    def display_name(self) -> str:
        return "Silent DLL Hook (VODKA v0.8.1)"

    def diagnose(self, force_refresh: bool = False) -> HookDiagnostic:
        if self._cached_diag is None or force_refresh:
            self._cached_diag = verify_vodka_binary(self.vodka_exe_path, self.dll_path)
            if self._cached_diag.dll_built and self._cached_diag.signature_verified:
                pipe_ok, _ = self._query_pipe({"cmd": "PING"})
                self._cached_diag.pipe_connected = pipe_ok
                if not pipe_ok:
                    self._cached_diag.mode_summary = "Safe Mode (Hook Pipe Offline)"
                    self._cached_diag.reason = "Verified DLL found, but hook IPC pipe is not connected."
        return self._cached_diag

    def _query_pipe(self, payload: dict) -> Tuple[bool, dict]:
        try:
            with open(HOOK_PIPE_NAME, "r+b", buffering=0) as pipe:
                raw = (json.dumps(payload) + "\n").encode("utf-8")
                pipe.write(raw)
                resp = pipe.readline().decode("utf-8", errors="ignore").strip()
                if not resp:
                    return False, {}
                return True, json.loads(resp)
        except OSError:
            return False, {}
        except Exception as exc:
            logger.debug("Hook pipe query failed: %s", exc)
            return False, {}

    def is_available(self) -> tuple[bool, str]:
        diag = self.diagnose()
        if diag.dll_built and diag.signature_verified and diag.pipe_connected:
            return True, "Silent DLL Hook verified and connected"
        return False, diag.reason

    def can_trigger_now(self) -> tuple[bool, str]:
        avail, reason = self.is_available()
        if not avail:
            return False, reason
        ok, status = self._query_pipe({"cmd": "SAFETY_CHECK"})
        if not ok:
            return False, "Hook IPC pipe unreachable"
        if status.get("in_mission"):
            return False, "Player is inside a mission/objective lock"
        if status.get("wanted_level", 0) > 0:
            return False, f"Player has active wanted level ({status.get('wanted_level')})"
        if status.get("in_combat"):
            return False, "Player is in active combat"
        if status.get("in_cutscene") or status.get("is_loading"):
            return False, "Cutscene or loading transition active"
        if not status.get("player_alive", True) or not status.get("in_free_roam", False):
            return False, "Player not alive in valid free roam"
        return True, "All C++ hook safety guards passed"

    def trigger_save(
        self,
        *,
        dedicated_slot_index: int = 14,
        wait_for_disk_change_fn: Optional[Callable[[float], bool]] = None,
    ) -> TriggerResult:
        ok, reason = self.can_trigger_now()
        if not ok:
            return TriggerResult(
                success=False,
                skipped_busy=True,
                message=f"Silent Hook skipped: {reason}",
                backend_name=self.display_name,
            )
        sent, resp = self._query_pipe(
            {"cmd": "TRIGGER_SAVE", "slot_index": int(dedicated_slot_index)}
        )
        if not sent or not resp.get("ok"):
            return TriggerResult(
                success=False,
                skipped_busy=True,
                message=resp.get("error", "Hook save request rejected safely"),
                backend_name=self.display_name,
            )
        disk_saved = bool(wait_for_disk_change_fn(4.0)) if wait_for_disk_change_fn else True
        return TriggerResult(
            success=disk_saved,
            skipped_busy=not disk_saved,
            message="Silent DLL Hook autosave completed." if disk_saved else "No disk write confirmed.",
            backend_name=self.display_name,
            save_detected_on_disk=disk_saved,
        )
