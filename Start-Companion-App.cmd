@echo off
setlocal
cd /d "%~dp0"

where pythonw >nul 2>&1
if not errorlevel 1 (
    start "" pythonw "%~dp0main.py" --companion %*
    exit /b 0
)
where pyw >nul 2>&1
if not errorlevel 1 (
    start "" pyw -3 "%~dp0main.py" --companion %*
    exit /b 0
)
where python >nul 2>&1
if not errorlevel 1 (
    python "%~dp0main.py" --companion %*
    exit /b %ERRORLEVEL%
)
echo [ERROR] Python 3.10+ was not found on PATH.
pause
exit /b 1
endlocal
