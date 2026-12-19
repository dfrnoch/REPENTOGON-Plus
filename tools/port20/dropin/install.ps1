# Install the REPENTOGON+ drop-in package into the Steam game folder.
#   powershell -ExecutionPolicy Bypass -File install.ps1 [-GameDir "C:\Program Files (x86)\Steam\steamapps\common\The Binding of Isaac Rebirth"] [-Yes]
# -Yes installs without asking when the game version is not the one this package targets.
# Every game file that gets overwritten (Lua5.3.3r.dll, and anything else already present) is backed
# up to <GameDir>\repentogon-backup first; uninstall.ps1 puts it back.
param([string]$GameDir = "", [switch]$Yes)
$ErrorActionPreference = 'Stop'
$pkg = $PSScriptRoot

if (-not $GameDir) {
    $steam = (Get-ItemProperty 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam' -ErrorAction SilentlyContinue).InstallPath
    $libs = @($steam)
    $vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
    if (Test-Path $vdf) {
        $libs += (Select-String -Path $vdf -Pattern '"path"\s+"([^"]+)"' | ForEach-Object { $_.Matches[0].Groups[1].Value -replace '\\\\', '\' })
    }
    foreach ($l in $libs) {
        $cand = Join-Path $l 'steamapps\common\The Binding of Isaac Rebirth'
        if (Test-Path (Join-Path $cand 'isaac-ng.exe')) { $GameDir = $cand; break }
    }
}
if (-not $GameDir -or -not (Test-Path (Join-Path $GameDir 'isaac-ng.exe'))) { throw "Game folder not found; pass -GameDir" }
Write-Host "Game folder: $GameDir"

# Check the game version before touching anything
$exe = [System.IO.File]::ReadAllBytes((Join-Path $GameDir 'isaac-ng.exe'))
$text = [System.Text.Encoding]::ASCII.GetString($exe)
$m = [regex]::Match($text, 'Binding of Isaac: Repentance\+ (v[0-9A-Za-z.]+)')
$ver = if ($m.Success) { $m.Groups[1].Value } else { '<unknown>' }
Write-Host "Game version: $ver"
if ($ver -ne 'v1.9.7.20.J514') {
    if ($Yes) { Write-Warning "This package targets v1.9.7.20.J514; installing anyway (-Yes)." ; $a = 'y' }
    else { $a = Read-Host "This package targets v1.9.7.20.J514. Install anyway? (y/N)" }
    if ($a -ne 'y') { exit 1 }
}

$backup = Join-Path $GameDir 'repentogon-backup'
New-Item -ItemType Directory -Force $backup | Out-Null
foreach ($rel in Get-Content (Join-Path $pkg 'files.txt')) {
    $dst = Join-Path $GameDir $rel
    $bak = Join-Path $backup $rel
    if ((Test-Path $dst) -and -not (Test-Path $bak)) {
        New-Item -ItemType Directory -Force (Split-Path $bak) | Out-Null
        Copy-Item $dst $bak
    }
    New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
    Copy-Item (Join-Path $pkg $rel) $dst -Force
}
Copy-Item (Join-Path $pkg 'files.txt') (Join-Path $backup 'installed-files.txt') -Force
Write-Host "REPENTOGON+ installed. Start the game from Steam as usual."
Write-Host "Add -repentogonoff to the Steam launch options to skip loading it, or run uninstall.ps1 to remove it."
