@echo off
setlocal
cd /d "%~dp0"
where python >nul 2>&1
if not errorlevel 1 (
    python -c "from vodka_mod.vodka_installer import uninstall_vodka_mod; ok, msg = uninstall_vodka_mod(); print(msg)"
) else (
    py -3 -c "from vodka_mod.vodka_installer import uninstall_vodka_mod; ok, msg = uninstall_vodka_mod(); print(msg)"
)
if not "%~1"=="--quiet" pause
endlocal
