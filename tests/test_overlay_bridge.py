"""Unit tests for Phase 4 Silent Hook Bridge verification & graceful Safe Mode fallback."""
from __future__ import annotations

import os
import unittest
from pathlib import Path

from overlay.hook_bridge import VodkaHookTrigger, verify_vodka_binary
from overlay.hotkeys import VK_MAP


class TestOverlayAndHookBridge(unittest.TestCase):
    def test_vodka_exe_verification_falls_back_safely(self) -> None:
        local_app = os.environ.get("LOCALAPPDATA", "")
        vodka_exe = Path(local_app) / "VODKA" / "vodka.exe" if local_app else Path("vodka.exe")
        repo_root = Path(__file__).resolve().parents[1]
        dll_path = repo_root / "overlay" / "native_hook" / "build" / "Release" / "vodka_autosave_hook.dll"
        diag = verify_vodka_binary(vodka_exe, dll_path)
        if vodka_exe.is_file():
            self.assertTrue(diag.vodka_exe_found)
            self.assertTrue(diag.pe_valid)
            self.assertEqual(len(diag.vodka_sha256), 64)
            # Without verified offsets & compiled DLL, must safely refuse hook and fall back!
            self.assertFalse(diag.signature_verified)
            self.assertIn("Safe Mode", diag.mode_summary)

        trig = VodkaHookTrigger(vodka_exe, dll_path)
        avail, reason = trig.is_available()
        self.assertFalse(avail)
        self.assertTrue(len(reason) > 0)

    def test_hotkey_map_has_f2_and_avoids_vodka_f9_f10_f11(self) -> None:
        self.assertEqual(VK_MAP["F2"], 0x71)
        self.assertNotIn("F9", VK_MAP)
        self.assertNotIn("F10", VK_MAP)
        self.assertNotIn("F11", VK_MAP)


if __name__ == "__main__":
    unittest.main()
