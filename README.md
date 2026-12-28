# REPENTOGON+

**REPENTOGON, running natively on the current Steam version of _The Binding of Isaac: Repentance+_ (v1.9.7.22.J527), with fixes and speed-ups on top.**
No launcher, no downgrade: install it once and start the game from Steam as usual.

![Title screen with REPENTOGON+ loaded](assets/port/title-plus.png)

Upstream [REPENTOGON](https://github.com/TeamREPENTOGON/REPENTOGON) is built for game version v1.9.7.12. To use it on a newer Steam copy, its launcher converts the game back to v1.9.7.12, so you play an older game build. This fork moves REPENTOGON itself forward to v1.9.7.22 instead:

- **Runs on the real 1.9.7.22 game.** Every game function, struct and code patch REPENTOGON relies on was re-located and checked against the 1.9.7.22 executable.
- **Drop-in install.** Copy it into the game folder, start from Steam. No launcher, no separate game copy.
- **Borderless fullscreen**, the same option as the original, so alt-tab is instant.
- **Modded items in the pause menu.** The "MY STUFF!" page shows modded collectibles, trinkets, cards, runes and pill effects with their real icons, names and descriptions instead of "Unknown".
- **Faster with big mod packs.** With Fiend Folio, StageAPI, EID and friends loaded, frames take about 0.9 ms less than with 2.0 (idle −46%, busy rooms −17 to −34%).
- **The full Lua API.** Rendering (`Renderer`, images, shapes, custom shaders), the mod loading screen, `Input`, and the new vanilla Repentance+ arguments all work.
- **Separate saves.** It keeps its own save files, created from your current save on first start, so your normal saves are never touched.

## Install

1. Download **`REPENTOGON-Plus-1.9.7.22-dropin.zip`** from the [latest release](../../releases/latest).
2. Close the game and extract the zip anywhere.
3. Double-click **`install.bat`**. It finds your Steam copy of the game, checks the version and backs up every file it replaces.
4. Start *The Binding of Isaac: Repentance+* from Steam.

You can tell it's running when the title screen says **REPENTOGON+** and the **`** key opens the REPENTOGON+ console. Upgrading from an older release: just run `install.bat` again.

**To uninstall**, double-click `uninstall.bat` (it restores the backed-up files) or use Steam → *Properties* → *Installed Files* → *Verify integrity of game files*.

> [!NOTE]
> A Steam game update replaces REPENTOGON's files with vanilla ones. Run `install.bat` again after an update, once a matching release is available.

### Options

| | |
|---|---|
| Borderless fullscreen | ` (REPENTOGON menu) → **Tools → Game Options → Visuals → Borderless Fullscreen**. It takes effect when the game's *Fullscreen* option is on. |
| Start without REPENTOGON | Add `-repentogonoff` to the game's Steam launch options. |
| Debug console window | Add `-console` to the Steam launch options. |
| Logs | `repentogon.log`, `repentogon_autoload.log` and `zhl.log` in the game folder. |

## Screenshots

| Pause menu, before | Pause menu, with this fork |
|---|---|
| ![Modded item shown as Unknown](assets/port/mystuff-before.png) | ![Modded items, trinket and card with icons and descriptions](assets/port/mystuff-cards.png) |

![Lua rendering API: images, shapes and a custom shader drawn by a mod](assets/port/render-api.png)

![REPENTOGON console running Lua in a run](assets/port/console.png)

## What's new in 2.2.0

- **Works on v1.9.7.22.J527**, the December 2026 game update. Release 2.1.x is for v1.9.7.20 only.
- **Existing saves carry over**, including a run in progress saved on v1.9.7.20.
- **Fixed a crash when using Tear Detonator.**
- **Fixed the Meat Cleaver angel key piece patch**, which resumed the game's code one byte off.

## What's new in 2.1.0

- **Fixed save & continue.** After *Save & Exit*, *Continue* was greyed out because the save-file functions were mapped in the old game's order.
- **Fixed a crash when unlocking an achievement.** The unlock popup now shows for vanilla and modded (e.g. Fiend Folio) achievements. Achievement 641, new in v1.9.7.20, counts as vanilla.
- **Lua rendering is back:** `Renderer` images and render-to-image, `Transformer`, `Isaac.DrawLine`/`DrawQuad`, `Renderer.LoadShader` + `Image:RenderWithShader`, per-sprite custom shaders (`Sprite:SetCustomShader`) and the mod loading screen.
- **Cards, runes and pills on "MY STUFF!"**, plus correct list icons for golden and modded smelted trinkets.
- **`Input.GetDeviceNameByIdx`, `GetFirstActionButton`, `GetActionButtons`** and the remaining Lua functions that were unavailable in 2.0 now work. All struct fields used by the Lua API were checked against the game.
- **Vanilla v1.9.7.20 arguments** are accepted, e.g. `ItemPool:GetCollectible`'s backup pool and `Game:Darken`'s instant flag.
- **Boss wave difficulty patch** applies again.
- **Performance:** game-function availability checks are a hash lookup instead of a list scan, and the overlay skips drawing when nothing is open.
- **Installer:** upgrading over an older release keeps the backup of your original game files, and uninstalling restores the folder exactly.
- **The REPENTOGON+ name in game:** title logo, window title and menus. The Lua API is still called `REPENTOGON`, so mods are unaffected.

## Compatibility and known limitations

Mods written for REPENTOGON work as they do upstream. Fiend Folio, StageAPI, EID and Mod Config Menu were tested. Remaining differences from upstream:

- Since v1.9.7.20 the keyboard is controller id **-2** (`Input.GetKeyboardDeviceId()`), as in vanilla. `ItemPool:GetCollectible` without a backup pool falls back like vanilla does.
- The Mesa (Linux/Proton) gold-shader fix is still off: the current shader needs a rewrite.
- A few internals have no v1.9.7.22 counterpart and are not used by the Lua API (`Menu_Title::Update` is inlined into its caller; the image cache release hook).

Please report problems in [Issues](../../issues) and attach `repentogon.log`.

## How the port was done

- [`tools/port/`](tools/port): the re-located function signatures for v1.9.7.22 and a verify script that checks every one is unique and in place (`python tools/port/verify_1.9.7.22.py --exe <unpacked isaac-ng.exe>`).
- [`port/`](port): the patch-site inventory. `port/patch-table.tsv` lists all 745 hand-written patches and their v1.9.7.20 status.
- [`tools/port20/`](tools/port20): Ghidra and analysis helpers, and the drop-in packaging.
- [`autoload/`](autoload): the drop-in loader. It lives in REPENTOGON's own `Lua5.3.3r.dll`, which the game loads by itself, and starts REPENTOGON before the game initialises.

## Building

Requires Windows, Git, CMake 3.13+ and Visual Studio 2022 (C++ desktop workload, x86).

```bat
git clone --recursive https://github.com/dfrnoch/REPENTOGON-Plus
cd REPENTOGON-Plus
cmake -G "Visual Studio 17 2022" -A Win32 -B build
cmake --build build --config Release -- /m
powershell -ExecutionPolicy Bypass -File tools\port20\make-dropin.ps1 -BuildDir build\Release -Out dist\REPENTOGON-dropin
```

The platform **must** be Win32. `dist\REPENTOGON-dropin` is the same package as the release zip. Set `REPENTOGON_PERF=1` to log frame and Lua timings (see AGENTS.md).

## Credits and license

REPENTOGON is the work of [TeamREPENTOGON](https://github.com/TeamREPENTOGON/REPENTOGON) and its contributors; this fork only ports it to a newer game version. Lua API documentation: [repentogon.com/docs](https://repentogon.com/docs.html). Please don't report issues with this fork upstream.

REPENTOGON is licensed under the GNU General Public License version 2. LibZHL is licensed under the MIT license: everything in `libzhl` and `libzhlgen` is MIT, except `libzhl/functions` and `libzhl/IsaacRepentance_static.cpp`, which are part of REPENTOGON. Folders in `libs` are external dependencies with their own licenses.

REPENTOGON does not collect or transmit any user data.

*The Binding of Isaac* is © Edmund McMillen / Nicalis. This project is not affiliated with them or with TeamREPENTOGON.
