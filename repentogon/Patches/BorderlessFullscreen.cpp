// 1.9.7.20 port: "Borderless Fullscreen" (Game Options > Visuals), as in upstream REPENTOGON.
//
// Upstream (1.9.7.12) exposes the game's own OptionsConfig flag UseBorderlessFullscreen (0x82, options.ini
// "UseBorderlessFullscreen", default off), which the game's OptionsConfig::SetFullScreen used to pick a
// borderless window (Manager::SetFullscreenRendering) instead of exclusive fullscreen.
//
// Repentance+ 1.9.7.20 (GLFW) replaced it with the inverted flag UseExclusiveFullscreen (0x66, options.ini
// "UseExclusiveFullscreen", default off = borderless). The game's own Lua binding still calls it
// "UseBorderlessFullscreen" and returns !UseExclusiveFullscreen (.20 0x8a0e80 / 0x8a0e90).
// OptionsConfig::SetFullScreen (.20 0x93af10) passes it to the engine's fullscreen switch (.20 0xa331a0):
//   exclusive:     glfwSetWindowMonitor(window, monitor, ...)
//   not exclusive: glfwSetWindowMonitor(window, NULL, <monitor rect>), undecorated + not resizable, then
//                  SetWindowPos(hwnd, HWND_TOPMOST, monitor rect (1 px wider), SWP_NOACTIVATE)
// Manager::SetFullscreenRendering no longer exists; every fullscreen change (options.ini at startup, pause
// menu, the fullscreen key, Lua) goes through OptionsConfig::SetFullScreen.
//
// So the checkbox maps to !_useExclusiveFullscreen and is saved by the game in options.ini (and REPENTOGON's
// vanilla options sync). Two additions over the game's behaviour:
//  - toggling the checkbox while fullscreen re-applies the mode immediately;
//  - the borderless window is made non-topmost, so other windows can come in front after alt-tab.

#include <Windows.h>

#include "IsaacRepentance.h"
#include "HookSystem.h"
#include "Log.h"
#include "BorderlessFullscreen.h"

namespace {
	BOOL CALLBACK FindGameWindow(HWND hwnd, LPARAM param) {
		DWORD pid = 0;
		GetWindowThreadProcessId(hwnd, &pid);
		char cls[64];
		if (pid == GetCurrentProcessId() && GetClassNameA(hwnd, cls, sizeof(cls)) && strncmp(cls, "GLFW", 4) == 0) {
			*reinterpret_cast<HWND*>(param) = hwnd;
			return FALSE;
		}
		return TRUE;
	}

	HWND GameWindow() {
		HWND hwnd = nullptr;
		EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&hwnd));
		return hwnd;
	}

	// The game puts its borderless window in the topmost band; a fullscreen-sized window there stays in front of
	// whatever the user alt-tabs to. Keep it a normal window (the taskbar still hides while it is focused).
	void FixBorderlessZOrder() {
		OptionsConfig* opts = g_Manager ? g_Manager->GetOptions() : nullptr;
		if (!opts || !opts->_isFullscreen || opts->_useExclusiveFullscreen) {
			return;
		}
		HWND hwnd = GameWindow();
		if (hwnd && (GetWindowLongA(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST)) {
			SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
		}
	}
}

namespace BorderlessFullscreen {
	bool IsEnabled() {
		OptionsConfig* opts = g_Manager ? g_Manager->GetOptions() : nullptr;
		return opts && !opts->_useExclusiveFullscreen;
	}

	void SetEnabled(bool enabled) {
		OptionsConfig* opts = g_Manager ? g_Manager->GetOptions() : nullptr;
		if (!opts || IsEnabled() == enabled) {
			return;
		}
		opts->_useExclusiveFullscreen = !enabled;
		ZHL::Log("[REPENTOGON] Borderless fullscreen %s\n", enabled ? "enabled" : "disabled");
		if (opts->_isFullscreen) {
			// The engine ignores a SetFullScreen call that does not change the state; leave and re-enter
			// fullscreen to switch between exclusive and borderless right away.
			opts->SetFullScreen(false);
			opts->SetFullScreen(true);
		}
	}
}

HOOK_METHOD(OptionsConfig, SetFullScreen, (bool value) -> void) {
	super(value);
	FixBorderlessZOrder();
}
