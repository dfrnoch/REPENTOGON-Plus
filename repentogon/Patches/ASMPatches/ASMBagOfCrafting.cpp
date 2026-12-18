#include "IsaacRepentance.h"

#include "ASMDefinition.h"
#include "ASMPatcher.hpp"
#include "../XMLData.h"
#include "../ASMPatches.h"
#include "LuaCore.h"
#include "../../LuaClasses.h"
#include "HookSystem.h"
#include "../EntityConfigEx.h"

bool __stdcall CanPickupBePickedUp(Entity_Pickup* pickup, const bool ignorePrice, const bool boomerang, const int meleeVariant) {
	if (EntityConfigEx::EntityEx* ex = EntityConfigEx::GetEntityEx(pickup->_type, pickup->_variant, pickup->_subtype)) {
		const bool hasCraftingPickups = !ex->GetBagOfCraftingPickups().empty() && ex->GetBagOfCraftingPickups().front() > 0;
		std::optional<bool> collideOverride = boomerang ? ex->GetPickupBoomerangOverride() : ex->GetPickupMeleeCollideOverride();
		if (!boomerang && meleeVariant == 4 && hasCraftingPickups) {
			collideOverride = true;
		}
		if (collideOverride.has_value()) {
			return *collideOverride && (ignorePrice || pickup->_price == 0);
		}
	}
	return pickup->CanBePickedUp(ignorePrice);
}
void PatchCanPickupBePickedUp(const bool boomerang) {
	void* addr = sASMDefinitionHolder->GetDefinition(boomerang ? &AsmDefinitions::CanPickupBoomerang : &AsmDefinitions::CanPickupMelee);

	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::Registers::GP_REGISTERS_STACKLESS & ~ASMPatch::SavedRegisters::Registers::EAX, true);
	ASMPatch patch;
	patch.Pop(ASMPatch::Registers::EAX)
		.PreserveRegisters(savedRegisters);
	if (boomerang) {
		patch.Push(0);
	} else {
		patch.Push(ASMPatch::Registers::ESI);  // meleeVariant
	}
	patch.Push(boomerang)
		.Push(ASMPatch::Registers::EAX)  // ignorePrice
		.Push(ASMPatch::Registers::ECX)  // Entity_Pickup*
		.AddInternalCall(CanPickupBePickedUp)
		.RestoreRegisters(savedRegisters)
		.AddRelativeJump((char*)addr + 0x5);
	sASMPatcher.PatchAt(addr, &patch);
}
void PatchCanPickupBePickedUpJawBone() {
	void* addr = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::CanPickupJawboneInlinedStart);
	void* exitTrue = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::CanPickupJawboneInlinedTrue);
	void* exitFalse = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::CanPickupJawboneInlinedFalse);

	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::Registers::GP_REGISTERS_STACKLESS, true);
	ASMPatch patch;
	patch.PreserveRegisters(savedRegisters)
		.Push(0)
		.Push(true)  // boomerang
		.Push(false)  // ignorePrice
		.Push(ASMPatch::Registers::ESI)  // Entity_Pickup*
		.AddInternalCall(CanPickupBePickedUp)
		.AddBytes("\x84\xC0")  // TEST AL, AL
		.RestoreRegisters(savedRegisters)
		// 1.9.7.20: re-emit the overwritten MOV EAX, [ESI+0x2C] (pickup variant): the exitTrue code does CMP EAX, 0x14.
		// (Missing upstream; harmless on exitFalse, which reloads EAX. MOV does not affect the flags.)
		.AddBytes(ByteBuffer().AddAny((char*)addr, 0x3))
		.AddConditionalRelativeJump(ASMPatcher::CondJumps::JNZ, exitTrue)
		.AddRelativeJump(exitFalse);
	sASMPatcher.PatchAt(addr, &patch);
}

