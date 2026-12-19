#include <limits.h>
#include <iostream>
#include <string>

#include "Log.h"
#include "../REPENTOGONOptions.h"
#include "../LauncherInterface.h"

// Upstream REPENTOGON exits with LAUNCHER_EXIT_MODS_CHANGED and relies on its launcher to start the game again.
// The drop-in has no launcher, so start a new instance of the game ourselves (same executable, command line and
// working directory; the environment, including the Steam app id, is inherited) before exiting.
inline bool RelaunchGame() {
	wchar_t exePath[MAX_PATH];
	const DWORD len = GetModuleFileNameW(NULL, exePath, MAX_PATH);
	if (len == 0 || len >= MAX_PATH) {
		ZHL::Log("[REPENTOGON] GameRestart: couldn't get the game executable path (error %lu)\n", GetLastError());
		return false;
	}

	std::wstring cmdLine = GetCommandLineW(); // CreateProcessW may modify the buffer, so pass a copy
	STARTUPINFOW si = { sizeof(si) };
	PROCESS_INFORMATION pi = {};
	if (!CreateProcessW(exePath, cmdLine.data(), NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
		ZHL::Log("[REPENTOGON] GameRestart: couldn't start a new game instance (error %lu)\n", GetLastError());
		return false;
	}
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	ZHL::Log("[REPENTOGON] GameRestart: started a new game instance (pid %lu)\n", pi.dwProcessId);
	return true;
}

inline void GameRestart() {
	repentogonOptions.Write("internal", "DidModReset", "1");
	g_Manager->GetOptions()->Save();
	RelaunchGame();
	ExitProcess(LauncherInterface::LAUNCHER_EXIT_MODS_CHANGED);
}
