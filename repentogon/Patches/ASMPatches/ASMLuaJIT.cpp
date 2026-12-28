#include "ASMDefinition.h"
#include "ASMPatcher.hpp"
#include "ASMTweaks.h"
#include "IsaacRepentance.h"
#include "SigScan.h"
#include "../../REPENTOGONOptions.h"

// Room::Init manually invokes a full gc cycle, adding significant delay to room transitions
// for a pitiful gain of a few mb over standard gc (which immediately return afterwards!)
// Just skipping this makes room transitions fast again for, effectively, free.
void ASMPatchLuaGC()
{
	// 1.9.7.20: block was reordered (g_LuaEngine is now spilled to [ebp-0x548] inside it, and jumping past the
	// log call would leave the following "add esp, 0x10" unbalanced). Instead of skipping the block, turn the
	// lua_gc(L, LUA_GCCOLLECT, 0) call into a harmless lua_gc(L, LUA_GCCOUNT, 0).
	SigScan scanner("6a006a02ff76??89b5????????ffd783c40c6a006a04"); // 1.9.7.12: 8b3d????????8b35????????6a00 (then jmp +0x3E)
	if (!scanner.Scan()) {
		// 1.9.7.22: the game no longer runs a full collection in Room::Init, so there is nothing to patch.
		printf("[REPENTOGON] Room::Init has no GC cycle, nothing to patch\n");
		return;
	}

	ASMPatch patch;
	void* addr = (char*)scanner.GetAddress() + 0x3; // the imm8 of "push 2" (LUA_GCCOLLECT)

	patch.AddBytes("\x03"); // LUA_GCCOUNT
	sASMPatcher.FlatPatch(addr, &patch);

	printf("[REPENTOGON] Patching out Room::Init GC at %p\n", addr);
}

void __stdcall UpdateLoadingMessageTrampoline(ModEntry* mod) {
	std::string loadMessage = std::string("Loading ") + mod->_name + "...";

	REPENTOGON::UpdateProgressDisplay(loadMessage.c_str());
}

void ASMPatchLuaLoadMessage() {

	// 1.9.7.20: ModManager::LoadConfigs (0x8fe890) loop was restructured: the ModEntry* is now in ECX
	// (mov ecx,[esi]; cmp byte [ecx+0xfd],0; je skip) followed by "call rel32" (thiscall on the mod).
	// Hook that call instead and re-issue it with its decoded target.
	SigScan scanner("8b0e80b9????????000f84????????e8????????a1"); // 1.9.7.12: 050001000033ff (hooked "add eax,0x100" with EAX = ModEntry*)
	if (!scanner.Scan()) {
		printf("[REPENTOGON] [ERROR] Unable to find signature for Lua mod loading messages patch\n");
		return;
	}

	ASMPatch::SavedRegisters reg(ASMPatch::SavedRegisters::GP_REGISTERS_STACKLESS, true);
	ASMPatch patch;

	void* addr = (char*)scanner.GetAddress() + 0xF; // call rel32
	void* callTarget = (char*)addr + 5 + *(int32_t*)((char*)addr + 1);

	patch.PreserveRegisters(reg)
		.Push(ASMPatch::Registers::ECX) // ModEntry*
		.AddInternalCall(UpdateLoadingMessageTrampoline)
		.RestoreRegisters(reg)
		.AddInternalCall(callTarget) // overwritten call, ECX = ModEntry*
		.AddRelativeJump((char*)addr + 0x5);
	sASMPatcher.PatchAt(addr, &patch);

	printf("[REPENTOGON] Patching Lua mod loading messages at %p\n", addr);
}