REPENTOGON for The Binding of Isaac: Repentance+ v1.9.7.20.J514 - drop-in install
================================================================================

No launcher, no downgrade: the stock Steam isaac-ng.exe loads REPENTOGON by itself.

How it works
  isaac-ng.exe imports Lua5.3.3r.dll from its own folder. REPENTOGON ships its own Lua5.3.3r.dll
  (a LuaJIT build), and that DLL contains a small autoloader: when the game starts it waits for the
  C runtime start-up (after Steam's DRM wrapper, before the game's own initialisation and main()),
  then loads zhlLoader.dll, which loads libzhl.dll and zhlREPENTOGON.dll and patches the game.

Install
  1. Close the game.
  2. Run:  powershell -ExecutionPolicy Bypass -File install.ps1
     (or copy every file and folder of this package, except the .ps1/.txt files, into
      ...\steamapps\common\The Binding of Isaac Rebirth\  - keep a copy of the original Lua5.3.3r.dll)
  3. Start the game from Steam.

Files placed in the game folder
  Lua5.3.3r.dll (replaces the game's), zhlLoader.dll, libzhl.dll, zhlREPENTOGON.dll, freetype.dll,
  resources-repentogon\ (REPENTOGON data), resources\scripts\{enums_ex,main_ex}.lua + ffi\,
  repentogon_*\, compat53\ and a few resources\rooms / resources\shaders files.
  The game's own resources\scripts\main.lua, enums.lua and json.lua are NOT replaced.

Options
  -repentogonoff        (Steam launch option) start without REPENTOGON. Note that the LuaJIT
                        Lua5.3.3r.dll stays in place; for a fully vanilla game run uninstall.ps1 or
                        Steam > Properties > Installed Files > Verify integrity.
  -console              open REPENTOGON's debug console window.
  REPENTOGON_IGNORE_VERSION=1 (environment) skip the game-version question after a Steam update.

Logs (game folder): repentogon_autoload.log, repentogon.log, zhl.log
Saves: REPENTOGON keeps its own save file next to the vanilla one
  (Documents\My Games\Binding of Isaac Repentance+\Repentogon\) and syncs it with the vanilla save.

Uninstall
  powershell -ExecutionPolicy Bypass -File uninstall.ps1   (restores the original files)
