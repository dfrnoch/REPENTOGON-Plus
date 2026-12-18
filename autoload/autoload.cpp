/* REPENTOGON drop-in autoloader.
 *
 * Compiled into REPENTOGON's Lua5.3.3r.dll (the LuaJIT build that replaces the game's Lua DLL).
 * isaac-ng.exe imports Lua5.3.3r.dll statically, so the Windows loader maps this DLL into the stock
 * Steam executable on its own: no launcher, no injector and no extra proxy DLL are needed.
 *
 * DllMain only redirects the executable's import of `_initterm_e` (api-ms-win-crt-runtime). The MSVC
 * CRT startup calls `_initterm_e` exactly once, after the SteamStub wrapper has handed control to
 * the original entry point and before any of the game's C/C++ static initialisers and before main().
 * The hook restores the import, then does what the REPENTOGON launcher does from its remote thread:
 * LoadLibrary("zhlLoader.dll") and Launch(console). This runs outside the loader lock.
 *
 * Skipped when:
 *  - the host process is not isaac-ng.exe;
 *  - LAUNCHED_BY_RGONLAUNCHER is set (the upstream launcher injects zhlLoader itself);
 *  - -repentogonoff / --repentogonoff / -repentogoff / -repentogone is on the command line;
 *  - zhlLoader.dll or libzhl.dll is already loaded.
 *
 * Version gate: the game's own version string ("Binding of Isaac: Repentance+ v...") must equal
 * REPENTOGON_GAME_VERSION. Otherwise the user is asked whether to try anyway (OK) or quit (Cancel).
 * REPENTOGON_IGNORE_VERSION=1 skips the question.
 */
#include <Windows.h>
#include <shellapi.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

#ifndef REPENTOGON_GAME_VERSION
#define REPENTOGON_GAME_VERSION "v1.9.7.20.J514"
#endif

typedef int(__cdecl* _PIFV)(void);
typedef int(__cdecl* InittermE)(_PIFV*, _PIFV*);

static InittermE s_originalInittermE = nullptr;
static void** s_inittermESlot = nullptr;
static HMODULE s_self = nullptr;

static std::wstring ExeDirectory() {
	wchar_t buf[MAX_PATH * 4];
	DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
	if (n == 0 || n >= sizeof(buf) / sizeof(buf[0])) return L"";
	std::wstring p(buf, n);
	size_t slash = p.find_last_of(L"\\/");
	return slash == std::wstring::npos ? L"" : p.substr(0, slash);
}

static void Log(const char* fmt, ...) {
	std::wstring path = ExeDirectory() + L"\\repentogon_autoload.log";
	FILE* f = _wfopen(path.c_str(), L"a");
	if (!f) return;
	char tbuf[64];
	time_t now = time(nullptr);
	strftime(tbuf, sizeof(tbuf), "[%Y-%m-%d %H:%M:%S] ", localtime(&now));
	fputs(tbuf, f);
	va_list va;
	va_start(va, fmt);
	vfprintf(f, fmt, va);
	va_end(va);
	fputc('\n', f);
	fclose(f);
}

static bool HasArgument(const wchar_t* arg) {
	int argc = 0;
	LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (!argv) return false;
	bool found = false;
	for (int i = 1; i < argc && !found; ++i) {
		if (_wcsicmp(argv[i], arg) == 0) found = true;
	}
	LocalFree(argv);
	return found;
}

static bool IsHostIsaac() {
	wchar_t buf[MAX_PATH * 4];
	DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
	if (n == 0) return false;
	const wchar_t* base = wcsrchr(buf, L'\\');
	base = base ? base + 1 : buf;
	return _wcsicmp(base, L"isaac-ng.exe") == 0;
}

static bool EnvSet(const char* name) {
	char buf[16];
	DWORD n = GetEnvironmentVariableA(name, buf, sizeof(buf));
	return n > 0 && n < sizeof(buf) && strcmp(buf, "0") != 0;
}

