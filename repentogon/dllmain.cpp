#include "ASMPatcher.hpp"
#include "ASMDefinition.h"
#include "libzhl.h"
#include "HookSystem.h"
#include "HookSystem_private.h"
#include "MiscFunctions.h"
#include "SigScan.h"
#include "lua.hpp"

#include <stdio.h>
#include <glad/glad.h>

#include "REPENTOGONOptions.h"
#include "Patches/ASMPatches.h"
#include "LuaInterfaces/LuaRender.h"
#include <UserEnv.h>
#pragma comment(lib, "userenv.lib")

/********************************************************************************
HOOKING

The following macros are used to declare function hooks:
	HOOK_METHOD
	HOOK_STATIC
	HOOK_GLOBAL


The syntax of HOOK_METHOD and HOOK_STATIC is as follows:
	HOOK_METHOD(class name, function name, (arguments) -> return type)
	{
		function body
	}

All hookable class methods are preceded by LIBZHL_API in Isaac.h
If the method is static, use HOOK_STATIC, otherwise use HOOK_METHOD

Writing a hook for a non static class method works pretty much like writing a method
for that class, meaning that the "this" pointer is available and you can access class
members directly without using . or ->

All hooks give access to a special function named super(), which calls the original function


The syntax of HOOK_GLOBAL is pretty much the same, just without a class name:
	HOOK_GLOBAL(function name, (arguments) -> return type)
	{
		function body
	}

It is used to hook into global functions that don't belong to any class

super() doesn't necessarily need to receive the original arguments passed to the hooked function, in fact you can even decide
not to call it all if you want to completely overwrite the behavior of the function in certain cases


When more than one hook are attached to the same function, the last created hook will be executed first, and calling super() in that hook
will call the previous hook instead of the original function:

	Hook2
		code before super()
		Hook1
			code before super()
			original code
			code after super()
		end of Hook 1
		code after super()
	end of Hook 2

You can control the order in which hooks are called by giving them a priority number using the following macros:
	HOOK_METHOD_PRIORITY(class name, function name, priority, (arguments) -> return type)
	HOOK_STATIC_PRIORITY(class name, function name, priority, (arguments) -> return type)
	HOOK_GLOBAL_PRIORITY(function name, priority, (arguments) -> return type)

Hooks with a lower priority number will run first (yeah it's kinda backwards, sorry about that), while hooks with
a high priority number will run last, right before the original function is called
The default priority is 0, and priority numbers can be negative

********************************************************************************/

// Taken from lua.h in LuaJIT
struct override_lua_Debug {
	int event;
	const char* name;	/* (n) */
	const char* namewhat;	/* (n) `global', `local', `field', `method' */
	const char* what;	/* (S) `Lua', `C', `main', `tail' */
	const char* source;	/* (S) */
	int currentline;	/* (l) */
	int nups;		/* (u) number of upvalues */
	int linedefined;	/* (S) */
	int lastlinedefined;	/* (S) */
	char short_src[LUA_IDSIZE]; /* (S) */
	/* private part */
	int i_ci;  /* active function */
};

static int __cdecl OverrideGetInfo(lua_State* L, const char* what, override_lua_Debug* ar) {
	lua_Debug debug = *(lua_Debug*)ar;
	int result = lua_getinfo(L, what, &debug);
	ar->event = debug.event;
	ar->name = debug.name;
	ar->namewhat = debug.namewhat;
	ar->what = debug.what;
	ar->source = debug.source;
	ar->currentline = debug.currentline;
	ar->linedefined = debug.linedefined;
	ar->lastlinedefined = debug.lastlinedefined;
	ar->nups = debug.nups;
	memcpy(ar->short_src, debug.short_src, LUA_IDSIZE);
	ar->i_ci = debug.i_ci;
	return result;
}

// If all attempts to get the user's profile folder fail, the vanilla game falls back to "./", which ends up being:
// `...\steamapps\common\The Binding of Isaac Rebirth\Documents\My Games\Binding of Isaac Repentance+\`
// While stupid and rare, we try to maintain parity with that by going up one level, to that same location.
// If we don't, syncing options and local saves would be impossible, and savedata would be deleted when RGON is reinstalled.
static constexpr char FallbackSaveLocation[] = "../";

