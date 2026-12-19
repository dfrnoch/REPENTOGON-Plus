# Remove the REPENTOGON+ drop-in files from the game folder and restore the backed-up originals.
#   powershell -ExecutionPolicy Bypass -File uninstall.ps1 [-GameDir "...\The Binding of Isaac Rebirth"]
param([string]$GameDir = "")
$ErrorActionPreference = 'Stop'

if (-not $GameDir) {
    # run from a copy of the package inside the game folder, or find the Steam game folder as install.ps1 does
    $parent = Split-Path -Parent $PSScriptRoot
    if (Test-Path -LiteralPath (Join-Path $parent 'repentogon-backup\installed-files.txt')) { $GameDir = $parent }
    else {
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
}
if (-not $GameDir -or -not (Test-Path (Join-Path $GameDir 'isaac-ng.exe'))) { throw "Game folder not found; pass -GameDir" }
Write-Host "Game folder: $GameDir"

$backup = Join-Path $GameDir 'repentogon-backup'
$list = Join-Path $backup 'installed-files.txt'
if (-not (Test-Path -LiteralPath $list)) { throw "No installation record at $list" }

# The only game files the package overwrites. Anything else in the backup was put there by an installer
# up to 2.0.0 run over an existing install (it backed up the previous install's own files): remove those.
$gameFiles = @('lua5.3.3r.dll', 'resources\scripts\main.lua')
$dirs = @{}
foreach ($rel in Get-Content -LiteralPath $list) {
    $dst = Join-Path $GameDir $rel
    $bak = Join-Path $backup $rel
    if ((Test-Path -LiteralPath $bak) -and $gameFiles -contains $rel.ToLowerInvariant()) { Copy-Item -LiteralPath $bak $dst -Force }
    elseif (Test-Path -LiteralPath $dst) { Remove-Item -LiteralPath $dst -Force }
    $d = Split-Path $rel
    while ($d) { $dirs[$d] = $true; $d = Split-Path $d }
}
# Folders the install created, deepest first, once nothing is left in them
foreach ($d in ($dirs.Keys | Sort-Object Length -Descending)) {
    $p = Join-Path $GameDir $d
    if ((Test-Path -LiteralPath $p) -and -not (Get-ChildItem -LiteralPath $p -Force)) { Remove-Item -LiteralPath $p -Force }
}
# Logs REPENTOGON+ writes into the game folder
foreach ($f in 'repentogon.log', 'repentogon_autoload.log', 'zhl.log', 'zhl_unresolved.log') {
    $p = Join-Path $GameDir $f
    if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force }
}
Get-ChildItem -LiteralPath $GameDir -Filter 'sig_*.log' -File | Remove-Item -Force
Remove-Item -Recurse -Force $backup
Write-Host "REPENTOGON+ removed. (Steam > Verify integrity of game files also restores Lua5.3.3r.dll.)"
