#include "ASMPatcher.hpp"
#include "../ASMPatches.h"
#include "HookSystem.h"
#include "../../LuaClasses.h"
#include "../../Utils/GridEntity/GridEntityUtils.h"

/* /////////////////////
// Grid Collision Callbacks
*/ /////////////////////

struct GridCollisionCallbackInfo {
	int precallbackid;
	int postcallbackid;
	const lua::LuaClassInterface& classInterface;
};

const std::unordered_map<int, const GridCollisionCallbackInfo> gridCollisionCallbacks = {
	{1, { 1171, 1172, LuaEntityPlayer::Interface }},
	{2, { 1173, 1174, LuaEntityTear::Interface }},
	{3, { 1175, 1176, LuaEntityFamiliar::Interface }},
	{4, { 1177, 1178, LuaEntityBomb::Interface }},
	{5, { 1179, 1180, LuaEntityPickup::Interface }},
	{9, { 1181, 1182, LuaEntityProjectile::Interface }},
};

// An entity may check the same grid index for collision multiple times per frame.
// Let's not fire the callbacks each time.
std::unordered_map<Entity*, std::unordered_map<int, bool>> cachedGridCollisionResult;

HOOK_METHOD(Game, Update, () -> void) {
	super();
	cachedGridCollisionResult.clear();
}

bool RunGridCollisionCallbacks(Entity* entity, const int gridIndex, const lua::LuaClassInterface& classInterface, const int param, const int precallbackid, const int postcallbackid) {
	GridEntity* gridEntity = g_Game->GetCurrentRoom()->GetGridEntity(gridIndex);
	const lua::LuaClassInterface& gridInterface = gridEntity ? GridEntityUtils::GetLuaClassInterface(*gridEntity) : LuaGridEntity::Interface;

	// MC_PRE_X_GRID_COLLISION
	if (CallbackState.test(precallbackid - 1000)) {
		lua_State* L = g_LuaEngine->_state;
		lua::LuaStackProtector protector(L);
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_LuaEngine->runCallbackRegistry->key);

		lua::LuaResults result = lua::LuaCaller(L).push(precallbackid)
			.push(param)
			.pushClassPtr(classInterface, entity)
			.push(gridIndex)
			.pushClassPtr(gridInterface, gridEntity)
			.call(1);

		// why does lua_toboolean return an int wtf
		if (!result && lua_isboolean(L, -1) && (bool)lua_toboolean(L, -1) == true) {
			return true;
		}
	}

	// MC_X_GRID_COLLISION
	if (CallbackState.test(postcallbackid - 1000)) {
		lua_State* L = g_LuaEngine->_state;
		lua::LuaStackProtector protector(L);
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_LuaEngine->runCallbackRegistry->key);

		lua::LuaCaller(L).push(postcallbackid)
			.push(param)
			.pushClassPtr(classInterface, entity)
			.push(gridIndex)
			.pushClassPtr(gridInterface, gridEntity)
			.call(0);
	}

	return false;
}

bool __stdcall TriggerGridCollisionCallbacks(Entity* entity, const int gridIndex) {
	if (cachedGridCollisionResult.count(entity) != 0 && cachedGridCollisionResult[entity].count(gridIndex) != 0) {
		return cachedGridCollisionResult[entity][gridIndex];
	}

	bool result = false;

	const int type = *entity->GetType();

	if (gridCollisionCallbacks.count(type) != 0) {
		const GridCollisionCallbackInfo info = gridCollisionCallbacks.at(type);
		result = RunGridCollisionCallbacks(entity, gridIndex, info.classInterface, *entity->GetVariant(), info.precallbackid, info.postcallbackid);
	}
	else if (entity->ToNPC()) {
		result = RunGridCollisionCallbacks(entity, gridIndex, LuaEntityNPC::Interface, type, 1183, 1184);
	}

	cachedGridCollisionResult[entity][gridIndex] = result;
	return result;
}

