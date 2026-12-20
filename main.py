"""Entry point for GTA 6 Enhanced Save Manager v2.0.0 (In-Game-First + Optional Companion)."""
from __future__ import annotations

import argparse
import ctypes
import json
import os
import sys
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent
if str(BASE_DIR) not in sys.path:
    sys.path.insert(0, str(BASE_DIR))

# If running from the self-contained standalone .asi runtime, pin Tcl/Tk to bundled folders
_bundled_tcl = BASE_DIR / "tcl" / "tcl8.6"
_bundled_tk = BASE_DIR / "tcl" / "tk8.6"
if _bundled_tcl.is_dir():
    os.environ["TCL_LIBRARY"] = str(_bundled_tcl)
if _bundled_tk.is_dir():
    os.environ["TK_LIBRARY"] = str(_bundled_tk)

from core.logging_setup import setup_logging
from core.models import AppConfig
from core.paths import detect_environment
from ui.app import SaveManagerApp
from ui.theme import set_windows_app_id
from version import APP_ID, __version__

ERROR_ALREADY_EXISTS = 183


def _acquire_single_instance_mutex(name: str = "Local\\GTA6EnhancedSaveManagerV2"):
    """Prevent duplicate background processes when launched by both VODKA mod & shortcut."""
    try:
        k32 = ctypes.windll.kernel32
        handle = k32.CreateMutexW(None, False, name)
        if handle and k32.GetLastError() == ERROR_ALREADY_EXISTS:
            k32.CloseHandle(handle)
            return None
        return handle
    except Exception:
        return True


def load_or_create_config(base_dir: Path, detected_save_root: str, detected_vodka_exe: str) -> AppConfig:
    cfg_path = base_dir / "data" / "config.json"
    cfg_path.parent.mkdir(parents=True, exist_ok=True)
    if cfg_path.is_file():
        try:
            raw = json.loads(cfg_path.read_text(encoding="utf-8"))
            cfg = AppConfig.from_dict(raw)
        except Exception:
            cfg = AppConfig()
    else:
        cfg = AppConfig()

    if not cfg.active_save_root and detected_save_root:
        cfg.active_save_root = detected_save_root
    if not cfg.vodka_exe_path and detected_vodka_exe:
        cfg.vodka_exe_path = detected_vodka_exe

    cfg_path.write_text(json.dumps(cfg.to_dict(), indent=2), encoding="utf-8")
    return cfg


def _resolve_data_dir(base_dir: Path) -> Path:
    """When unpacked by standalone GTA6SaveManager.asi into %LOCALAPPDATA%/GTA6SaveManager/runtime/vX.Y.Z,
    keep user saves, DB, config, and logs in %LOCALAPPDATA%/GTA6SaveManager so upgrades preserve everything."""
    if base_dir.parent.name.lower() == "runtime" and base_dir.parent.parent.name.lower() == "gta6savemanager":
        return base_dir.parent.parent
    return base_dir


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=f"GTA 6 Enhanced Save Manager v{__version__}")
    parser.add_argument(
        "--in-game",
        action="store_true",
        help="Start in V3 In-Game-First Mode (hides optional desktop companion window until requested via F2 menu).",
    )
    parser.add_argument(
        "--companion",
        action="store_true",
        help="Open the optional Desktop Companion App window immediately on startup.",
    )
    parser.add_argument(
        "--watch-game",
        action="store_true",
        help="Auto-exit cleanly once vodka.exe closes (used when loaded by GTA6SaveManager.asi).",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="Run automated V3 GUI + In-Game Menu + 3s Warning HUD + Decoder verification and exit.",
    )
    parser.add_argument(
        "--no-recovery-popup",
        action="store_true",
        help="Suppress modal Session Recovery popup on startup.",
    )
    args = parser.parse_args(argv)

    # Set custom Windows 11 AppUserModelID BEFORE Tk creates any window (ensures custom taskbar icon!)
    set_windows_app_id(APP_ID)

    mutex = None
    if not args.self_test:
        mutex = _acquire_single_instance_mutex()
        if mutex is None:
            return 0

    data_dir = _resolve_data_dir(BASE_DIR)
    logger = setup_logging(data_dir / "logs")
    env = detect_environment()
    try:
        from vodka_mod.vodka_installer import ensure_vise_script_deployed

        ensure_vise_script_deployed(BASE_DIR)
    except Exception:
        pass

    logger.info(
        "Starting v%s | runtime=%s data_dir=%s save_root=%s vodka_exe=%s in_game=%s watch_game=%s",
        __version__,
        env.runtime_name,
        data_dir,
        env.save_root,
        env.vodka_exe,
        args.in_game,
        args.watch_game,
    )

    config = load_or_create_config(data_dir, env.save_root, env.vodka_exe)
    in_game_only = bool(args.in_game) if (args.in_game or args.companion) else bool(config.start_in_game_only)
    if args.self_test:
        in_game_only = False

    app = SaveManagerApp(
        base_dir=BASE_DIR,
        data_dir=data_dir,
        env=env,
        config=config,
        in_game_only=in_game_only,
        watch_game=bool(args.watch_game),
        show_recovery_popup=not (args.self_test or args.no_recovery_popup or in_game_only),
    )

    if args.self_test:
        def _finish_self_test() -> None:
            for page_key in ("library", "timeline", "autosave", "health", "bin", "settings", "about"):
                app._switch_page(page_key)
                app.root.update()
            app._switch_page("library")
            app.overlay.show()
            app.root.update()
            assert app.overlay.is_visible, "V3 In-Game Menu failed to open"
            app.warning_banner.update_countdown(3)
            app.root.update()
            app.warning_banner.hide()
            app.overlay.hide()
            app.root.update()
            diag = app.hook_trigger.diagnose()
            issues = app.manager.run_session_recovery_check()
            print(
                f"SELF_TEST_V3_OK | version=v{__version__} | runtime={env.runtime_name} | "
                f"backend={app.autosave.active_backend_id} | pages=7 | "
                f"hook={diag.mode_summary} | recovery_slots={len(issues)}"
            )
            app.shutdown()

        app.root.after(250, _finish_self_test)

    app.run()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
