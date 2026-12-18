#include "ASMPatcher.hpp"
#include "../ASMPatches.h"

#include "../ModReloading.h"

// Skip Render Names entirely 
void PatchModMenu_Font(const char* sig) {
	SigScan scanner(sig);
	scanner.Scan();
	void* addr = scanner.GetAddress();
	ZHL::Log("[REPENTOGON] Patching Menu_Mods::Render() to skip font rendering at %p \n", addr);

	ASMPatch patch;
	patch.AddBytes("\x83\xc4\x24"); // add esp, 0x24
	sASMPatcher.FlatPatch(addr, &patch, true);
}

void ASMPatchModsMenu() {
	// 1.9.7.20: the font draw call still takes 0x24 bytes of stack args (callee cleans), so "add esp, 0x24" is still correct.
	PatchModMenu_Font("e8????????8d8d????????e8????????8d8d????????e8????????8b95????????83c604"); // 1.9.7.12: e8????????8d8d????????e8????????8d8d????????e8????????8b8d????????83c604
	PatchModMenu_Font("e8????????8d8d????????e8????????8d8d????????e8????????8bbd");
	PatchModMenu_Font("e8????????8d8d????????e8????????8d8d????????e8????????8b45??83c02d");  // Actually Menu_CustomChallenge::Render()
}
void ASMPatchMenuOptionsLanguageChange() {
	// before lua reset in MenuOptions::Update
	// this only happens when switching the language in the Options menu.
	// 1.9.7.20: the inlined lua reset in Menu_Options::Update became "test esi,esi; je; mov ecx,[luaengine]; call <lua reset>";
	// we overwrite the je (+ start of the mov) with the call to GameRestart, which never returns, as before.
	SigScan scanner("74218b0d????????e8????????8d8e"); // 1.9.7.12: 743e8b35????????68????????6a00e8????????83c408
	scanner.Scan();
	void* addr1 = scanner.GetAddress();
	ZHL::Log("[REPENTOGON] Patching options menu language change operate at %p.\n", addr1);
	ASMPatch patch;
	patch.AddInternalCall(GameRestart);
	sASMPatcher.PatchAt(addr1, &patch);
}

// We shouldn't allow REPENTOGON online, even unmodded, as our patches can cause desyncs.
// However, we still want to allow singleplayer dailies.
// Forbid selecting any options except for "Daily Run". On the daily menu, forbid "Multiplayer".

// The easiest way to patch this is to force the cursor on state 3 at all times, which is "Daily Run".
// Then, jmp over the section that handles accepting up/down inputs.
void ASMPatchOnlineSelection() {
	// 1.9.7.20: the "menu up" input check is now a virtual call on the input manager; patch at its "mov eax, [inputmanager]".
	SigScan scanner("a1????????8d4df86a006a00518b4074b9????????68????????6affc745f816000000"); // 1.9.7.12: 6a006aff6a16b9????????e8????????84c074??8b87
	scanner.Scan();
	void* addr = scanner.GetAddress();

	SigScan jumpSig("8b87????????85c075??5068????????eb");
	jumpSig.Scan();
	void* jumpAddr = jumpSig.GetAddress();

	ASMPatch patch;
	patch.AddBytes("\xC7\x87\x2C\x02").AddZeroes(2).AddBytes("\x03").AddZeroes(3) // mov dword ptr ds:[edi+22C], 3
		.AddBytes("\xC7\x87\x30\x02").AddZeroes(2).AddBytes("\x03").AddZeroes(3)  // mov dword ptr ds:[edi+22C], 3
		.AddRelativeJump(jumpAddr);

	sASMPatcher.PatchAt(addr, &patch);
}

// Daily menu has two different sections for whether the menu is incrementing or decrementing.
// Handle both cases. We need to skip over state 1 which is the multiplayer option.
void ASMPatchDailySelection() {
	SigScan incScanner("83f8047c??c747??00000000");
	incScanner.Scan();
	void* incAddr = incScanner.GetAddress();

	SigScan incJmp("8b0f85c074??83f801");
	incJmp.Scan();
	void* incJmpAddr = incJmp.GetAddress();


	ASMPatch incPatch;
	incPatch.AddBytes("\x83\xF8\x01") // cmp dword ptr ds:[edi+0x8], 1
		.AddBytes("\x75\x04") // jnz 0x4
		.AddBytes("\x40") // inc eax
		.AddBytes("\x89\x47\x08") // mov dword ptr ds:[edi+0x8], eax
		.AddBytes("\x83\xF8\x04") // cmp eax, 4
		.AddConditionalRelativeJump(ASMPatcher::CondJumps::JL, incJmpAddr)
		.AddRelativeJump((char*)incAddr + 0x5);

	sASMPatcher.PatchAt(incAddr, &incPatch);

	SigScan decScanner("85c074??83f80175??833f02");
	decScanner.Scan();
	void* decAddr = decScanner.GetAddress();

	SigScan decJmp1("833f0274??48894708eb"); // 1.9.7.12: 833f0274 (its first 1.9.7.20 match is an unrelated function)
	decJmp1.Scan();
	void* decJmpAddr1 = decJmp1.GetAddress();

	SigScan decJmp2("85c00f89????????c747??03000000"); // 1.9.7.12: 85c079??c747??03000000 (jns is now rel32)
	decJmp2.Scan();
	void* decJmpAddr2 = decJmp2.GetAddress();


	ASMPatch decPatch;
	decPatch.AddBytes("\x83\xF8\x01") // cmp eax, 1
		.AddBytes("\x75\x04") // jnz 0x4
		.AddBytes("\x48") // dec eax
		.AddBytes("\x89\x47\x08") // mov dword ptr ds:[edi+0x8], eax
		.AddBytes("\x85\xC0") // test eax,eax
		.AddConditionalRelativeJump(ASMPatcher::CondJumps::JZ, decJmpAddr1)
		.AddBytes("\x83\xF8\x01") // cmp eax, 1
		.AddConditionalRelativeJump(ASMPatcher::CondJumps::JNZ, decJmpAddr2)
		.AddRelativeJump(decJmpAddr1);

	sASMPatcher.PatchAt(decAddr, &decPatch);
}

void ASMPatchOnlineMenu() {
	ASMPatchOnlineSelection();
	ASMPatchDailySelection();
}