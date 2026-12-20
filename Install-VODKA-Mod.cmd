@echo off
setlocal
cd /d "%~dp0"
set "PY_CLI=C:\Users\Louis\AppData\Local\Python\pythoncore-3.14-64\python.exe"
if exist "%PY_CLI%" (
    "%PY_CLI%" -c "from pathlib import Path; from vodka_mod.vodka_installer import install_vodka_mod; ok, msg = install_vodka_mod(Path('.').resolve()); print(msg); raise SystemExit(0 if ok else 1)"
) else (
    python -c "from pathlib import Path; from vodka_mod.vodka_installer import install_vodka_mod; ok, msg = install_vodka_mod(Path('.').resolve()); print(msg); raise SystemExit(0 if ok else 1)"
)
pause
endlocal
