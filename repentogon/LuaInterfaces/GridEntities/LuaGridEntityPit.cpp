#include "IsaacRepentance.h"

extern "C" {
	__declspec(dllexport) void L_GridEntityPit_MakeBridge(GridEntity_Pit* pit, GridEntity* parent, int delay) {
		// 1.9.7.20: a non-zero delay puts the pit in state 1 with VarData = delay + 10 instead of bridging at once.
		pit->MakeBridge(parent, delay);
	}

	__declspec(dllexport) void L_GridEntityPit_PostInit(GridEntity_Pit* pit) {
		pit->PostInit();
	}

	__declspec(dllexport) void L_GridEntityPit_Render(GridEntity_Pit* pit, Vector offset) {
		pit->Render(offset);
	}

	__declspec(dllexport) void L_GridEntityPit_Update(GridEntity_Pit* pit) {
		pit->Update();
	}

	__declspec(dllexport) void L_GridEntityPit_UpdateCollision(GridEntity_Pit* pit) {
		pit->UpdateCollision();
	}
}