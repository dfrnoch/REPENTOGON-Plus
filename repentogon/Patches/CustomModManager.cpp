#include "IsaacRepentance.h"
#include "ASMDefinition.h"
#include "HookSystem.h"
#include "ASMPatcher.hpp"

#include "CustomModManager.h"

struct CurseSpriteData {
	ModEntryEx* modEx;
	ANM2* customANM2;
	uint32_t frameNum;
};

static std::map<uint32_t, CurseSpriteData> curseSpriteMap;
static ModEntry* lastModEntry = nullptr;
static uint32_t currentFrameNum = 0;

HOOK_METHOD(ModEntry, constructor, () -> void) {
	super();

	CustomModManager::GetInstance().AddEx(this);
}

void __stdcall LoadCustomMinimapANM2(ModEntry* mod) {
    if (mod == nullptr || !mod->_loaded) return;

    std::string filename = "gfx/mapitemicons.anm2";
    std::string path;
    mod->GetContentPath(&path, &filename);

    if (g_ContentManager.MountedFileExists(path)) {
        ModEntryEx* ex = CustomModManager::GetInstance().GetEx(mod);
        if (ex != nullptr) {
			ex->_customMinimapANM2.Load(path, true);
        }
    }
}

ModEntry* capturedModEntry = nullptr;

void __stdcall CaptureModEntry(ModEntry* mod) {
	capturedModEntry = mod;
}

void ASMPatchCaptureModEntryForCurse() {
	void* addr = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::CustomModManager_CurseCaptureModEntry);

	printf("[REPENTOGON] Patching ModManager::UpdateCurses for capturing modEntry at %p\n", addr);

	// 1.9.7.20: addr is now `lea ecx, [ecx+0x18910]` (6 bytes, after `push 1; cmovae eax, [ebp-0x28]`) right before
	// `push eax; call RoomConfig::LoadCurses`. (In 1.9.7.12 it was `cmovae; push 1`, whose re-emitted cmovae depended on
	// flags surviving our call.) ESI still iterates the ModEntry* vector.
	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::Registers::GP_REGISTERS_STACKLESS, true);
	ASMPatch patch;
	patch.PreserveRegisters(savedRegisters)
		.AddBytes("\xff\x36")  // push dword ptr [esi]
		.AddInternalCall(CaptureModEntry)
		.RestoreRegisters(savedRegisters)
		.AddBytes(ByteBuffer().AddAny((char*)addr, 0x6))  // Restore the bytes we overwrote
		.AddRelativeJump((char*)addr + 0x6);
	sASMPatcher.PatchAt(addr, &patch);
}

HOOK_METHOD(RoomConfig, LoadCurses, (char* xmlPath, bool isMod) -> void) {
	if (isMod) {
		LoadCustomMinimapANM2(capturedModEntry);
	}
	super(xmlPath, isMod);
}

void __stdcall RegisterCurseSprite(uint32_t curseId, bool isMod) {
	if (!isMod || !capturedModEntry) return;  // No mod captured

	if (capturedModEntry != lastModEntry) {
		currentFrameNum = 0;
		lastModEntry = capturedModEntry;
	}

	ModEntryEx* ex = CustomModManager::GetInstance().GetEx(capturedModEntry);
	if (ex && ex->_customMinimapANM2._loaded) {
		curseSpriteMap[curseId] = { ex, &ex->_customMinimapANM2, currentFrameNum };
		currentFrameNum++;
	}

}

void ASMPatchRegisterCurseSprite() {
	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::Registers::GP_REGISTERS_STACKLESS, true);
	ASMPatch patch;

	const uint32_t curseIdOffset = *(uint32_t*)((char*)sASMDefinitionHolder->GetDefinition(&AsmDefinitions::CustomModManager_CurseGuessIdOffset) + 0x2);
	void* addr = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::CustomModManager_CurseRegisterSprite);

	printf("[REPENTOGON] Patching RoomConfig::LoadCurses for registering custom sprite at %p\n", addr);
	
	patch.PreserveRegisters(savedRegisters)
		.Push(ASMPatch::Registers::EBP, 0xC) //isMod
		.Push(ASMPatch::Registers::EBP, curseIdOffset)
		.AddInternalCall(RegisterCurseSprite)
		.RestoreRegisters(savedRegisters)
		.AddBytes(ByteBuffer().AddAny((char*)addr, 0xA))  // Restore the bytes we overwrote
		.AddRelativeJump((char*)addr + 0xA);
	sASMPatcher.PatchAt(addr, &patch);
}

int __stdcall AddModdedCurseIcons(uint32_t curseBitmask, int* mapIcons, int iconCount) {
	if (curseSpriteMap.empty() || iconCount >= 7) return iconCount;

	for (const auto& entry : curseSpriteMap) {
		int adjustedCurseId = (int)entry.first;
		ANM2* curseSprite = entry.second.customANM2;

		if (adjustedCurseId >= 9 && curseSprite->_loaded && (curseBitmask & (1U << (adjustedCurseId - 1)))) {
			mapIcons[iconCount] = -(adjustedCurseId);
			iconCount++;
			if (iconCount >= 7) break;
		}
	}

	return iconCount;
}

