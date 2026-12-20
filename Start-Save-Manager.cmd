@echo off
setlocal
cd /d "%~dp0"

set "PY_GUI=C:\Users\Louis\AppData\Local\Python\pythoncore-3.14-64\pythonw.exe"
set "PY_CLI=C:\Users\Louis\AppData\Local\Python\pythoncore-3.14-64\python.exe"

if exist "%PY_GUI%" (
    start "" "%PY_GUI%" "%~dp0main.py" --in-game %*
    exit /b 0
)

where pythonw >nul 2>&1
if not errorlevel 1 (
    start "" pythonw "%~dp0main.py" --in-game %*
    exit /b 0
)

if exist "%PY_CLI%" (
    "%PY_CLI%" "%~dp0main.py" --in-game %*
    exit /b %ERRORLEVEL%
)

python "%~dp0main.py" --in-game %*
endlocal
