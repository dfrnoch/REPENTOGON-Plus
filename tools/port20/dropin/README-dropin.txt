REPENTOGON+ (REPENTOGON for The Binding of Isaac: Repentance+ v1.9.7.20.J514) - drop-in install
================================================================================

No launcher, no downgrade: the stock Steam isaac-ng.exe loads REPENTOGON by itself.

How it works
  isaac-ng.exe imports Lua5.3.3r.dll from its own folder. REPENTOGON ships its own Lua5.3.3r.dll
  (a LuaJIT build), and that DLL contains a small autoloader: when the game starts it waits for the
  C runtime start-up (after Steam's DRM wrapper, before the game's own initialisation and main()),
  then loads zhlLoader.dll, which loads libzhl.dll and zhlREPENTOGON.dll and patches the game.

Install
  1. Close the game.
  2. Double-click install.bat (it finds the Steam game folder by itself), or run:
           powershell -ExecutionPolicy Bypass -File install.ps1 [-GameDir <folder>] [-Yes]
     (-Yes: don't ask for confirmation when the game version is not 1.9.7.20.J514; only warn)
     (or copy every file and folder of this package, except the .ps1/.txt files, into
      ...\steamapps\common\The Binding of Isaac Rebirth\  - keep a copy of the original Lua5.3.3r.dll)
  3. Start the game from Steam.

Files placed in the game folder
  Lua5.3.3r.dll (replaces the game's), zhlLoader.dll, libzhl.dll, zhlREPENTOGON.dll, freetype.dll,
  resources-repentogon\ (REPENTOGON data), resources\scripts\{enums_ex,main_ex}.lua + ffi\,
  repentogon_*\, compat53\ and a few resources\rooms / resources\shaders files.
  resources\scripts\main.lua is replaced by REPENTOGON's copy (as in upstream releases; the original
  is backed up). The game's own enums.lua and json.lua are NOT replaced.

Borderless fullscreen
  REPENTOGON+ menu (` key) > Tools > Game Options > Visuals > "Borderless Fullscreen" (also
  Options.UseBorderlessFullscreen in Lua). On: fullscreen is a borderless monitor-sized window that
  alt-tabs normally. Off: exclusive fullscreen. Stored in the game's options.ini as
  UseExclusiveFullscreen (inverted; 0 = borderless, the game's default).

Options
  -repentogonoff        (Steam launch option) start without REPENTOGON. Note that the LuaJIT
                        Lua5.3.3r.dll stays in place; for a fully vanilla game run uninstall.ps1 or
                        Steam > Properties > Installed Files > Verify integrity.
  -console              open REPENTOGON's debug console window.
  REPENTOGON_IGNORE_VERSION=1 (environment) skip the game-version question after a Steam update.

Logs (game folder): repentogon_autoload.log, repentogon.log, zhl.log
Saves: REPENTOGON keeps its own save files next to the vanilla ones and syncs them with the vanilla save:
  local  Documents\My Games\Binding of Isaac Repentance+\Repentogon\rgon_v20_persistentgamedata<N>.dat
  cloud  rgon_v20_steam_persistentgamedata<N>.dat (Steam Cloud, same folder as the vanilla cloud saves)
  plus savesyncstatus_v20.json / rgon_v20_savesyncstatus.json and inputconfigs_rgon_v20.dat.
  These names differ from the 1.9.7.12 launcher build (rgon_persistentgamedata<N>.dat), so that build's
  641-achievement saves are never overwritten with 642-achievement ones. On first start a missing
  rgon_v20 save is created from the vanilla 1.9.7.20 save. gamestate<N>.dat (run-in-progress) is shared
  with vanilla, as upstream does.

Uninstall
  Double-click uninstall.bat, or: powershell -ExecutionPolicy Bypass -File uninstall.ps1
  (restores the original files)
