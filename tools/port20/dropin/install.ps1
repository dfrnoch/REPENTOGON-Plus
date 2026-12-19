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
$record = Join-Path $backup 'installed-files.txt'
$files = @(Get-Content (Join-Path $pkg 'files.txt'))

# Upgrade / reinstall: the files listed in the previous install record were put there by REPENTOGON+,
# they are not game files. They must not be backed up, or uninstall would put them back.
$previous = @()
if (Test-Path -LiteralPath $record) { $previous = @(Get-Content -LiteralPath $record) }
$ours = @{}
foreach ($rel in $previous) { $ours[$rel.ToLowerInvariant()] = $true }

# Installers up to 2.0.0 did back them up when run over an existing install. The only game files the
# package overwrites are these two; drop every other previously installed file from the backup.
$gameFiles = @('lua5.3.3r.dll', 'resources\scripts\main.lua')
if (Test-Path -LiteralPath $backup) {
    foreach ($f in @(Get-ChildItem -LiteralPath $backup -Recurse -File)) {
        $rel = $f.FullName.Substring($backup.Length + 1).ToLowerInvariant()
        if ($ours.ContainsKey($rel) -and $gameFiles -notcontains $rel) { Remove-Item -LiteralPath $f.FullName -Force }
    }
    $luaBak = Join-Path $backup 'Lua5.3.3r.dll'
    if ((Test-Path -LiteralPath $luaBak) -and
        [System.Text.Encoding]::ASCII.GetString([System.IO.File]::ReadAllBytes($luaBak)).Contains('zhlLoader')) {
        Write-Warning ("The backed-up Lua5.3.3r.dll is a REPENTOGON build, not the game's. After uninstalling, " +
            "use Steam > Properties > Installed Files > Verify integrity to get the original back.")
    }
}

# Files the previous version installed that this one no longer ships
$new = @{}
foreach ($rel in $files) { $new[$rel.ToLowerInvariant()] = $true }
foreach ($rel in $previous) {
    if ($new.ContainsKey($rel.ToLowerInvariant())) { continue }
    $dst = Join-Path $GameDir $rel
    $bak = Join-Path $backup $rel
    if (Test-Path -LiteralPath $bak) { Copy-Item -LiteralPath $bak $dst -Force; Remove-Item -LiteralPath $bak -Force }
    elseif (Test-Path -LiteralPath $dst) { Remove-Item -LiteralPath $dst -Force }
}

New-Item -ItemType Directory -Force $backup | Out-Null
foreach ($rel in $files) {
    $dst = Join-Path $GameDir $rel
    $bak = Join-Path $backup $rel
    if ((Test-Path -LiteralPath $dst) -and -not (Test-Path -LiteralPath $bak) -and -not $ours.ContainsKey($rel.ToLowerInvariant())) {
        New-Item -ItemType Directory -Force (Split-Path $bak) | Out-Null
        Copy-Item -LiteralPath $dst $bak
    }
    New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
    Copy-Item -LiteralPath (Join-Path $pkg $rel) $dst -Force
}
Copy-Item (Join-Path $pkg 'files.txt') $record -Force
Write-Host "REPENTOGON+ installed. Start the game from Steam as usual."
Write-Host "Add -repentogonoff to the Steam launch options to skip loading it, or run uninstall.ps1 to remove it."
