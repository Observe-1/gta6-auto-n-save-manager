"""Global keyboard hotkey (F2 / optional F8) and XInput controller combo (LB + D-Pad Down) watcher."""
from __future__ import annotations

import ctypes
import logging
import threading
import time
from typing import Callable, Optional

logger = logging.getLogger("gta6_save_manager.hotkeys")

VK_MAP = {
    "F1": 0x70,
    "F2": 0x71,
    "F3": 0x72,
    "F4": 0x73,
    "F5": 0x74,
    "F6": 0x75,
    "F7": 0x76,
    "F8": 0x77,
    "F12": 0x7B,
    "INSERT": 0x2D,
    "HOME": 0x24,
}

XINPUT_GAMEPAD_DPAD_DOWN = 0x0002
XINPUT_GAMEPAD_LEFT_SHOULDER = 0x0100
COMBO_MASK = XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_DPAD_DOWN


class XINPUT_GAMEPAD(ctypes.Structure):
    _fields_ = [
        ("wButtons", ctypes.c_ushort),
        ("bLeftTrigger", ctypes.c_ubyte),
        ("bRightTrigger", ctypes.c_ubyte),
        ("sThumbLX", ctypes.c_short),
        ("sThumbLY", ctypes.c_short),
        ("sThumbRX", ctypes.c_short),
        ("sThumbRY", ctypes.c_short),
    ]


class XINPUT_STATE(ctypes.Structure):
    _fields_ = [
        ("dwPacketNumber", ctypes.c_uint32),
        ("Gamepad", XINPUT_GAMEPAD),
    ]


def _load_xinput():
    for dll_name in ("xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"):
        try:
            return ctypes.windll.LoadLibrary(dll_name)
        except OSError:
            continue
    return None


class OverlayHotkeyListener:
    """
    Lightweight non-intrusive background listener for:
      - Keyboard hotkey (default F2) -> toggle In-Game Overlay
      - Optional Autosave toggle hotkey (F8) -> toggle Timed Autosave On/Off
      - XInput controller combo (LB + D-Pad Down) -> toggle In-Game Overlay
    Uses edge-triggered polling at ~25 Hz (virtually 0% CPU) and never injects hooks into vodka.exe.
    """

    def __init__(
        self,
        *,
        on_toggle_overlay: Callable[[], None],
        on_toggle_autosave: Optional[Callable[[], None]] = None,
        overlay_hotkey: str = "F2",
        autosave_hotkey: str = "F8",
        enable_controller_combo: bool = True,
    ):
        self._on_toggle_overlay = on_toggle_overlay
        self._on_toggle_autosave = on_toggle_autosave
        self._overlay_vk = VK_MAP.get(overlay_hotkey.upper(), 0x71)
        self._autosave_vk = VK_MAP.get(autosave_hotkey.upper(), 0x77)
        self._enable_controller = enable_controller_combo

        self._user32 = ctypes.windll.user32
        self._xinput = _load_xinput()
        self._stop = threading.Event()
        self._thread: Optional[threading.Thread] = None

    def set_overlay_hotkey(self, key_name: str) -> None:
        self._overlay_vk = VK_MAP.get(key_name.upper(), 0x71)

    def set_controller_enabled(self, enabled: bool) -> None:
        self._enable_controller = bool(enabled)

    def start(self) -> None:
        if self._thread and self._thread.is_alive():
            return
        self._stop.clear()
        self._thread = threading.Thread(target=self._loop, name="OverlayHotkeys", daemon=True)
        self._thread.start()
        logger.info(
            "OverlayHotkeyListener started (overlay_vk=0x%X, xinput=%s)",
            self._overlay_vk,
            self._xinput is not None,
        )

    def stop(self) -> None:
        self._stop.set()
        if self._thread and self._thread.is_alive():
            self._thread.join(timeout=2.0)
        self._thread = None

    def _is_key_down(self, vk: int) -> bool:
        return bool(self._user32.GetAsyncKeyState(vk) & 0x8000)

    def _is_controller_combo_down(self) -> bool:
        if not self._enable_controller or self._xinput is None:
            return False
        state = XINPUT_STATE()
        for idx in range(4):
            try:
                res = self._xinput.XInputGetState(idx, ctypes.byref(state))
                if res == 0 and (state.Gamepad.wButtons & COMBO_MASK) == COMBO_MASK:
                    return True
            except Exception:
                return False
        return False

    def _loop(self) -> None:
        prev_ov = False
        prev_as = False
        prev_pad = False
        last_fire = 0.0

        while not self._stop.is_set():
            now = time.monotonic()
            ov_down = self._is_key_down(self._overlay_vk)
            if ov_down and not prev_ov and (now - last_fire) > 0.35:
                last_fire = now
                try:
                    self._on_toggle_overlay()
                except Exception:
                    logger.exception("Overlay toggle callback error")
            prev_ov = ov_down

            if self._on_toggle_autosave is not None:
                as_down = self._is_key_down(self._autosave_vk)
                if as_down and not prev_as and (now - last_fire) > 0.35:
                    last_fire = now
                    try:
                        self._on_toggle_autosave()
                    except Exception:
                        logger.exception("Autosave hotkey callback error")
                prev_as = as_down

            pad_down = self._is_controller_combo_down()
            if pad_down and not prev_pad and (now - last_fire) > 0.45:
                last_fire = now
                try:
                    self._on_toggle_overlay()
                except Exception:
                    logger.exception("Controller combo callback error")
            prev_pad = pad_down

            self._stop.wait(0.04)