// EntityGridCollisionClass.GRIDCOLL_BULLET (4)
bool __stdcall BulletGridCollisionCallbackHook(Entity* entity, GridEntity* gridEntity) {
	if (TriggerGridCollisionCallbacks(entity, gridEntity->_gridIndex)) {
		return true;
	}
	entity->_collidesWithGrid = true;
	return false;
}
// 1.9.7.20 notes for the Entity grid collision function (0x6b0af0 in 1.9.7.20, 0x6a5310 in 1.9.7.12):
// the Entity is now in ESI and the Room in EDI (swapped). The stack frame is unchanged
// (push ebp; mov ebp, esp; and esp, -8; sub esp, 0x68; push esi; push edi) and the Entity is still saved at
// [esp + 0x1c] (frame base). The old `push [ebp - 0x58]` only equals [esp + 0x1c] when ebp % 8 == 4, so the
// patches below read the Entity relative to esp instead.
void ASMPatchBulletGridCollisionCallback() {
	// 1.9.7.20: pattern now starts at the preceding `je <epilogue>` so the skip target can be read from it.
	SigScan scanner("0f84????????c686????????018b86????????8986????????8b86????????8986????????5f"); // 1.9.7.12: c687????????018b87????????8987????????8b87????????8987????????5f
	scanner.Scan();
	char* jeAddr = (char*)scanner.GetAddress();
	char* addr = jeAddr + 0x6;
	char* skipAddr = addr + *(int32_t*)(jeAddr + 0x2);  // pop edi; pop esi; ...; ret 4 (1.9.7.12: addr + 0x10DB)

	printf("[REPENTOGON] Patching 'GRIDCOLL_BULLET' grid collision callback at % p\n", addr);

	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::GP_REGISTERS_STACKLESS, true);
	ASMPatch patch;

	patch.PreserveRegisters(savedRegisters)
		.Push(ASMPatch::Registers::EAX)  // Push the GridEntity
		.Push(ASMPatch::Registers::ESI)  // Push the Entity (1.9.7.20: ESI, was EDI)
		.AddInternalCall(BulletGridCollisionCallbackHook)
		.AddBytes("\x84\xC0") // test al, al
		.RestoreRegisters(savedRegisters)
		.AddConditionalRelativeJump(ASMPatcher::CondJumps::JNZ, skipAddr)  // If call returned true, ignore collision
		.AddRelativeJump(addr + 0x7);

	sASMPatcher.PatchAt(addr, &patch);
}

// EntityGridCollisionClass.GRIDCOLL_GROUND (5)
int __stdcall GroundGridCollisionCallbackHook(Entity* entity, const int gridIndex) {
	Room* room = g_Game->GetCurrentRoom();
	const int gridCol = room->GetGridCollision(gridIndex);
	if (gridCol != 0 && TriggerGridCollisionCallbacks(entity, gridIndex)) {
		// Ignore collision
		return 0;
	}
	return gridCol;
}
void ASMPatchGroundGridCollisionCallback() {
	SigScan scanner("508bcfe8????????85c074??807c24??0074??83f805"); // 1.9.7.12: 508bcee8????????f30f104424??85c0
	scanner.Scan();
	void* addr = scanner.GetAddress();

	printf("[REPENTOGON] Patching 'GRIDCOLL_GROUND' grid collision callback at % p\n", addr);

	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::GP_REGISTERS_STACKLESS - ASMPatch::SavedRegisters::EAX, true);
	ASMPatch patch;

	patch.PreserveRegisters(savedRegisters)  // 5 registers = 0x14 bytes
		.Push(ASMPatch::Registers::EAX)  // Push the grid index
		.AddBytes("\xFF\x74\x24\x34")  // push DWORD PTR [esp+0x34] = frame [esp+0x1c] (Entity*) (1.9.7.12: push [ebp-0x58])
		.AddInternalCall(GroundGridCollisionCallbackHook)  // Ignore collision if result is 0
		.RestoreRegisters(savedRegisters)
		.AddRelativeJump((char*)addr + 0x8);

	sASMPatcher.PatchAt(addr, &patch);
}

