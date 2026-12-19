#include "IsaacRepentance.h"
#include "PortCompat.h"

extern float WINMouseWheelMove_Vert;
extern float WINMouseWheelMove_Hori;

// 1.9.7.20: input device ids changed. The keyboard is now device -2 (InputManager setup at 0xa39950)
// and gamepads count from 0. The vanilla Input.* Lua bindings (0x879780..0x879910) keep the old Lua
// numbering by remapping the index: 0 -> -2 (keyboard), -1 (any) and -2 stay as they are, n -> n - 1.
// Do the same here so that mods passing 0 for the keyboard keep working.
static int LuaControllerToDeviceId(int controllerId) {
	if (controllerId == 0)
		return -2;
	if (controllerId == -1 || controllerId == -2)
		return controllerId;
	return controllerId - 1;
}

MOD_EXPORT void L_Input_GetActionButtons(int action, int controlleridx, int* out, int* out2) {
	int buttons[2]{ -1, -1 };
	g_InputManagerBase.GetActionButtons(action, LuaControllerToDeviceId(controlleridx), buttons);
	*out = buttons[0];
	*out2 = buttons[1];
}

MOD_EXPORT float L_Input_GetActionValue(int action, int controllerId) {
	return g_InputManagerBase.GetActionValue(action, LuaControllerToDeviceId(controllerId), 0);
}

MOD_EXPORT float L_Input_GetButtonValue(int button, int controllerId) {
	return LuaEngine::GetButtonValue(button, controllerId); // the vanilla binding; it remaps the index itself
}

MOD_EXPORT int L_Input_GetButtonFrame(int button, int controllerId) {
	if (controllerId == 0 || controllerId == -2) { // keyboard, in both numberings
		return button;
	} else {
		return InputManager::GetControllerButtonFrame(button);
	}
}

MOD_EXPORT char* L_Input_GetDeviceNameByIdx(int controllerId) {
	return g_InputManagerBase.GetDeviceNameByIdx(LuaControllerToDeviceId(controllerId));
}

MOD_EXPORT void L_Input_GetMousePosition(bool gameCoords, Vector* out) {
	g_LuaEngine->GetMousePosition(out, gameCoords);
}

MOD_EXPORT void L_Input_GetMouseWheel(Vector* out) {
	*out = Vector(WINMouseWheelMove_Hori, WINMouseWheelMove_Vert);
}

MOD_EXPORT bool L_Input_IsActionPressed(int action, int controllerId) {
	return g_InputManagerBase.IsActionPressed(action, LuaControllerToDeviceId(controllerId), 0);
}

MOD_EXPORT bool L_Input_IsActionTriggered(int action, int controllerId) {
	return g_InputManagerBase.IsActionTriggered(action, LuaControllerToDeviceId(controllerId), 0);
}

MOD_EXPORT bool L_Input_IsButtonPressed(int button, int controllerId) {
	return g_InputManagerBase.IsButtonPressed(button, LuaControllerToDeviceId(controllerId), 0);
}

MOD_EXPORT bool L_Input_IsButtonTriggered(int button, int controllerId) {
	return g_InputManagerBase.IsButtonTriggered(button, LuaControllerToDeviceId(controllerId), 0);
}

MOD_EXPORT bool L_Input_IsMouseBtnPressed(uint32_t button) {
	return LuaEngine::IsMouseButtonPressed(button);
}