bool __stdcall TryAddToBagOfCraftingTrampoline(Entity_Player* player, Entity_Pickup* pickup, int* bagOfCraftingPickups) {
	if (pickup->_price != 0 && !pickup->CanPickupShopItem(player)) {
		return false;
	}

	int8_t numInitialPickups = 0;
	int8_t initialPickups[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };

	EntityConfigEx::EntityEx* ex = EntityConfigEx::GetEntityEx(pickup->_type, pickup->_variant, pickup->_subtype);
	
	if (ex && !ex->GetBagOfCraftingPickups().empty()) {
		const std::vector<int>& xmlPickups = ex->GetBagOfCraftingPickups();
		for (uint8_t i = 0; i < 8 && i < xmlPickups.size(); i++) {
			initialPickups[i] = xmlPickups[i];
			numInitialPickups++;
		}
	} else {
		initialPickups[0] = bagOfCraftingPickups[0];
		initialPickups[1] = bagOfCraftingPickups[1];
		if (initialPickups[0] > 0) numInitialPickups++;
		if (initialPickups[1] > 0) numInitialPickups++;
	}

	int8_t callbackResultPickups[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	bool useCallbackResult = false;

	// MC_TRY_ADD_TO_BAG_OF_CRAFTING
	const int callbackid = 1015;
	if (CallbackState.test(callbackid - 1000)) {
		lua_State* L = g_LuaEngine->_state;
		lua::LuaStackProtector protector(L);
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_LuaEngine->runCallbackRegistry->key);

		lua::LuaCaller caller(L);
		caller.push(callbackid)
			.push(pickup->_variant)
			.pushClassPtr<LuaEntityPlayer>(player)
			.pushClassPtr<LuaEntityPickup>(pickup)
			.pushTable(numInitialPickups, 0);
		for (int i = 0; i < 8; i++) {
			if (initialPickups[i] > 0) {
				lua_pushinteger(L, initialPickups[i]);
				lua_rawseti(L, -2, i+1);
			} else {
				break;
			}
		}
		lua::LuaResults result = caller.call(1);

		if (!result) {
			if (lua_istable(L, -1)) {
				useCallbackResult = true;
				int tablesize = (int)lua_rawlen(L, -1);
				for (int i = 1; i <= 8 && i <= tablesize; i++) {
					int value = lua::callbacks::ToInteger(L, i);
					if (value > 0 && value < 30) {
						callbackResultPickups[i - 1] = value;
					} else {
						break;
					}
				}
			} else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
				return false;
			}
		}
	}

	memcpy(bagOfCraftingPickups, useCallbackResult ? callbackResultPickups : initialPickups, 8);  // forgive me
	return useCallbackResult ? callbackResultPickups[0] > 0 : initialPickups[0] > 0;
}