static void PatchSaveDirectoryFallback() {
	void* addr = sASMDefinitionHolder->GetDefinition(&AsmDefinitions::SetupSaveDirectoryFinalFallback);

	printf("[REPENTOGON] Patching SetupSaveDirectory fallback @ %p\n", addr);

	const char* ptr = FallbackSaveLocation;

	ASMPatch patch;
	patch.AddBytes("\x68").AddBytes(ByteBuffer().AddAny((char*)&ptr, 4))
		.AddRelativeJump((char*)addr + 0x5);
	sASMPatcher.PatchAt(addr, &patch);
}

static bool IsWritableDirectory(const std::string& path) {
	DWORD attr = GetFileAttributesA(path.c_str());
	if (attr == INVALID_FILE_ATTRIBUTES) {
		return false;
	}
	const bool isDirectory = (attr & FILE_ATTRIBUTE_DIRECTORY);
	const bool isReadOnly = (attr & FILE_ATTRIBUTE_READONLY);
	return isDirectory && !isReadOnly;
}

std::string GetUserPath()
{
	// Note: We do not use UTF-16 functions like GetUserProfileDirectoryW here because the game doesn't either.
	// This code is attempting to recreate the logic that the game uses to decide its save folder (SetupSaveDirectory),
	// since we need to fetch that location earlier/independantly from g_SaveDataPath.
	HANDLE token = nullptr;
	if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
		DWORD size = 0;
		GetUserProfileDirectoryA(token, NULL, &size);
		if (size > 0) {
			std::string path(size, '\0');
			if (GetUserProfileDirectoryA(token, path.data(), &size)) {
				path.pop_back();  // Remove excess null terminator.
				if (IsWritableDirectory(path)) {
					CloseHandle(token);
					return path;
				}
			}
		}
	}
	CloseHandle(token);

	const char* userprofile = std::getenv("USERPROFILE");
	if (userprofile) {
		const std::string path = userprofile;
		if (IsWritableDirectory(path)) {
			return path;
		}
	}

	const char* homedrive = std::getenv("HOMEDRIVE");
	const char* homepath = std::getenv("HOMEPATH");
	if (homedrive && homepath) {
		const std::string path = std::string(homedrive) + homepath;
		if (IsWritableDirectory(path)) {
			return path;
		}
	}
	
	return FallbackSaveLocation;
}

static void FixLuaDump()
{
	// Signature to start of Lua write minidump function ("catch_exception" in ghidra)
	SigScan scanner("558bec83e4f881ecac030000"); // 1.9.7.12: 558bec83e4f881eca4020000 (1.9.7.20: frame grew to 0x3ac, function @0x9460c0)
	if (!scanner.Scan()) {
		fprintf(stderr, "Unable to find Lua write minidump function\n");
		exit(-2);
	}

	// Signature to the lua_getinfo call within the Lua write minidump function
	SigScan getInfoScanner("ff15????????83c40c85c075??68");
	if (!getInfoScanner.Scan()) {
		fprintf(stderr, "Unable to find lua_getinfo call within Lua write minidump function\n");
		exit(-2);
	}

	const char* protectedBase = (const char*)scanner.GetAddress();
	MEMORY_BASIC_INFORMATION info;
	if (VirtualQuery(protectedBase, &info, sizeof(info)) == 0) {
		fprintf(stderr, "VirtualQuery error %d\n", GetLastError());
		exit(-2);
	}

	DWORD protect;
	if (!VirtualProtect(info.BaseAddress, info.RegionSize, PAGE_READWRITE, &protect)) {
		fprintf(stderr, "VirtualProtect error %d\n", GetLastError());
		exit(-2);
	}

	char* base = const_cast<char*>(protectedBase);
	void* target = (void*)OverrideGetInfo;
	char* getInfoCall = (char*)getInfoScanner.GetAddress();  // Base of call lua_getinfo, FF15 ????????
	char buffer[5] = { '\xE8', 0, 0, 0, 0};
	ptrdiff_t diff = (ptrdiff_t)target - (ptrdiff_t)(getInfoCall + 5);
	memcpy(buffer + 1, &diff, sizeof(diff));
	memcpy(getInfoCall, buffer, 5);
	getInfoCall[5] = '\x90';
	/* size_t lineDefinedOffset = 22;
	size_t shortSrcOffset = 17;

	base[lineDefinedOffset] = '\x3C';
	base[shortSrcOffset] = '\x4A'; */

	DWORD dummy;
	if (!VirtualProtect(info.BaseAddress, info.RegionSize, protect, &dummy)) {
		fprintf(stderr, "VirtualProtect error %d\n", GetLastError());
	}

	FlushInstructionCache(GetCurrentProcess(), NULL, 0);
}
char REPENTOGON::stocktitle[256]="";
char REPENTOGON::moddedtitle[256] = "";

