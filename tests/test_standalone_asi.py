"""End-to-end verification of the single-file standalone GTA6SaveManager.asi."""
from __future__ import annotations

import ctypes
import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

from vodka_mod.build_standalone_asi import build_self_extracting_asi_stub, build_standalone_asi

REPO_ROOT = Path(__file__).resolve().parent.parent


class TestStandaloneSingleAsi(unittest.TestCase):
    def test_pe_stub_valid_headers_and_imports(self) -> None:
        stub = build_self_extracting_asi_stub(
            runtime_rel="%LOCALAPPDATA%\\GTA6SaveManager\\runtime\\v3.0.0"
        )
        self.assertEqual(stub[:2], b"MZ")
        pe_off = int.from_bytes(stub[0x3C:0x40], "little")
        self.assertEqual(stub[pe_off : pe_off + 4], b"PE\x00\x00")
        self.assertIn(b"KERNEL32.dll", stub)
        self.assertIn(b"CreateThread", stub)
        self.assertIn(b"GetModuleFileNameW", stub)
        self.assertIn(b"ExpandEnvironmentStringsW", stub)

    def test_live_loadlibrary_unpacks_and_runs_self_test(self) -> None:
        tmp = Path(tempfile.mkdtemp(prefix="gta6_standalone_asi_"))
        rt_root_rel = "%TEMP%\\gta6_asi_live_smoke"
        rt_rel = f"{rt_root_rel}\\runtime\\v3.0.0"
        rt_root = Path(os.path.expandvars(rt_root_rel))
        rt_dir = Path(os.path.expandvars(rt_rel))
        try:
            if rt_root.exists():
                shutil.rmtree(rt_root, ignore_errors=True)

            smoke_asi = tmp / "GTA6SaveManager.asi"
            build_standalone_asi(
                smoke_asi,
                REPO_ROOT,
                runtime_rel=rt_rel,
                launch_args="--self-test",
            )
            self.assertGreater(smoke_asi.stat().st_size, 5_000_000)

            # 1. Load the actual PE32+ .asi via Windows LoadLibraryW (just like VODKA does!)
            k32 = ctypes.windll.kernel32
            k32.LoadLibraryW.restype = ctypes.c_void_p
            k32.LoadLibraryW.argtypes = [ctypes.c_wchar_p]
            k32.FreeLibrary.argtypes = [ctypes.c_void_p]

            handle = k32.LoadLibraryW(str(smoke_asi))
            self.assertTrue(handle, f"LoadLibraryW failed (err={k32.GetLastError()})")

            # Wait up to 20s for WorkerThread -> tar.exe -> pythonw.exe --self-test
            log_file = rt_dir / "logs" / "save_manager.log"
            pyw_file = rt_dir / "pythonw.exe"
            for _ in range(40):
                if pyw_file.is_file() and log_file.is_file():
                    break
                time.sleep(0.5)
            time.sleep(1.5)
            k32.FreeLibrary(handle)

            self.assertTrue(pyw_file.is_file(), "Standalone .asi failed to unpack pythonw.exe via tar.exe")
            self.assertTrue(log_file.is_file(), "Standalone .asi failed to launch main.py via pythonw.exe")
            log_text = log_file.read_text(encoding="utf-8", errors="ignore")
            self.assertIn("Starting v3.0.0", log_text)

            # 2. Run extracted standalone python.exe directly with cleared env to verify zero system Python dep
            env = os.environ.copy()
            env.pop("PYTHONPATH", None)
            env.pop("PYTHONHOME", None)
            r_self = subprocess.run(
                [str(rt_dir / "python.exe"), str(rt_dir / "main.py"), "--self-test"],
                env=env,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(r_self.returncode, 0, f"Self-test failed: {r_self.stderr}")
            self.assertIn("SELF_TEST_V3_OK", r_self.stdout)

            r_deps = subprocess.run(
                [
                    str(rt_dir / "python.exe"),
                    "-c",
                    "import psutil; from Cryptodome.Cipher import AES; from Cryptodome.Util import Counter; "
                    "c=AES.new(b'0'*32, AES.MODE_CTR, counter=Counter.new(128)); out=c.decrypt(b'1234567890abcdef'); "
                    "from parser import create_default_parser; "
                    "print('STANDALONE_DEPS_OK', len(out), type(create_default_parser()).__name__)",
                ],
                env=env,
                capture_output=True,
                text=True,
                timeout=20,
            )
            self.assertEqual(r_deps.returncode, 0, f"Deps check failed: {r_deps.stderr}")
            self.assertIn("STANDALONE_DEPS_OK", r_deps.stdout)
        finally:
            shutil.rmtree(rt_root, ignore_errors=True)
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    unittest.main()