/* Version string as compiled into the game, e.g. "v1.9.7.20.J514". Empty if not found. */
static std::string GameVersion() {
	HMODULE exe = GetModuleHandleW(nullptr);
	auto dos = (PIMAGE_DOS_HEADER)exe;
	auto nt = (PIMAGE_NT_HEADERS)((char*)exe + dos->e_lfanew);
	const char needle[] = "Binding of Isaac: Repentance+ ";
	const size_t nlen = sizeof(needle) - 1;
	PIMAGE_SECTION_HEADER sec = IMAGE_FIRST_SECTION(nt);
	for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
		if (strncmp((const char*)sec->Name, ".rdata", 6) != 0) continue;
		const char* p = (const char*)exe + sec->VirtualAddress;
		size_t size = sec->Misc.VirtualSize;
		for (size_t k = 0; k + nlen + 2 < size; ++k) {
			if (p[k] == 'B' && memcmp(p + k, needle, nlen) == 0 && p[k + nlen] == 'v') {
				const char* v = p + k + nlen;
				size_t len = 0;
				while (k + nlen + len < size && len < 32 && v[len] && v[len] != ' ' && v[len] != '\r' && v[len] != '\n') ++len;
				return std::string(v, len);
			}
		}
	}
	return "";
}

static bool CheckVersion() {
	std::string version = GameVersion();
	Log("game version: %s (REPENTOGON built for %s)", version.empty() ? "<not found>" : version.c_str(), REPENTOGON_GAME_VERSION);
	if (version == REPENTOGON_GAME_VERSION || EnvSet("REPENTOGON_IGNORE_VERSION")) {
		return true;
	}

	char msg[1024];
	snprintf(msg, sizeof(msg),
		"This REPENTOGON build supports The Binding of Isaac: Repentance+ %s,\n"
		"but the game reports %s.\n\n"
		"Loading it into a different game version will most likely crash or misbehave.\n\n"
		"OK: try to load REPENTOGON anyway.\n"
		"Cancel: quit the game.\n\n"
		"(Launch with -repentogonoff to skip REPENTOGON, or set REPENTOGON_IGNORE_VERSION=1 to skip this question.)",
		REPENTOGON_GAME_VERSION, version.empty() ? "an unknown version" : version.c_str());
	int answer = MessageBoxA(nullptr, msg, "REPENTOGON", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2);
	if (answer != IDOK) {
		Log("version mismatch: user chose to quit");
		ExitProcess(0);
	}
	Log("version mismatch: user chose to continue");
	return true;
}

static void Launch() {
	if (GetModuleHandleA("zhlLoader.dll") || GetModuleHandleA("libzhl.dll")) {
		Log("zhlLoader/libzhl already loaded, nothing to do");
		return;
	}

	CheckVersion();

	std::wstring dir = ExeDirectory();
	/* zhlLoader looks for zhl*.dll in the current directory. Steam starts the game from its folder;
	 * make that true for other launch methods as well. */
	wchar_t cwd[MAX_PATH * 4];
	DWORD n = GetCurrentDirectoryW((DWORD)(sizeof(cwd) / sizeof(cwd[0])), cwd);
	if (n == 0 || _wcsicmp(cwd, dir.c_str()) != 0) {
		Log("current directory differs from the game folder, switching to the game folder");
		SetCurrentDirectoryW(dir.c_str());
	}

	std::wstring loaderPath = dir + L"\\zhlLoader.dll";
	HMODULE loader = LoadLibraryW(loaderPath.c_str());
	if (!loader) {
		DWORD err = GetLastError();
		Log("unable to load zhlLoader.dll (%lu)", err);
		MessageBoxA(nullptr, "REPENTOGON: zhlLoader.dll could not be loaded.\n"
			"Check that all REPENTOGON files are in the game folder, or launch with -repentogonoff.",
			"REPENTOGON", MB_ICONERROR);
		ExitProcess(1);
	}

	auto launch = (int(*)(bool))GetProcAddress(loader, "Launch");
	if (!launch) {
		Log("zhlLoader.dll has no Launch export");
		MessageBoxA(nullptr, "REPENTOGON: zhlLoader.dll is invalid (no Launch export).", "REPENTOGON", MB_ICONERROR);
		ExitProcess(1);
	}

	bool console = HasArgument(L"-console") || HasArgument(L"--console") || EnvSet("REPENTOGON_CONSOLE");
	Log("calling zhlLoader!Launch(console=%d)", (int)console);
	int result = launch(console);
	if (result != 0) {
		Log("Launch failed with %d", result);
		/* Same policy as the launcher: never let the game run half-patched (save safety). */
		MessageBoxA(nullptr, "REPENTOGON failed to initialise (see repentogon.log and zhl.log in the game folder).\n"
			"The game will now close to protect your save files.\n\n"
			"Launch with -repentogonoff to start without REPENTOGON.", "REPENTOGON", MB_ICONERROR);
		ExitProcess(1);
	}
	Log("Launch succeeded");
}

