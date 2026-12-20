# Creates custom-icon Windows shortcuts in the install folder (and optionally Desktop)
param(
    [switch]$Desktop
)

$ErrorActionPreference = "Stop"
$AppDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$Ico = Join-Path $AppDir "assets\app_icon.ico"
$MainPy = Join-Path $AppDir "main.py"

$Pyw = (Get-Command pythonw -ErrorAction SilentlyContinue).Source
if (-not $Pyw) {
    $PyExe = (Get-Command python -ErrorAction SilentlyContinue).Source
    if ($PyExe) {
        $cand = Join-Path (Split-Path $PyExe -Parent) "pythonw.exe"
        $Pyw = if (Test-Path $cand) { $cand } else { $PyExe }
    }
}
if (-not $Pyw) { throw "Python 3 not found on PATH." }

$ws = New-Object -ComObject WScript.Shell
$targets = @($AppDir)
if ($Desktop) { $targets += [Environment]::GetFolderPath("Desktop") }

foreach ($dir in $targets) {
    $lnk1 = $ws.CreateShortcut((Join-Path $dir "GTA 6 Save Manager (In-Game).lnk"))
    $lnk1.TargetPath = $Pyw
    $lnk1.Arguments = "`"$MainPy`" --in-game"
    $lnk1.WorkingDirectory = $AppDir
    $lnk1.IconLocation = "$Ico,0"
    $lnk1.Description = "GTA 6 Enhanced Save Manager v3.0.0 (In-Game Menu - Press F2 / LB+Down)"
    $lnk1.Save()

    $lnk2 = $ws.CreateShortcut((Join-Path $dir "GTA 6 Save Manager (Companion).lnk"))
    $lnk2.TargetPath = $Pyw
    $lnk2.Arguments = "`"$MainPy`" --companion"
    $lnk2.WorkingDirectory = $AppDir
    $lnk2.IconLocation = "$Ico,0"
    $lnk2.Description = "GTA 6 Enhanced Save Manager v3.0.0 (Desktop Companion App)"
    $lnk2.Save()
}
Write-Host "Created branded shortcuts in: $($targets -join ', ')"