// EntityGridCollisionClass.GRIDCOLL_NOPITS (6)
bool __stdcall NoPitsGridCollisionCallbackHook(Entity* entity, const int gridRow, const int gridCol) {
	const int gridIndex = gridRow * g_Game->GetCurrentRoom()->_gridWidth + gridCol;
	return TriggerGridCollisionCallbacks(entity, gridIndex);
}
void ASMPatchNoPitsGridCollisionCallback() {
	// 1.9.7.20: pattern now starts at the preceding `je <skip>` (the "no collision" target shared by the checks above).
	SigScan scanner("74??8b4c24??8b86????????f30f104424??f30f104c24"); // 1.9.7.12: 8b7424??8b87????????f30f104c24
	scanner.Scan();
	char* jeAddr = (char*)scanner.GetAddress();
	char* addr = jeAddr + 0x2;
	// 1.9.7.20: 1.9.7.12 used addr + 0x35, which was not an instruction boundary (2 bytes short of the
	// `cmp byte ptr [ebp+8], 0` that the vanilla "no collision" branches jump to). Use the vanilla target.
	char* skipAddr = addr + *(int8_t*)(jeAddr + 0x1);

	printf("[REPENTOGON] Patching 'GRIDCOLL_NOPITS' grid collision callback at % p\n", addr);

	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::GP_REGISTERS_STACKLESS, true);
	ASMPatch patch;

	// 1.9.7.20: row is at frame [esp+0x28], column at frame [esp+0x2c] (1.9.7.12: [esp+0x20] / [esp+0x28]).
	patch.PreserveRegisters(savedRegisters)  // 6 registers = 0x18 bytes
		.AddBytes("\xFF\x74\x24\x44")  // push DWORD PTR [esp+0x44] = frame [esp+0x2c] (column) (1.9.7.12: push [ebp-0x4c])
		.AddBytes("\xFF\x74\x24\x44")  // push DWORD PTR [esp+0x44] = frame [esp+0x28] (row) (1.9.7.12: push [ebp-0x54])
		.Push(ASMPatch::Registers::ESI)  // Push the Entity* (1.9.7.20: ESI, was EDI)
		.AddInternalCall(NoPitsGridCollisionCallbackHook)
		.AddBytes("\x84\xC0") // test al, al
		.RestoreRegisters(savedRegisters)
		.AddConditionalRelativeJump(ASMPatcher::CondJumps::JNZ, skipAddr)  // If call returned true, ignore collision
		.AddBytes(ByteBuffer().AddAny(addr, 0xA))  // Restore the commands we overwrote (mov ecx, [esp+0x30]; mov eax, [esi+0x178])
		.AddRelativeJump(addr + 0xA);

	sASMPatcher.PatchAt(addr, &patch);
}

// EntityGridCollisionClass.GRIDCOLL_PITSONLY (7)
int __stdcall PitsOnlyCollisionCallbackHook(Entity* entity, const int gridIndex) {
	Room* room = g_Game->GetCurrentRoom();
	const int gridCol = room->GetGridCollision(gridIndex);
	if (gridCol != 1 && TriggerGridCollisionCallbacks(entity, gridIndex)) {
		// Ignore collision
		return 1;
	}
	return gridCol;
}
void ASMPatchPitsOnlyGridCollisionCallback() {
	SigScan scanner("508bcfe8????????83f80174??807c24??0074??83f805"); // 1.9.7.12: 508bcee8????????f30f104424??83f801
	scanner.Scan();
	void* addr = scanner.GetAddress();

	printf("[REPENTOGON] Patching 'GRIDCOLL_PITSONLY' grid collision callback at % p\n", addr);

	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::GP_REGISTERS_STACKLESS - ASMPatch::SavedRegisters::EAX, true);
	ASMPatch patch;

	patch.PreserveRegisters(savedRegisters)  // 5 registers = 0x14 bytes
		.Push(ASMPatch::Registers::EAX)  // Push the grid index
		.AddBytes("\xFF\x74\x24\x34")  // push DWORD PTR [esp+0x34] = frame [esp+0x1c] (Entity*) (1.9.7.12: push [ebp-0x58])
		.AddInternalCall(PitsOnlyCollisionCallbackHook)  // Entity collides if this returns anything other than 1
		.RestoreRegisters(savedRegisters)
		.AddRelativeJump((char*)addr + 0x8);

	sASMPatcher.PatchAt(addr, &patch);
}

// EntityGridCollisionClass.GRIDCOLL_WALLS (3)
// Important for flying enemies colliding with pillars.
int __stdcall WallCollisionCallbackHook(Entity* entity, const int gridIndex) {
	Room* room = g_Game->GetCurrentRoom();
	const int gridCol = room->GetGridCollision(gridIndex);
	if ((gridCol == 4 || gridCol == 5) && room->_roomType != 16 && TriggerGridCollisionCallbacks(entity, gridIndex)) {
		// Ignore collision
		return 0;
	}
	return gridCol;
}
void ASMPatchWallCollisionCallback() {
	// 1.9.7.20: vanilla now only treats gridcoll 5 as a wall when a new flag ([esp+0xe]) is clear; returning 0 still ignores the collision.
	SigScan scanner("508bcfe8????????83f804740c807c24??0075??83f805"); // 1.9.7.12: 508bcee8????????83f80474??83f80575
	scanner.Scan();
	void* addr = scanner.GetAddress();

	printf("[REPENTOGON] Patching 'GRIDCOLL_WALLS' grid collision callback at % p\n", addr);

	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::GP_REGISTERS_STACKLESS - ASMPatch::SavedRegisters::EAX, true);
	ASMPatch patch;

	patch.PreserveRegisters(savedRegisters)  // 5 registers = 0x14 bytes
		.Push(ASMPatch::Registers::EAX)  // Push the grid index
		.AddBytes("\xFF\x74\x24\x34")  // push DWORD PTR [esp+0x34] = frame [esp+0x1c] (Entity*) (1.9.7.12: push [ebp-0x58])
		.AddInternalCall(WallCollisionCallbackHook)  // Entity collides if this returns 4 or 5, and roomtype != 0x10 (16, crawlspace)
		.RestoreRegisters(savedRegisters)
		.AddRelativeJump((char*)addr + 0x8);

	sASMPatcher.PatchAt(addr, &patch);
}

