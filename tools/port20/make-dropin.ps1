# Assemble a drop-in REPENTOGON package for the stock Steam game folder (v1.9.7.20.J514).
#   powershell -ExecutionPolicy Bypass -File tools\port20\make-dropin.ps1 -BuildDir build\Release -Out dist\REPENTOGON-dropin
# The package contains the files to copy into "...\steamapps\common\The Binding of Isaac Rebirth\"
# plus install.ps1 / uninstall.ps1. This script never touches the game folder itself.
param(
    [Parameter(Mandatory = $true)][string]$BuildDir,
    [Parameter(Mandatory = $true)][string]$Out
)
$ErrorActionPreference = 'Stop'
$src = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)   # worktree root

if (Test-Path $Out) { Remove-Item -Recurse -Force $Out }
New-Item -ItemType Directory -Force $Out | Out-Null

$dlls = 'Lua5.3.3r.dll', 'zhlLoader.dll', 'libzhl.dll', 'zhlREPENTOGON.dll', 'freetype.dll'
foreach ($d in $dlls) { Copy-Item (Join-Path $BuildDir $d) $Out }
foreach ($p in 'zhlREPENTOGON.pdb', 'libzhl.pdb') { if (Test-Path (Join-Path $BuildDir $p)) { Copy-Item (Join-Path $BuildDir $p) $Out } }

# REPENTOGON's own data folder
Copy-Item -Recurse (Join-Path $src 'repentogon\resources-repentogon') (Join-Path $Out 'resources-repentogon')

# Overlay for the game's resources folder (install.ps1 backs up every game file it overwrites).
# scripts\main.lua: REPENTOGON's copy replaces the game's, as in upstream releases. It is the vanilla
#   header (RegisterMod, _RunCallback, ...; identical to v1.9.7.20's) without the vanilla class wrappers,
#   which REPENTOGON re-implements. With the vanilla v1.9.7.20 main.lua the wrappers run against
#   REPENTOGON's classes and abort at "BeginClass(HUD)" (main.lua:382: attempt to index local 'META0').
# scripts\json.lua: the game's v1.9.7.20 copy is kept (REPENTOGON's older copy decodes numbers with load()).
$res = Join-Path $Out 'resources'
Copy-Item -Recurse (Join-Path $src 'repentogon\resources') $res
Remove-Item -Force (Join-Path $res 'scripts\json.lua') -ErrorAction SilentlyContinue
Copy-Item -Recurse (Join-Path $src 'libs\lua-compat-5.3\compat53') (Join-Path $res 'scripts\compat53')

# REPENTOGON.Version (shown on the title screen) is "dev build" in the sources; release packages put the
# version in, as upstream's CI does. It is taken from the build's CMAKE_REPENTOGON_VERSION (CMakeCache.txt),
# the version the window title shows.
$cache = Join-Path (Split-Path -Parent (Resolve-Path $BuildDir)) 'CMakeCache.txt'
$m = if (Test-Path $cache) { Select-String -Path $cache -Pattern '^CMAKE_REPENTOGON_VERSION:[A-Z]+=(.+)$' } else { $null }
if ($m) {
    $version = $m.Matches[0].Groups[1].Value.Trim()
    if ($version -and $version -ne 'dev') {
        $mainEx = Join-Path $res 'scripts\main_ex.lua'
        $text = [System.IO.File]::ReadAllText($mainEx)
        [System.IO.File]::WriteAllText($mainEx, $text.Replace('["Version"] = "dev build"', "[`"Version`"] = `"$version`""))
        Write-Host "REPENTOGON.Version: $version"
    }
}

Copy-Item (Join-Path $src 'changelog.txt') (Join-Path $Out 'rgon_changelog.txt')
Copy-Item (Join-Path $PSScriptRoot 'dropin\install.ps1') $Out
Copy-Item (Join-Path $PSScriptRoot 'dropin\uninstall.ps1') $Out
Copy-Item (Join-Path $PSScriptRoot 'dropin\install.bat') $Out
Copy-Item (Join-Path $PSScriptRoot 'dropin\uninstall.bat') $Out
Copy-Item (Join-Path $PSScriptRoot 'dropin\README-dropin.txt') $Out

# File list used by uninstall.ps1
Get-ChildItem -Recurse -File $Out | ForEach-Object { $_.FullName.Substring($Out.Length + 1) } |
    Where-Object { $_ -notin 'install.ps1', 'uninstall.ps1', 'install.bat', 'uninstall.bat', 'README-dropin.txt', 'files.txt' } |
    Set-Content -Encoding ascii (Join-Path $Out 'files.txt')
Write-Host "Drop-in package written to $Out"
