@echo off
setlocal
cd /d "%~dp0"
where python >nul 2>&1
if not errorlevel 1 (
    python -m unittest discover -s tests -v
) else (
    py -3 -m unittest discover -s tests -v
)
endlocal