// PORT 1.9.7.20 diagnostics: with RGON_PORT_HEAPCHECK=1 in the environment, a watchdog thread validates the process
// heaps continuously and, on the first failure, logs the main thread's registers and a stack scan (module+offset).
// Used to locate heap corruption during start-up (the game terminates with 0xC0000374 without raising an exception).
static DWORD s_mainThreadId = 0;
static void PortHeapWatchdogReport() {
	HANDLE th = OpenThread(THREAD_ALL_ACCESS, FALSE, s_mainThreadId);
	if (!th) return;
	SuspendThread(th);
	CONTEXT ctx{}; ctx.ContextFlags = CONTEXT_FULL;
	if (GetThreadContext(th, &ctx)) {
		auto where = [](DWORD a, char* out, size_t n) {
			HMODULE m = nullptr; char name[MAX_PATH] = "?";
			if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m) && m) {
				GetModuleFileNameA(m, name, MAX_PATH);
				const char* b = strrchr(name, '\\');
				snprintf(out, n, "%s+0x%x", b ? b + 1 : name, a - (DWORD)m);
				return true;
			}
			return false;
		};
		char w[300];
		where(ctx.Eip, w, sizeof(w));
		ZHL::Log("[HEAPCHECK] heap corrupted; main thread eip=%08x (%s) esp=%08x\n", ctx.Eip, w, ctx.Esp);
		DWORD* sp = (DWORD*)ctx.Esp;
		for (int i = 0; i < 0x800; ++i) {
			DWORD v;
			__try { v = sp[i]; } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
			if (where(v, w, sizeof(w)) && !strstr(w, "ntdll") && !strstr(w, "KERNEL") && !strstr(w, "ucrtbase") && !strstr(w, "MSVCP") && !strstr(w, "VCRUNTIME"))
				ZHL::Log("[HEAPCHECK]   esp+%04x: %08x %s\n", i * 4, v, w);
		}
	}
	ResumeThread(th);
	CloseHandle(th);
}
static void PortStackScanHere(const char* what, DWORD status) {
	auto where = [](DWORD a, char* out, size_t n) {
		HMODULE m = nullptr; char name[MAX_PATH] = "?";
		if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m) && m) {
			GetModuleFileNameA(m, name, MAX_PATH);
			const char* b = strrchr(name, '\\');
			snprintf(out, n, "%s+0x%x", b ? b + 1 : name, a - (DWORD)m);
			return true;
		}
		return false;
	};
	char w[300];
	DWORD* sp = (DWORD*)_AddressOfReturnAddress();
	ZHL::Log("[HEAPCHECK] %s status=%08x thread=%u (main=%u)\n", what, status, GetCurrentThreadId(), s_mainThreadId);
	for (int i = 0; i < 0x1000; ++i) {
		DWORD v;
		__try { v = sp[i]; } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
		if (where(v, w, sizeof(w)) && !strstr(w, "KERNEL") && !strstr(w, "ucrtbase") && !strstr(w, "VCRUNTIME"))
			ZHL::Log("[HEAPCHECK]   +%04x: %08x %s\n", i * 4, v, w);
	}
}
static BYTE s_ntTermOrig[8];
static void* s_ntTerm = nullptr;
typedef LONG(NTAPI* NtTerminateProcess_t)(HANDLE, LONG);
static LONG NTAPI PortNtTerminateProcessHook(HANDLE h, LONG status) {
	DWORD old;
	VirtualProtect(s_ntTerm, 8, PAGE_EXECUTE_READWRITE, &old);
	memcpy(s_ntTerm, s_ntTermOrig, 8);
	VirtualProtect(s_ntTerm, 8, old, &old);
	FlushInstructionCache(GetCurrentProcess(), s_ntTerm, 8);
	if ((DWORD)status != 0 && (DWORD)status != 1)
		PortStackScanHere("NtTerminateProcess", (DWORD)status);
	return ((NtTerminateProcess_t)s_ntTerm)(h, status);
}
static void PortInstallTerminateHook() {
	s_ntTerm = (void*)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtTerminateProcess");
	if (!s_ntTerm) return;
	DWORD old;
	memcpy(s_ntTermOrig, s_ntTerm, 8);
	VirtualProtect(s_ntTerm, 8, PAGE_EXECUTE_READWRITE, &old);
	BYTE* p = (BYTE*)s_ntTerm;
	p[0] = 0xE9;
	*(DWORD*)(p + 1) = (DWORD)PortNtTerminateProcessHook - ((DWORD)p + 5);
	VirtualProtect(s_ntTerm, 8, old, &old);
	FlushInstructionCache(GetCurrentProcess(), s_ntTerm, 8);
}
static DWORD WINAPI PortHeapWatchdog(LPVOID) {
	for (;;) {
		HANDLE heaps[64];
		DWORD n = GetProcessHeaps(64, heaps);
		for (DWORD i = 0; i < n && i < 64; ++i) {
			if (!HeapValidate(heaps[i], 0, nullptr)) {
				ZHL::Log("[HEAPCHECK] HeapValidate failed for heap %u (%p)\n", i, heaps[i]);
				PortHeapWatchdogReport();
				return 0;
			}
		}
		Sleep(1);
	}
}

