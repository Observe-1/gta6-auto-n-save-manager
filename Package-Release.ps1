# Builds a clean, production distribution ZIP + SHA256SUMS.txt inside dist/
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root

$Ver = (python -c "import version; print(version.__version__)").Trim()
$DistDir = Join-Path $Root "dist"
$StageDir = Join-Path $DistDir "GTA6-Enhanced-Save-Manager-v$Ver"
$ZipPath = Join-Path $DistDir "GTA6-Enhanced-Save-Manager-v$Ver-win64.zip"

if (Test-Path $StageDir) { Remove-Item $StageDir -Recurse -Force }
if (Test-Path $ZipPath) { Remove-Item $ZipPath -Force }
New-Item -ItemType Directory -Path $StageDir -Force | Out-Null

$IncludeItems = @(
    "main.py", "version.py", "README.md", "CHANGELOG.md", "LICENSE", "requirements.txt",
    "Start-Save-Manager.cmd", "Start-Companion-App.cmd", "Install-VODKA-Mod.cmd",
    "Uninstall-VODKA-Mod.cmd", "Run-Tests.cmd", "Create-Shortcuts.ps1", "Package-Release.ps1",
    "assets", "autosave", "core", "overlay", "parser", "tests", "ui", "vodka_mod"
)

foreach ($item in $IncludeItems) {
    $src = Join-Path $Root $item
    if (Test-Path $src) {
        Copy-Item -Path $src -Destination (Join-Path $StageDir $item) -Recurse -Force
    }
}

# Strip __pycache__, *.pyc, and machine-specific prebuilt .asi (rebuilt for user's path on install)
Get-ChildItem -Path $StageDir -Recurse -Directory -Filter "__pycache__" | Remove-Item -Recurse -Force
Get-ChildItem -Path $StageDir -Recurse -File -Filter "*.pyc" | Remove-Item -Force
$prebuiltAsi = Join-Path $StageDir "vodka_mod\GTA6SaveManager.asi"
if (Test-Path $prebuiltAsi) { Remove-Item $prebuiltAsi -Force }

Compress-Archive -Path $StageDir -DestinationPath $ZipPath -CompressionLevel Optimal
$Hash = (Get-FileHash -Algorithm SHA256 -Path $ZipPath).Hash.ToLower()
$SumLine = "$Hash  $(Split-Path $ZipPath -Leaf)"
Set-Content -Path (Join-Path $DistDir "SHA256SUMS.txt") -Value $SumLine -Encoding ASCII
Remove-Item $StageDir -Recurse -Force

Write-Host "Packaged release: $ZipPath ($((Get-Item $ZipPath).Length) bytes)"
Write-Host "SHA256: $SumLine"
