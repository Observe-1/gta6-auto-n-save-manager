"""Unit test verifying our native x64 PE32+ VODKA .asi plugin loads cleanly via Windows LoadLibraryW."""
from __future__ import annotations

import ctypes
import sys
import tempfile
import time
import unittest
from pathlib import Path

from vodka_mod.build_asi import build_asi_dll, build_default_asi


class TestVodkaAsiPlugin(unittest.TestCase):
    def test_loadlibrary_executes_and_unloads_cleanly(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tdp = Path(td)
            marker = tdp / "asi_loaded_ok.txt"
            script = tdp / "touch.py"
            script.write_text(
                f"import pathlib\npathlib.Path({str(marker)!r}).write_text('LOADED_BY_ASI_OK')\n",
                encoding="utf-8",
            )
            test_asi = tdp / "TestLoader.asi"
            build_asi_dll(
                test_asi,
                pythonw_exe=sys.executable,
                main_py=str(script),
                work_dir=str(tdp),
                extra_args="",
            )
            self.assertTrue(test_asi.is_file())
            self.assertGreater(test_asi.stat().st_size, 1024)

            k32 = ctypes.windll.kernel32
            k32.LoadLibraryW.restype = ctypes.c_void_p
            k32.FreeLibrary.argtypes = [ctypes.c_void_p]

            hmod = k32.LoadLibraryW(str(test_asi))
            self.assertIsNotNone(hmod, "Windows LoadLibraryW rejected generated PE32+ .asi!")
            self.assertNotEqual(hmod, 0)
            self.assertTrue(k32.FreeLibrary(hmod))

            for _ in range(40):
                if marker.is_file():
                    break
                time.sleep(0.1)

            self.assertTrue(marker.is_file(), "ASI DllMain did not launch target process")
            self.assertEqual(marker.read_text(encoding="utf-8"), "LOADED_BY_ASI_OK")

    def test_build_default_asi_creates_valid_pe(self) -> None:
        base = Path(__file__).resolve().parent.parent
        out = build_default_asi(base)
        self.assertTrue(out.is_file())
        data = out.read_bytes()
        self.assertEqual(data[:2], b"MZ")
        self.assertEqual(data[0x80:0x84], b"PE\x00\x00")


if __name__ == "__main__":
    unittest.main()