MOD_EXPORT int InitRepentogon(void* poisonAddr, char poisonedValue)
{
	ZHL::Logger logger(true);
	logger.Log("REPENTOGON: ModInit\n");
	s_mainThreadId = GetCurrentThreadId();
	if (getenv("RGON_PORT_HEAPCHECK")) {
		logger.Log("REPENTOGON: heap watchdog enabled (RGON_PORT_HEAPCHECK)\n");
		PortInstallTerminateHook();
		CloseHandle(CreateThread(nullptr, 0, PortHeapWatchdog, nullptr, 0, nullptr));
	}

	logger.Log("REPENTOGON: Initializing options\n");
	repentogonOptions.Init();
	logger.Log("REPENTOGON: Initialized options\n");
	REPENTOGON::UpdateProgressDisplay("Perform ASMPatches");
	logger.Log("REPENTOGON: Performing ASM patches\n");
	PatchSaveDirectoryFallback();
	PerformASMPatches();
	logger.Log("REPENTOGON: Done performing ASM patches\n");

	REPENTOGON::UpdateProgressDisplay("Initialize Shaders");

	logger.Log("REPENTOGON: Initializing shaders\n");
	LuaRender::InitShaders();
	logger.Log("REPENTOGON: Initialized shaders\n");
	logger.Log("REPENTOGON: Initializing ZHL definitions\n");
	Definition::Init();
	logger.Log("REPENTOGON: Initialized ZHL definitions\n");

	logger.Log("REPENTOGON: Fixing LuaDump for Lua 5.4\n");
	FixLuaDump();	//moved to before hooks are added, allows hooking onto exception handler
	logger.Log("REPENTOGON: Fixed LuaDump for Lua 5.4\n");

	ZHL::Log(":REPENTOGON:\n");

	REPENTOGON::UpdateProgressDisplay("ModInit done");
	SigScan::FlushCache();

	ASMPatch patch;
	ByteBuffer buffer;
	buffer.AddByte(poisonedValue);
	patch.AddBytes(buffer);
	sASMPatcher.FlatPatch(poisonAddr, &patch);

	return 0;
}

