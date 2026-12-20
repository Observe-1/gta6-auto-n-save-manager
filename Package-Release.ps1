# Builds the minimal single-file ASI distribution release inside dist/:
#   - dist/GTA6SaveManager.asi          (single drag-and-drop VODKA mod file)
#   - dist/README.txt                   (2-step install guide)
#   - dist/GTA6-Enhanced-Save-Manager-v<ver>.zip  (contains ONLY GTA6SaveManager.asi + README.txt)
#   - dist/SHA256SUMS.txt               (SHA-256 checksums for both files)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root

$Ver = (python -c "import version; print(version.__version__)").Trim()
$DistDir = Join-Path $Root "dist"
$StageDir = Join-Path $DistDir "_stage_asi"
$AsiPath = Join-Path $DistDir "GTA6SaveManager.asi"
$ReadmePath = Join-Path $DistDir "README.txt"
$ZipPath = Join-Path $DistDir "GTA6-Enhanced-Save-Manager-v$Ver.zip"

# Remove any older multi-file archive from previous builds
Get-ChildItem -Path $DistDir -Filter "GTA6-Enhanced-Save-Manager-*.zip" -ErrorAction SilentlyContinue | Remove-Item -Force
if (Test-Path $StageDir) { Remove-Item $StageDir -Recurse -Force }
New-Item -ItemType Directory -Path $DistDir -Force | Out-Null
New-Item -ItemType Directory -Path $StageDir -Force | Out-Null

# 1. Build the single self-contained GTA6SaveManager.asi
python vodka_mod\build_standalone_asi.py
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

Write-Host "Standalone ASI : $AsiPath ($((Get-Item $AsiPath).Length) bytes)"
Write-Host "Release ZIP    : $ZipPath ($((Get-Item $ZipPath).Length) bytes)"
Write-Host "SHA256SUMS.txt :"
$Sums | ForEach-Object { Write-Host "  $_" }
