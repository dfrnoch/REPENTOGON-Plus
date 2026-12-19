# Remove the REPENTOGON+ drop-in files from the game folder and restore the backed-up originals.
#   powershell -ExecutionPolicy Bypass -File uninstall.ps1 [-GameDir "...\The Binding of Isaac Rebirth"]
param([string]$GameDir = "")
$ErrorActionPreference = 'Stop'
if (-not $GameDir) { $GameDir = Split-Path -Parent $PSScriptRoot }
if (-not (Test-Path (Join-Path $GameDir 'isaac-ng.exe'))) {
    $GameDir = 'C:\Program Files (x86)\Steam\steamapps\common\The Binding of Isaac Rebirth'
}
$backup = Join-Path $GameDir 'repentogon-backup'
$list = Join-Path $backup 'installed-files.txt'
if (-not (Test-Path $list)) { throw "No installation record at $list" }
foreach ($rel in Get-Content $list) {
    $dst = Join-Path $GameDir $rel
    $bak = Join-Path $backup $rel
    if (Test-Path $bak) { Copy-Item $bak $dst -Force }
    elseif (Test-Path $dst) { Remove-Item -Force $dst }
}
foreach ($d in 'resources-repentogon', 'resources\scripts\ffi', 'resources\scripts\repentogon_api',
               'resources\scripts\repentogon_extras', 'resources\scripts\repentogon_tests', 'resources\scripts\compat53') {
    $p = Join-Path $GameDir $d
    if ((Test-Path $p) -and -not (Get-ChildItem -Recurse -File $p)) { Remove-Item -Recurse -Force $p }
}
Remove-Item -Recurse -Force $backup
Write-Host "REPENTOGON+ removed. (Steam > Verify integrity of game files also restores Lua5.3.3r.dll.)"