// 1.9.7.20: Entity_Player::TryAddToBagOfCrafting is now an EBP frame (no ESP alignment). All locals are EBP-relative:
//   chosen types int[2] at [EBP-0x50], pickup at [EBP-0x48], belial flag byte at [EBP-0x51] (offsets read from the defs).
// The decision paths now merge at `mov esi,[ebp-0x48]` / `xor ebx,ebx; xor eax,eax` (some paths jump directly to the XORs),
// followed by the 0x15-byte loop counting the filled bag slots (EBX = count). There is no 5-byte non-jump-target window
// there anymore, so the main patch hooks the start of that counting loop (whose only external entry is its first byte),
// and re-emits the whole loop (position independent: its short jumps stay inside the block or land on its end).
// The "invalid pickup" block is now `xor al,al; pop edi; pop esi; pop ebx` (5 bytes) + cookie check + `ret 4`.
void TryAddToBagOfCraftingPatches() {
	const int8_t chosenTypeEbpOffset = *(int8_t*)((char*)sASMDefinitionHolder->GetDefinition(&AsmDefinitions::TryAddToBagOfCraftingChosenTypeEspOffset) + 0x2);  // mov dword ptr [ebp-0x50], 0x13
	const int8_t secondChosenTypeEbpOffset = chosenTypeEbpOffset + 0x4;
	const int8_t pickupEbpOffset = *(int8_t*)((char*)sASMDefinitionHolder->GetDefinition(&AsmDefinitions::TryAddToBagOfCraftingPickupEspOffset) + 0x2);  // mov esi, dword ptr [ebp-0x48]
	const int8_t belialEbpOffset = *(int8_t*)((char*)sASMDefinitionHolder->GetDefinition(&AsmDefinitions::TryAddToBagOfCraftingBelialEffectEspOffset) + 0x2);  // mov byte ptr [ebp-0x51], 0

	void* mainPatchAddr = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::TryAddToBagOfCraftingPostPickType);  // xor ebx,ebx; xor eax,eax; <count loop>
	void* invalidPickupAddr = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::TryAddToBagOfCraftingInvalidType);  // xor al,al; pop edi; pop esi; pop ebx; ...
	printf("[REPENTOGON] Patching TryAddToBagOfCrafting ingredient decisions at %p and %p\n", mainPatchAddr, invalidPickupAddr);

	constexpr size_t countLoopLength = 0x15;  // the def pattern pins the whole block including its short jump displacements
	constexpr size_t invalidOverwrittenLength = 0x5;  // xor al,al; pop edi; pop esi; pop ebx

	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::Registers::GP_REGISTERS_STACKLESS, true);
	ASMPatch mainPatch;
	mainPatch.AddBytes("\x8D\x45").AddBytes(ByteBuffer().AddAny((char*)(&chosenTypeEbpOffset), 0x1))  // LEA EAX, DWORD PTR [EBP+?]
		.AddBytes("\x8B\x4D").AddBytes(ByteBuffer().AddAny((char*)(&pickupEbpOffset), 0x1))  // MOV ECX, DWORD PTR [EBP+?]
		.PreserveRegisters(savedRegisters)
		.Push(ASMPatch::Registers::EAX)  // eBagOfCraftingPickup* (array of 2)
		.Push(ASMPatch::Registers::ECX)  // Entity_Pickup*
		.Push(ASMPatch::Registers::EDI)  // Entity_Player*
		.AddInternalCall(TryAddToBagOfCraftingTrampoline)
		.AddBytes("\x84\xC0")  // TEST AL, AL
		.RestoreRegisters(savedRegisters)
		.AddBytes("\x75\x0A")  // JNZ +0xA (skip the 5 re-emitted bytes + the 5-byte JMP below)
		.AddBytes(ByteBuffer().AddAny((char*)invalidPickupAddr, invalidOverwrittenLength))  // return false: XOR AL,AL; POP EDI; POP ESI; POP EBX
		.AddRelativeJump((char*)invalidPickupAddr + invalidOverwrittenLength)
		.AddBytes(ByteBuffer().AddAny((char*)mainPatchAddr, countLoopLength))  // XOR EBX,EBX; XOR EAX,EAX; count filled bag slots
		.AddRelativeJump((char*)mainPatchAddr + countLoopLength);
	sASMPatcher.PatchAt(mainPatchAddr, &mainPatch);

	ASMPatch invalidPatch;
	invalidPatch.AddBytes("\xC7\x45").AddBytes(ByteBuffer().AddAny((char*)(&chosenTypeEbpOffset), 0x1)).AddZeroes(4)  // MOV DWORD PTR [EBP+?], 0x0
		.AddBytes("\xC7\x45").AddBytes(ByteBuffer().AddAny((char*)(&secondChosenTypeEbpOffset), 0x1)).AddZeroes(4)  // MOV DWORD PTR [EBP+?], 0x0
		.AddBytes("\x8B\x75").AddBytes(ByteBuffer().AddAny((char*)(&pickupEbpOffset), 0x1))  // MOV ESI, DWORD PTR [EBP+?] (pickup, as at the merge point)
		.AddBytes("\xC6\x45").AddBytes(ByteBuffer().AddAny((char*)(&belialEbpOffset), 0x1)).AddZeroes(1)  // MOV BYTE PTR [EBP+?], 0x0
		.AddRelativeJump(mainPatchAddr);
	sASMPatcher.PatchAt(invalidPickupAddr, &invalidPatch);

	void* arrayAccessPatchAddr = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::TryAddToBagOfCraftingAccessArray);
	void* arrayLengthAddr = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::TryAddToBagOfCraftingArrayLength);
	printf("[REPENTOGON] Patching TryAddToBagOfCrafting array handling at %p and %p\n", arrayAccessPatchAddr, arrayLengthAddr);

	ASMPatch arrayAccessPatch;
	arrayAccessPatch.AddBytes("\x0F\xB6\x54\x0D").AddBytes(ByteBuffer().AddAny((char*)(&chosenTypeEbpOffset), 0x1))  // MOVZX EDX, BYTE PTR [EBP+ECX+?] (was [ESP+ECX+0x10])
		.AddBytes("\x85\xD2")  // TEST EDX, EDX
		.AddRelativeJump((char*)arrayAccessPatchAddr + 0x6);  // mov edx,[ebp+ecx*4-0x50] (4) + test edx,edx (2)
	sASMPatcher.PatchAt(arrayAccessPatchAddr, &arrayAccessPatch);

	sASMPatcher.FlatPatch((char*)arrayLengthAddr + 0x2, "\x08", 1);  // cmp ecx, 2 -> cmp ecx, 8
}

// MC_POST_ADD_TO_BAG_OF_CRAFTING
HOOK_METHOD(Entity_Player, TryAddToBagOfCrafting, (Entity_Pickup* pickup) -> bool) {
	if (!pickup) {
		return false;
	}
	const bool added = super(pickup);
	if (added) {
		const int callbackid = 1016;
		if (CallbackState.test(callbackid - 1000)) {
			lua_State* L = g_LuaEngine->_state;
			lua::LuaStackProtector protector(L);
			lua_rawgeti(L, LUA_REGISTRYINDEX, g_LuaEngine->runCallbackRegistry->key);

			lua::LuaCaller(L).push(callbackid)
				.push(pickup->_variant)
				.pushClassPtr<LuaEntityPlayer>(this)
				.pushClassPtr<LuaEntityPickup>(pickup)
				.call(1);
		}
	}
	return added;
}

void ASMPatchesForBagOfCrafting() {
	TryAddToBagOfCraftingPatches();
	PatchCanPickupBePickedUp(true);
	PatchCanPickupBePickedUp(false);
	PatchCanPickupBePickedUpJawBone();
}