void ASMPatchAssignCustomFrame() {
	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::Registers::GP_REGISTERS_STACKLESS & ~ASMPatch::SavedRegisters::Registers::EAX, true);
	ASMPatch patch;

	// 1.9.7.20: Minimap::RenderIcons now uses an EBP frame; mapIcons is int[7] @ [ebp-0x28].
	// The def points at `push 0x15; call; test eax,eax; je; mov [ebp+disp8], ebx` (disp8 at +0xD).
	const int8_t mapIconsOffset = *(int8_t*)((char*)sASMDefinitionHolder->GetDefinition(&AsmDefinitions::CustomModManager_CurseMapIconsArrayOffset) + 0xD);
	void* addr = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::CustomModManager_CurseRegisterFrameOffset);
	const int jumpOffset = 0x7 + *(int8_t*)((char*)addr + 0x6);

	printf("[REPENTOGON] Patching Minimap::render_icons for accessing mapIcons array at %p\n", addr);

	patch.PreserveRegisters(savedRegisters)
		.LoadEffectiveAddress(ASMPatch::Registers::EBP, mapIconsOffset, ASMPatch::Registers::EDI) //load mapIcons array ptr to EDI
		.Push(ASMPatch::Registers::EBX) // push iconCount
		.Push(ASMPatch::Registers::EDI) //push mapIcons array
		.Push(ASMPatch::Registers::EAX) //push curseBitmask
		.AddInternalCall(AddModdedCurseIcons)
		.RestoreRegisters(savedRegisters)
		.CopyRegister(ASMPatch::Registers::EBX, ASMPatch::Registers::EAX) //overwriting iconCount
		.AddRelativeJump((char*)addr + jumpOffset);
	sASMPatcher.PatchAt(addr, &patch);
}

bool __stdcall RenderCustomCurses(int curseId, Vector* position, float* alpha) {
	if (curseId >= 8) {

		std::string curseName = "curses";
		auto& curseEntry = curseSpriteMap[curseId + 1];
		ANM2* curseSprite = curseEntry.customANM2;
		if (curseSprite->_loaded) {
			curseSprite->Play("curses", false);
			curseSprite->SetFrame(&curseName, curseEntry.frameNum);
			Vector zero { 0,0 };

			const float epsilon = 1e-6f;

			if (fabs(curseSprite->_color._tint[3] - *alpha) > epsilon) {
				curseSprite->_color._tint[3] = *alpha;
			}

			curseSprite->Render(position, &zero, &zero);
			return true;
		}
		
	}
	return false;
}

void ASMPatchRenderCustomCurses() {
	ASMPatch::SavedRegisters savedRegisters(ASMPatch::SavedRegisters::Registers::GP_REGISTERS_STACKLESS, true);
	ASMPatch patch;
	
	// 1.9.7.20: Minimap::RenderIcons now uses an EBP frame, and the curse (negative id) branch has its own SetFrame call:
	//   not edi; [addr] lea ecx,[esi+0x30]; movd xmm1,edi; (7 bytes) cvtdq2ps; call ANM2::SetFrame ...
	// position (Vector) is @ [ebp-0x30] (def: `lea eax,[ebp+disp8]; push eax; call; movss xmm0,[ebp-0x38]...`, disp8 at +2)
	// the ColorMod alpha (tint[3]) is @ [ebp-0x60] (def: `movss [ebp+disp8], xmm2; push edi; cmp ecx,eax`, disp8 at +4)
	void* addr = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::CustomModManager_CurseMapIconsCustomRender);
	const int8_t positionOffset = *(int8_t*)((char*)sASMDefinitionHolder->GetDefinition(&AsmDefinitions::CustomModManager_CurseMapIconsPositionOffset) + 0x2);
	const int8_t colorModAlphaOffset = *(int8_t*)((char*)sASMDefinitionHolder->GetDefinition(&AsmDefinitions::CustomModManager_CurseMapIconsColorModAlphaOffset) + 0x4);

	printf("[REPENTOGON] Patching Minimap::render_icons for rendering custom curses at %p\n", addr);

	patch.PreserveRegisters(savedRegisters)
		.LoadEffectiveAddress(ASMPatch::Registers::EBP, colorModAlphaOffset, ASMPatch::Registers::EBX) // load color alpha ptr to EBX
		.Push(ASMPatch::Registers::EBX)
		.LoadEffectiveAddress(ASMPatch::Registers::EBP, positionOffset, ASMPatch::Registers::EAX) // load position ptr to EAX
		.Push(ASMPatch::Registers::EAX) //push position
		.Push(ASMPatch::Registers::EDI) // push curseId
		.AddInternalCall(RenderCustomCurses)
		.AddBytes("\x84\xC0") // test al, al
		.RestoreRegisters(savedRegisters)
		// 1.9.7.20: +0x9B = the loop increment (`movss xmm0, [ebp-0x38]`), skipping SetFrame + the vanilla render (was +0x80)
		.AddConditionalRelativeJump(ASMPatcher::CondJumps::JNE, (char*)addr + 0x9B) //skipping vanilla curse icons rendering
		.AddBytes(ByteBuffer().AddAny((char*)addr, 0x7))  // Restore the bytes we overwrote
		.AddRelativeJump((char*)addr + 0x7); 
	sASMPatcher.PatchAt(addr, &patch);
}

void ASMPatchesForCustomModManager() {
	ASMPatchCaptureModEntryForCurse();
	ASMPatchRegisterCurseSprite();
	ASMPatchAssignCustomFrame();
	ASMPatchRenderCustomCurses();
}