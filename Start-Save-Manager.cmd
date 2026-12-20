@echo off
setlocal
cd /d "%~dp0"

REM Portable launcher: prefers pythonw (no console window), falls back to py -3 / python
where pythonw >nul 2>&1
if not errorlevel 1 (
    start "" pythonw "%~dp0main.py" --in-game %*
    exit /b 0
)
where pyw >nul 2>&1
if not errorlevel 1 (
    start "" pyw -3 "%~dp0main.py" --in-game %*
    exit /b 0
)
where python >nul 2>&1
if not errorlevel 1 (
    python "%~dp0main.py" --in-game %*
    exit /b %ERRORLEVEL%
)
echo [ERROR] Python 3.10+ was not found on PATH. Install Python 3 from https://www.python.org/downloads/
pause
exit /b 1
endlocal
