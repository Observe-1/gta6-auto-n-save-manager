@echo off
setlocal
where cmake >nul 2>&1
if errorlevel 1 (
    echo [INFO] CMake / MSVC Build Tools not installed on this PC.
    echo [INFO] GTA 6 Save Manager automatically runs in Safe Mode + Full F2 Overlay without this DLL.
    exit /b 1
)
cmake -S "%~dp0" -B "%~dp0build" -A x64
cmake --build "%~dp0build" --config Release
endlocal
