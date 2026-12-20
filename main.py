"""Entry point for GTA 6 Enhanced Save Manager (VODKA v0.8.1 / LARP Standalone)."""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent
if str(BASE_DIR) not in sys.path:
    sys.path.insert(0, str(BASE_DIR))

from core.logging_setup import setup_logging
from core.models import AppConfig
from core.paths import detect_environment
from ui.app import SaveManagerApp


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


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="GTA 6 Enhanced Save Manager (VODKA v0.8.1)")
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="Launch GUI, toggle overlay, run read-only checks, and exit cleanly (0 = success).",
    )
    parser.add_argument(
        "--no-recovery-popup",
        action="store_true",
        help="Suppress modal Session Recovery popup on startup.",
    )
    args = parser.parse_args(argv)

    logger = setup_logging(BASE_DIR / "logs")
    env = detect_environment()
    logger.info("Detected runtime=%s save_root=%s vodka_exe=%s", env.runtime_name, env.save_root, env.vodka_exe)

    config = load_or_create_config(BASE_DIR, env.save_root, env.vodka_exe)

    app = SaveManagerApp(
        base_dir=BASE_DIR,
        env=env,
        config=config,
        show_recovery_popup=not (args.self_test or args.no_recovery_popup),
    )

    if args.self_test:
        def _finish_self_test() -> None:
            app.overlay.show()
            app.root.update()
            assert app.overlay.is_visible, "Overlay failed to display"
            app.overlay.hide()
            app.root.update()
            diag = app.hook_trigger.diagnose()
            issues = app.manager.run_session_recovery_check()
            print(
                f"SELF_TEST_OK | runtime={env.runtime_name} | save_root={config.active_save_root} | "
                f"backend={app.autosave.active_backend_id} | hook={diag.mode_summary} | "
                f"recovery_slots={len(issues)}"
            )
            app.shutdown()

        app.root.after(250, _finish_self_test)

    app.run()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
