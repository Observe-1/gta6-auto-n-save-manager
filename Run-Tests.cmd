@echo off
setlocal
cd /d "%~dp0"
set "PY_CLI=C:\Users\Louis\AppData\Local\Python\pythoncore-3.14-64\python.exe"
if exist "%PY_CLI%" (
    "%PY_CLI%" -m unittest discover -s tests -v
) else (
    python -m unittest discover -s tests -v
)
endlocal