// I wasn't able to find a safe place to obtain the player's collided grid index at the time of collision.
// (I found the index a couple of times as offsets from EBP, but hard to guaruntee that those are safe to use.)
// So instead, I have two patches, one that stores the grid index here, and one that actually runs the callbacks.
// The patch that triggers the callback CANNOT be reached without triggering the first patch.
int playerGridCollisionCurrentGridIndex = 0;

void __stdcall PlayerGridCollisionTrackGridIndex(const int gridIndex) {
	playerGridCollisionCurrentGridIndex = gridIndex;
}
void ASMPatchPlayerGridCollisionTrackGridIndex() {
	SigScan scanner("3dc00100007d??8b4d??8b7481"); // 1.9.7.12: 3dc00100007d??8b4c24??8b74
	scanner.Scan();
	void* addr = scanner.GetAddress();

	printf("[REPENTOGON] Patching player grid collision index catcher at % p\n", addr);

	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::GP_REGISTERS_STACKLESS, true);
	ASMPatch patch;

	patch.PreserveRegisters(savedRegisters)
		.Push(ASMPatch::Registers::EAX)  // Push the grid index
		.AddInternalCall(PlayerGridCollisionTrackGridIndex)
		.RestoreRegisters(savedRegisters)
		.AddBytes(ByteBuffer().AddAny((char*)addr, 0x5))  // Restore the commands we overwrote
		.AddRelativeJump((char*)addr + 0x5);

	sASMPatcher.PatchAt(addr, &patch);
}

int __stdcall PlayerGridCollisionCallbackHook(Entity_Player* player) {
	return TriggerGridCollisionCallbacks(player, playerGridCollisionCurrentGridIndex);
}
void ASMPatchPlayerGridCollisionCallback() {
	// 1.9.7.20: the function now uses an ebp frame; `mov edx, [ebp-0x30]` is 3 bytes (was `mov edx, [esp+0x30]`, 4 bytes).
	// Pattern starts at the preceding `je <no collision>` so the skip target can be read from it.
	SigScan scanner("0f84????????8b55??8b87????????8d0cd5"); // 1.9.7.12: 8b5424??8b87????????8d0cd5
	scanner.Scan();
	char* jeAddr = (char*)scanner.GetAddress();
	char* addr = jeAddr + 0x6;
	char* skipAddr = addr + *(int32_t*)(jeAddr + 0x2);  // 1.9.7.12: addr - 0x5DD

	printf("[REPENTOGON] Patching player grid collision callback at % p\n", addr);

	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::GP_REGISTERS_STACKLESS, true);
	ASMPatch patch;

	patch.PreserveRegisters(savedRegisters)
		.Push(ASMPatch::Registers::EDI)  // Push the Entity_Player
		.AddInternalCall(PlayerGridCollisionCallbackHook)
		.AddBytes("\x84\xC0") // test al, al
		.RestoreRegisters(savedRegisters)
		.AddConditionalRelativeJump(ASMPatcher::CondJumps::JNZ, skipAddr)  // If call returned true, ignore collision
		.AddBytes(ByteBuffer().AddAny(addr, 0x9))  // Restore the commands we overwrote (1.9.7.20: 9 bytes, was 0xA)
		.AddRelativeJump(addr + 0x9);

	sASMPatcher.PatchAt(addr, &patch);
}

/* /////////////////////
// Exposed function to apply the patches
*/ /////////////////////

void PatchGridCollisionCallback()
{
	ASMPatchBulletGridCollisionCallback();
	ASMPatchGroundGridCollisionCallback();
	ASMPatchNoPitsGridCollisionCallback();
	ASMPatchPitsOnlyGridCollisionCallback();
	ASMPatchWallCollisionCallback();
	
	ASMPatchPlayerGridCollisionTrackGridIndex();
	ASMPatchPlayerGridCollisionCallback();
}