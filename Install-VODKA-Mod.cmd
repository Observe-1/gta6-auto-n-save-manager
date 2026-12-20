@echo off
setlocal
cd /d "%~dp0"
where python >nul 2>&1
if not errorlevel 1 (
    python -c "from pathlib import Path; from vodka_mod.vodka_installer import install_vodka_mod; ok, msg = install_vodka_mod(Path('.').resolve()); print(msg); raise SystemExit(0 if ok else 1)"
) else (
    py -3 -c "from pathlib import Path; from vodka_mod.vodka_installer import install_vodka_mod; ok, msg = install_vodka_mod(Path('.').resolve()); print(msg); raise SystemExit(0 if ok else 1)"
)
if not "%~1"=="--quiet" pause
endlocal
