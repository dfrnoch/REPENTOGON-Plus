# Porting REPENTOGON's hand-written patches from v1.9.7.12.J273 to v1.9.7.20.J514

Context: REPENTOGON (Isaac script extender, GPL-2) is being ported to run natively on the latest
Steam build of The Binding of Isaac: Repentance+, v1.9.7.20.J514. Upstream targets v1.9.7.12.J273.
Worktree: `C:\IsaacBuild\rgon-port\wt-patches` (branch `port-patches`). Another agent re-resolves the
function signatures / struct fields / vtables in `libzhl/functions/*.zhl` elsewhere: **never edit
anything under `libzhl/functions/`**. Do NOT run the game, do NOT touch the Steam folder or
Documents\My Games. Do NOT commit (the coordinator commits). Prefer correctness over coverage.

Exes (SteamStub stripped, image base 0x400000):
- old: `C:\IsaacBuild\rgon-port\isaac-ng-1.9.7.12-rgon.exe.unpacked.exe`
- new: `C:\IsaacBuild\rgon-port\isaac-ng-1.9.7.20.exe.unpacked.exe`

## How patches find code
- `asm Name "pattern";` lines in `libzhl/functions/ASM.zhl` become `AsmDefinitions::Name`; code calls
  `sASMDefinitionHolder->GetDefinition(&AsmDefinitions::Name)`. ALL defs are scanned at startup; a def
  that doesn't match shows an error box and returns null (patching null = crash). So every def kept in
  ASM.zhl must match in .20, and its FIRST match (SigScan scans the whole image from the base and
  returns the first hit) must be the intended site.
- Inline `SigScan scanner("pattern"); scanner.Scan(); scanner.GetAddress()` in the C++ (same semantics).
- Pattern syntax: hex bytes, `??` wildcard; `(`/`)`, `.`, `!` are rare modifiers (see libzhl/SigScan.cpp).
- Patch code then uses hand-written offsets: `(char*)addr + N` (patch point / jump-back / copied bytes
  `ByteBuffer().AddAny((char*)addr, N)`), raw instruction bytes in `AddBytes("\x..")` (often re-emitting
  the overwritten instructions, which embed stack-frame offsets like `[ebp-0x468]` and struct offsets),
  `Push(Registers::EBP, -0x38)`, `MoveFromMemory(reg, off, reg)`, `LoadEffectiveAddress(...)`, register
  choices, and inline struct offsets in C++ (`*(int*)((char*)obj + 0x1234)`). `PatchAt(addr, &patch)`
  overwrites 5 bytes with a jmp (the patch must restore/re-emit whatever instructions it overwrote and
  jump back to an instruction boundary); `FlatPatch` writes bytes in place.

## Tools (run from `C:\IsaacBuild\rgon-port\wt-patches\tools\port20`, Python)
- `python site.py show --asm NAME [--before 0x30 --len 0x80]` (or `--pattern P`, or `--va12 0x..`
  `[--va20 0x..]`): .12/.20 match lists, side-by-side disassembly around the site (offsets relative to
  the site, `>>` marks it), Ghidra function containing it, and an instruction-aligned comparison
  (`shape_same` = same instruction shapes; `valdiffs` = same shape but different disp/imm values).
- `python site.py find PATTERN` - counts/addresses in .12 and .20 (use it to validate every new pattern:
  exactly one .20 match, or at least the FIRST .20 match is the right site; aim for 1 match).
- `python site.py locate --asm NAME` - fuzzy counterpart candidates in .20 (4-gram votes + alignment).
  Candidates are hints, NOT proof. Unique pattern matches have been false before (e.g. short patterns
  hit unrelated functions in .20): always confirm by comparing the surrounding code and the enclosing
  function (Ghidra) in both builds.
- `python site.py func 12|20 0xVA`, `python site.py dis 12|20 0xVA [len]`.
- `python site.py decomp 12|20 0xVA[,0xVA]` - Ghidra decompilation of the containing function(s)
  (serialised by a lock, ~20-60 s per call; results cached in port-work/decomp). Use it when the code
  shape changed and you need to understand what the patch hooks.
- Note: `C:\IsaacBuild\rgon-port\zhl-1.9.7.12-rgon.json` / `zhl-1.9.7.20.json` map zhl function names to
  RAW FILE OFFSETS ("va" field) - add 0x400C00 to get the VA for .text.