static int __cdecl InittermEHook(_PIFV* first, _PIFV* last) {
	/* Restore the import first so this runs only once. */
	DWORD old;
	if (s_inittermESlot && VirtualProtect(s_inittermESlot, sizeof(void*), PAGE_READWRITE, &old)) {
		*s_inittermESlot = (void*)s_originalInittermE;
		VirtualProtect(s_inittermESlot, sizeof(void*), old, &old);
	}
	Launch();
	return s_originalInittermE(first, last);
}

static bool HookInittermE() {
	HMODULE exe = GetModuleHandleW(nullptr);
	auto dos = (PIMAGE_DOS_HEADER)exe;
	auto nt = (PIMAGE_NT_HEADERS)((char*)exe + dos->e_lfanew);
	IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (!dir.VirtualAddress) return false;
	for (auto desc = (PIMAGE_IMPORT_DESCRIPTOR)((char*)exe + dir.VirtualAddress); desc->Name; ++desc) {
		const char* dll = (const char*)exe + desc->Name;
		if (_stricmp(dll, "api-ms-win-crt-runtime-l1-1-0.dll") != 0 && _stricmp(dll, "ucrtbase.dll") != 0) continue;
		if (!desc->OriginalFirstThunk) continue;
		auto names = (PIMAGE_THUNK_DATA)((char*)exe + desc->OriginalFirstThunk);
		auto slots = (PIMAGE_THUNK_DATA)((char*)exe + desc->FirstThunk);
		for (; names->u1.AddressOfData; ++names, ++slots) {
			if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
			auto byName = (PIMAGE_IMPORT_BY_NAME)((char*)exe + names->u1.AddressOfData);
			if (strcmp((const char*)byName->Name, "_initterm_e") != 0) continue;
			void** slot = (void**)&slots->u1.Function;
			DWORD old;
			if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
			s_originalInittermE = (InittermE)*slot;
			s_inittermESlot = slot;
			*slot = (void*)&InittermEHook;
			VirtualProtect(slot, sizeof(void*), old, &old);
			return true;
		}
	}
	return false;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
	if (reason != DLL_PROCESS_ATTACH) return TRUE;
	s_self = instance;
	DisableThreadLibraryCalls(instance);

	if (!IsHostIsaac()) return TRUE;
	if (EnvSet("LAUNCHED_BY_RGONLAUNCHER")) return TRUE; /* the upstream launcher injects zhlLoader itself */
	if (HasArgument(L"-repentogonoff") || HasArgument(L"--repentogonoff") ||
		HasArgument(L"-repentogoff") || HasArgument(L"-repentogone")) {
		Log("REPENTOGON disabled from the command line");
		return TRUE;
	}

	if (!HookInittermE()) {
		Log("could not hook _initterm_e; REPENTOGON will not be loaded");
		MessageBoxA(nullptr, "REPENTOGON: unable to hook the game's startup; REPENTOGON will not be loaded.",
			"REPENTOGON", MB_ICONERROR);
		return TRUE;
	}
	/* Keep this DLL (and therefore the hook target) loaded for the life of the process. */
	HMODULE pin;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
		(LPCWSTR)&InittermEHook, &pin);
	return TRUE;
}
