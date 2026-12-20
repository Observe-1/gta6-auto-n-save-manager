"""Win32 focus detection, SendInput hardware-scancode automation, and audio feedback."""
from __future__ import annotations

import ctypes
import ctypes.wintypes as wt
import logging
import time
from typing import Optional, Tuple

import psutil

logger = logging.getLogger("gta6_save_manager.win32")

TARGET_PROCESS_NAMES = {"vodka.exe", "larp.exe"}

# Virtual-Key constants
VK_ESCAPE = 0x1B
VK_RETURN = 0x0D
VK_UP = 0x26
VK_DOWN = 0x28
VK_LEFT = 0x25
VK_RIGHT = 0x27
VK_LBUTTON = 0x01
VK_RBUTTON = 0x02
VK_W = 0x57
VK_A = 0x41
VK_S = 0x53
VK_D = 0x44
VK_SHIFT = 0x10
VK_SPACE = 0x20

INPUT_KEYBOARD = 1
KEYEVENTF_EXTENDEDKEY = 0x0001
KEYEVENTF_KEYUP = 0x0002
KEYEVENTF_SCANCODE = 0x0008

EXTENDED_VKS = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT}

ULONG_PTR = ctypes.c_uint64 if ctypes.sizeof(ctypes.c_void_p) == 8 else ctypes.c_uint32


class KEYBDINPUT(ctypes.Structure):
    _fields_ = [
        ("wVk", wt.WORD),
        ("wScan", wt.WORD),
        ("dwFlags", wt.DWORD),
        ("time", wt.DWORD),
        ("dwExtraInfo", ULONG_PTR),
    ]


class MOUSEINPUT(ctypes.Structure):
    _fields_ = [
        ("dx", wt.LONG),
        ("dy", wt.LONG),
        ("mouseData", wt.DWORD),
        ("dwFlags", wt.DWORD),
        ("time", wt.DWORD),
        ("dwExtraInfo", ULONG_PTR),
    ]


class HARDWAREINPUT(ctypes.Structure):
    _fields_ = [
        ("uMsg", wt.DWORD),
        ("wParamL", wt.WORD),
        ("wParamH", wt.WORD),
    ]


class _INPUT_UNION(ctypes.Union):
    _fields_ = [("ki", KEYBDINPUT), ("mi", MOUSEINPUT), ("hi", HARDWAREINPUT)]


class INPUT(ctypes.Structure):
    _fields_ = [("type", wt.DWORD), ("union", _INPUT_UNION)]


user32 = ctypes.windll.user32


def find_game_process() -> Optional[Tuple[int, str]]:
    """Return (pid, process_name) if vodka.exe or larp.exe is running, else None."""
    for proc in psutil.process_iter(["pid", "name"]):
        try:
            name = (proc.info.get("name") or "").lower()
            if name in TARGET_PROCESS_NAMES:
                return int(proc.info["pid"]), name
        except (psutil.NoSuchProcess, psutil.AccessDenied):
            continue
    return None


def get_foreground_process() -> Tuple[Optional[int], str, str]:
    """Return (pid, process_name, window_title) of the currently focused Windows foreground window."""
    hwnd = user32.GetForegroundWindow()
    if not hwnd:
        return None, "", ""
    pid = wt.DWORD(0)
    user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
    length = user32.GetWindowTextLengthW(hwnd)
    buf = ctypes.create_unicode_buffer(length + 1)
    user32.GetWindowTextW(hwnd, buf, length + 1)
    title = buf.value
    try:
        pname = psutil.Process(pid.value).name().lower()
    except (psutil.NoSuchProcess, psutil.AccessDenied):
        pname = ""
    return pid.value, pname, title


def is_game_focused() -> Tuple[bool, str]:
    """Check whether vodka.exe / larp.exe is running and currently holds window focus."""
    running = find_game_process()
    if running is None:
        return False, "vodka.exe is not running"
    fg_pid, fg_name, _ = get_foreground_process()
    if fg_name in TARGET_PROCESS_NAMES:
        return True, f"{fg_name} (PID {fg_pid}) focused"
    return False, f"{running[1]} is running in background (focused: {fg_name or 'desktop'})"


def is_player_actively_pressing_combat_or_movement() -> bool:
    """
    Lightweight safety check: returns True if the user is actively holding
    mouse fire/aim buttons or WASD movement keys right now so we avoid
    opening the pause menu mid-gunfight or mid-turn.
    """
    busy_vks = (VK_LBUTTON, VK_RBUTTON, VK_W, VK_A, VK_S, VK_D, VK_SPACE)
    for vk in busy_vks:
        if user32.GetAsyncKeyState(vk) & 0x8000:
            return True
    return False


def send_key_tap(vk_code: int, hold_seconds: float = 0.055) -> None:
    """Send a hardware-scancode key press + release via Win32 SendInput."""
    scan = user32.MapVirtualKeyW(vk_code, 0)
    ext = KEYEVENTF_EXTENDEDKEY if vk_code in EXTENDED_VKS else 0

    down = INPUT(
        type=INPUT_KEYBOARD,
        union=_INPUT_UNION(
            ki=KEYBDINPUT(
                wVk=vk_code,
                wScan=scan,
                dwFlags=KEYEVENTF_SCANCODE | ext,
                time=0,
                dwExtraInfo=0,
            )
        ),
    )
    up = INPUT(
        type=INPUT_KEYBOARD,
        union=_INPUT_UNION(
            ki=KEYBDINPUT(
                wVk=vk_code,
                wScan=scan,
                dwFlags=KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP | ext,
                time=0,
                dwExtraInfo=0,
            )
        ),
    )
    user32.SendInput(1, ctypes.byref(down), ctypes.sizeof(INPUT))
    time.sleep(hold_seconds)
    user32.SendInput(1, ctypes.byref(up), ctypes.sizeof(INPUT))


def play_sound(kind: str = "success") -> None:
    """Subtle Windows audio cue when autosave succeeds, skips, or warns."""
    try:
        import winsound

        if kind == "success":
            winsound.Beep(880, 75)
        elif kind == "warn":
            winsound.Beep(440, 140)
        elif kind == "skip":
            winsound.Beep(520, 60)
    except Exception:
        pass
