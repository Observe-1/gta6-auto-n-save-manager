# Builds the ultra-clean native C++20 single-file ASI release inside dist/:
#   - dist/GTA6SaveManager.asi                  (~1.1 MB native C++20 x64 DLL, 0-byte overlay)
#   - dist/README.txt                           (2-step install guide)
#   - dist/GTA6-Enhanced-Save-Manager-v4.1.1.zip (ONLY GTA6SaveManager.asi + README.txt)
#   - dist/SHA256SUMS.txt                       (SHA-256 checksums for both files)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root

$Ver = "4.1.1"
$DistDir = Join-Path $Root "dist"
$StageDir = Join-Path $DistDir "_stage_asi"
$AsiPath = Join-Path $DistDir "GTA6SaveManager.asi"
$ReadmePath = Join-Path $DistDir "README.txt"
$ZipPath = Join-Path $DistDir "GTA6-Enhanced-Save-Manager-v$Ver.zip"

Get-ChildItem -Path $DistDir -Filter "GTA6-Enhanced-Save-Manager-*.zip" -ErrorAction SilentlyContinue | Remove-Item -Force
if (Test-Path $StageDir) { Remove-Item $StageDir -Recurse -Force }
New-Item -ItemType Directory -Path $DistDir -Force | Out-Null
New-Item -ItemType Directory -Path $StageDir -Force | Out-Null

# 1. Compile native C++20 x64 GTA6SaveManager.asi + run native test suite
powershell -ExecutionPolicy Bypass -File (Join-Path $Root "native_asi\build_native.ps1")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 2. Copy the 2-step install README.txt
Copy-Item -Path (Join-Path $Root "vodka_mod\RELEASE_README.txt") -Destination $ReadmePath -Force

# 3. Package ONLY GTA6SaveManager.asi + README.txt into the release ZIP
Copy-Item -Path $AsiPath -Destination (Join-Path $StageDir "GTA6SaveManager.asi") -Force
Copy-Item -Path $ReadmePath -Destination (Join-Path $StageDir "README.txt") -Force
Compress-Archive -Path "$StageDir\*" -DestinationPath $ZipPath -CompressionLevel Optimal
Remove-Item $StageDir -Recurse -Force

# 4. Generate SHA256SUMS.txt
$AsiHash = (Get-FileHash -Algorithm SHA256 -Path $AsiPath).Hash.ToLower()
$ZipHash = (Get-FileHash -Algorithm SHA256 -Path $ZipPath).Hash.ToLower()
$Sums = @(
    "$AsiHash  GTA6SaveManager.asi",
    "$ZipHash  $(Split-Path $ZipPath -Leaf)"
)
Set-Content -Path (Join-Path $DistDir "SHA256SUMS.txt") -Value $Sums -Encoding ASCII

Write-Host "Native ASI     : $AsiPath ($((Get-Item $AsiPath).Length) bytes)"
Write-Host "Release ZIP    : $ZipPath ($((Get-Item $ZipPath).Length) bytes)"
Write-Host "SHA256SUMS.txt :"
$Sums | ForEach-Object { Write-Host "  $_" }
