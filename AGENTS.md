# AGENTS.md

Notes for coding agents and contributors working on this repository.

## What this is
A fork of [REPENTOGON](https://github.com/TeamREPENTOGON/REPENTOGON) ported to run natively on *The Binding of Isaac: Repentance+* **v1.9.7.22.J527** (the current Steam build), installed as a drop-in (no launcher, no downgraded exe).

## Layout
- `libzhl/functions/*.zhl`: signatures, struct layouts and vtables of the game, targeting v1.9.7.22. Each ported entry carries a `// PORT 1.9.7.22: <grade> .12 <addr> -> .20 <addr> -> .22 <addr>` note (`PORT 1.9.7.20` notes on struct fields still hold unless a `1.9.7.22` note follows); `ASM.zhl` holds the hand-written patch sites.
- `repentogon/`: the REPENTOGON DLL (hooks, ASM patches, Lua API, ImGui). Port-specific code is in `repentogon/Patches/` (e.g. `BorderlessFullscreen.cpp`, `ModdedItemInfoDisplay.cpp`).
- `autoload/`: the drop-in loader compiled into `Lua5.3.3r.dll`.
- `tools/port/`: v1.9.7.22 signature data and `verify_1.9.7.22.py`.
- `port/`: patch-site inventory (`patch-table.tsv`) and per-group tables.
- `tools/port20/`: analysis helpers, `make-dropin.ps1` and the `dropin/` install scripts.

## Build
Windows, Visual Studio 2022 (x86), CMake. The platform must be Win32:
```
cmake -G "Visual Studio 17 2022" -A Win32 -B build
cmake --build build --config Release -- /m
powershell -ExecutionPolicy Bypass -File tools\port20\make-dropin.ps1 -BuildDir build\Release -Out dist\REPENTOGON-dropin
```
For a release, configure with the version, quoted: `cmake ... "-DCMAKE_REPENTOGON_VERSION=2.2.0"`. Unquoted, PowerShell passes `-DCMAKE_REPENTOGON_VERSION=2` and `.1.0` as two arguments and the build gets version "2". The version appears in the window title, and `make-dropin.ps1` writes it into the package's `REPENTOGON.Version` (the title screen label).

## Rules of thumb
- **Addresses need evidence.** A signature matching exactly once is not proof: several upstream patterns match the wrong function in newer builds. Hex patterns also live in C++ (`SigScan` calls and pattern tables), not only in the `.zhl` files. Confirm a function by callers/callees, strings, vtable slot or Lua registration, and record the grade in the PORT note.
- **Prefer degrading to crashing.** If a game definition can't be resolved, disable the dependent feature with a log line instead of guessing.
- After changing any `.zhl` file, run `python tools/port/verify_1.9.7.22.py --exe <unpacked isaac-ng.exe>`; every ported entry must stay unique and in place.
- Keep save compatibility: this build uses its own `rgon_v20_*` save files. Don't make it write the vanilla or v1.9.7.12 REPENTOGON saves.
- Test in a copy of the game folder, never by editing a user's install directly.
- `Definition::IsResolved` / `ZHL_RESOLVED` are fine on hot paths (hash lookup after `Definition::Init`), but prefer caching the result at the call site.

## Profiling
`repentogon/Patches/PerfMetrics.cpp` is inert unless environment variables are set when the game starts (files are written to the game folder):
- `REPENTOGON_PERF=1`: `perf_frames.csv` (per frame: `Manager::Update`/`Render` time, gap to the next frame, time in the outermost Lua call) and `perf_callbacks.csv` (cumulative Lua time and calls per callback id, every 300 frames).
- `REPENTOGON_PERF_SAMPLE=1`: 1 ms main-thread sampler (EIP plus return addresses found on the stack) in `perf_samples.bin`, module bases in `perf_modules.txt`; symbolise with the PDBs.
- `REPENTOGON_PERF_LUAPROF=1`: LuaJIT's sampling profiler, aggregated stacks per 300 frames in `perf_luaprof.txt`. Ticks that fire in native code are delivered at the next Lua entry, so one-frame stacks there are not Lua time.

To measure frame cost rather than the 60 fps cap, the frame limiter in IsaacMain (v1.9.7.20: `push [ebp-0x524]; call [Sleep]` at 0x946a4e and the spin `ja 0x946ae7` at 0x946b00) can be NOPed in a test process; the game then runs faster than real time and menu input becomes unreliable, so patch it only once a run has started.
