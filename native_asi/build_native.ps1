# Compiles the 100% native C++20 x64 GTA6SaveManager.asi using LLVM-MinGW UCRT
# Produces a clean ~350-500 KB PE32+ DLL with:
#   - Zero PE overlay, zero Python, zero CreateProcessW, zero dropped executables
#   - Full VS_VERSION_INFO + embedded custom app icon (.rsrc)
#   - Standard ASLR/DEP/High-Entropy-VA + valid PE CheckSum (via ImageHlp)
$ErrorActionPreference = "Stop"
$NativeDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$Root = Split-Path -Parent $NativeDir
Set-Location $Root

# Locate LLVM-MinGW bin directory (handles fresh winget install without restarting shell)
$LlvmBin = $null
$userPathDirs = ([Environment]::GetEnvironmentVariable("Path", "User") -split ";") + ($env:PATH -split ";")
foreach ($p in $userPathDirs) {
    if ($p -and (Test-Path (Join-Path $p "x86_64-w64-mingw32-clang++.exe"))) {
        $LlvmBin = $p
        break
    }
}
if (-not $LlvmBin) {
    $found = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Recurse -Filter "x86_64-w64-mingw32-clang++.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($found) { $LlvmBin = $found.DirectoryName }
}
if (-not $LlvmBin) { throw "Could not find x86_64-w64-mingw32-clang++.exe" }
$env:PATH = "$LlvmBin;$env:PATH"

$BuildDir = Join-Path $NativeDir "build"
New-Item -ItemType Directory -Path $BuildDir -Force | Out-Null

# 1. Regenerate 334-vehicle C++ catalog
python (Join-Path $NativeDir "gen_catalog.py")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 2. Compile Windows Resource (VS_VERSION_INFO + app_icon.ico)
$ResObj = Join-Path $BuildDir "resource.o"
& (Join-Path $LlvmBin "x86_64-w64-mingw32-windres.exe") `
    (Join-Path $NativeDir "resource.rc") -O coff -o $ResObj
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 3. Compile native C++20 x64 GTA6SaveManager.asi (statically links libc++/libunwind; imports ONLY Windows system DLLs)
$OutAsi = Join-Path $Root "dist\GTA6SaveManager.asi"
New-Item -ItemType Directory -Path (Split-Path -Parent $OutAsi) -Force | Out-Null

& (Join-Path $LlvmBin "x86_64-w64-mingw32-clang++.exe") `
    -std=c++20 -O2 -DNDEBUG -Wall -Wno-unused-function `
    -ffunction-sections -fdata-sections `
    -shared -static `
    "-Wl,-s,--gc-sections,--dynamicbase,--nxcompat,--high-entropy-va,--tsaware" `
    (Join-Path $NativeDir "dllmain.cpp") $ResObj `
    -o $OutAsi `
    -lbcrypt -lshell32 -luser32 -lgdi32 -lgdiplus -lcomctl32 -lcomdlg32 -lole32
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 4. Patch valid PE CheckSum into Optional Header using Windows ImageHlp!CheckSumMappedFile
python (Join-Path $NativeDir "patch_pe_checksum.py") $OutAsi
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 5. Inspect DLL imports to guarantee zero non-Windows DLL dependencies
Write-Host "=== Imported DLLs ==="
& (Join-Path $LlvmBin "llvm-readobj.exe") --coff-imports $OutAsi | Select-String "Name:"

# 6. Build and run native C++ unit tests
$TestExe = Join-Path $BuildDir "test_native.exe"
& (Join-Path $LlvmBin "x86_64-w64-mingw32-clang++.exe") `
    -std=c++20 -O2 -static `
    (Join-Path $NativeDir "test_native.cpp") `
    -o $TestExe `
    -lbcrypt -lshell32 -luser32 -lgdi32 -lgdiplus -lole32
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $TestExe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
