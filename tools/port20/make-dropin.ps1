# Assemble a drop-in REPENTOGON package for the stock Steam game folder (v1.9.7.20.J514).
#   powershell -ExecutionPolicy Bypass -File tools\port20\make-dropin.ps1 -BuildDir C:\IsaacBuild\rgon-port\build\Release -Out C:\IsaacBuild\rgon-port\dist\REPENTOGON-dropin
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

# Overlay for the game's resources folder. The game's own resources\scripts\main.lua, json.lua and
# enums.lua must stay the v1.9.7.20 originals (the upstream launcher also keeps the vanilla ones,
# patched down to .12), so REPENTOGON's legacy copies of main.lua / json.lua are left out.
$res = Join-Path $Out 'resources'
Copy-Item -Recurse (Join-Path $src 'repentogon\resources') $res
Remove-Item -Force (Join-Path $res 'scripts\main.lua'), (Join-Path $res 'scripts\json.lua') -ErrorAction SilentlyContinue
Copy-Item -Recurse (Join-Path $src 'libs\lua-compat-5.3\compat53') (Join-Path $res 'scripts\compat53')

Copy-Item (Join-Path $src 'changelog.txt') (Join-Path $Out 'rgon_changelog.txt')
Copy-Item (Join-Path $PSScriptRoot 'dropin\install.ps1') $Out
Copy-Item (Join-Path $PSScriptRoot 'dropin\uninstall.ps1') $Out
Copy-Item (Join-Path $PSScriptRoot 'dropin\README-dropin.txt') $Out

# File list used by uninstall.ps1
Get-ChildItem -Recurse -File $Out | ForEach-Object { $_.FullName.Substring($Out.Length + 1) } |
    Where-Object { $_ -notin 'install.ps1', 'uninstall.ps1', 'README-dropin.txt', 'files.txt' } |
    Set-Content -Encoding ascii (Join-Path $Out 'files.txt')
Write-Host "Drop-in package written to $Out"