- Your work list: `C:\IsaacBuild\rgon-port\port-work\groups\<GROUP>.json` (one entry per pattern:
  status from the automatic scan, .12/.20 matches, comparison, `located` candidates for missing ones).
  Statuses: ok (same shape + values in the checked window), ok-valdiffs (same shape, some disp/imm
  differ - check whether the patch re-emits/depends on them), *-multi (several .20 matches: make sure the
  first is right), shape-diff (the .20 first match differs in shape - often a FALSE match), missing (no
  .20 match), relocated / ambiguous (a relaxed search found candidates). The "window" checked is the
  pattern length or the largest `(char*)addr + N` seen near the use (heuristic: re-check yourself).

## What to do for each item in your group
1. Read the patch code that uses it (and the ASM.zhl comment). Find the .12 site, understand which
   instructions are overwritten / re-emitted / jumped back to, and which constants the patch embeds.
2. Find the .20 site and confirm it is the same logic (surrounding code + enclosing function).
3. Fix:
   - Inline SigScan in C++: edit the pattern in place (keep the old one in a trailing comment
     `// 1.9.7.12: <old>`), and fix offsets/constants/register usage in the patch code.
   - ASM.zhl def: you cannot edit ASM.zhl. Write the replacement line to
     `C:\IsaacBuild\rgon-port\port-work\asm-proposals\<GROUP>.zhl` as
     `asm Name "newpattern"; // <old pattern> | <note>` (or `REMOVE Name // reason`), and fix the C++
     that uses it. Only propose defs whose first use is in your files (the group json lists them); if
     a def is also used by another group's file, mention it in your notes.
   - Patch code: update stack/struct offsets, copied-instruction lengths, jump-back offsets, register
     assumptions, re-emitted bytes. If the code shape changed, rewrite the patch for the new shape.
     Keep REPENTOGON's behaviour; add a short `// 1.9.7.20:` comment where you changed something
     non-obvious.
   - Vanilla bug-fix patches that the game itself fixed in 1.9.7.13+ (ASMFixes etc. say "fixed in
     1.9.7.13"): verify in the .20 code that the fix is present; if so, disable the patch (early
     `return`/skip with a `// 1.9.7.20: obsolete, vanilla fixed in 1.9.7.13 (<evidence>)` comment) and
     propose `REMOVE` for its ASM defs. Remove the `AsmDefinitions::X` references from the disabled
     code (wrap the old body in `#if 0 ... #endif` is fine) so a REMOVEd def doesn't break the build.
   - If you can't port something confidently: disable it the same way with a `// 1.9.7.20: DISABLED,
     unported: <reason>` comment + REMOVE proposal, and mark it UNCERTAIN/DISABLED in the table.
     Never leave a patch that would write to a wrong or null address.
   - Inline struct offsets in C++ that are NOT patch-site relative (e.g. `*(T*)((char*)player + 0x1F08)`):
     check them too (find an instruction in both builds that accesses the same field) and fix.
4. Record every item (including the ones that were already OK) as one row in
   `C:\IsaacBuild\rgon-port\port-work\table\<GROUP>.tsv` with TAB-separated columns:
   `file<TAB>name (ASM def or file:line)<TAB>purpose (short)<TAB>.12 addr<TAB>.20 addr<TAB>status<TAB>note`
   Status one of: OK, OK-NEWPATTERN, OK-OFFSETS (constants/offsets changed), REWRITTEN, OBSOLETE,
   DISABLED, UNCERTAIN (patched but needs runtime check; say why).
5. Edit files with the Edit tool. Other agents work on OTHER files at the same time (group A and B share
   ASMVanillaFeatures.cpp: re-read before each edit; keep edits local to your functions). Don't
   reformat files, don't touch files outside your list except to read them.

Struct layout hint: many fields moved (e.g. Game fields ~+0xA98 or +0x920 in places, EntityPlayer
some +0x24). Derive each from the code, never guess. If a needed struct field is accessed via the
generated `IsaacRepentance.h` (zhl struct definitions), it is the other agent's job - just note it.

Finish with a short summary: counts per status, anything risky, and any def/offset you're unsure of.
