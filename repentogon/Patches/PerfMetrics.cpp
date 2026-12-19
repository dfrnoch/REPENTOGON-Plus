// Optional frame-time instrumentation for performance work. Everything here is inert unless the
// REPENTOGON_PERF environment variable is set when the game starts.
//
// REPENTOGON_PERF=1          writes perf_frames.csv in the game folder: one line per frame with the time
//                            spent in Manager::Update, Manager::Render, the gap until the next frame and
//                            the time spent inside Lua (outermost lua_pcall), plus perf_callbacks.csv with
//                            cumulative Lua time per callback id every 300 frames.
// REPENTOGON_PERF_SAMPLE=1   also samples the main thread's instruction pointer (and the return addresses
//                            found on its stack) about once per millisecond into perf_samples.bin, with the
//                            module list in perf_modules.txt, for offline symbolisation.
// REPENTOGON_PERF_LUAPROF=1  also runs LuaJIT's sampling profiler (1 ms) and writes aggregated Lua stacks
//                            per 300-frame window into perf_luaprof.txt.
#include <Windows.h>
#include <winternl.h>
#include <Psapi.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "IsaacRepentance.h"
#include "HookSystem.h"
#include "LuaCore.h"
#include "Log.h"

#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "psapi.lib")

namespace PerfMetrics {

bool s_enabled = false;
bool s_sample = false;
double s_usPerTick = 0.0;

FILE* s_frames = nullptr;
FILE* s_callbacks = nullptr;

inline int64_t Now() {
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return t.QuadPart;
}

inline double Us(int64_t ticks) { return (double)ticks * s_usPerTick; }

struct FrameAcc {
	int64_t updateStart = 0;
	int64_t update = 0;
	int64_t render = 0;
	int64_t lua = 0;
	uint32_t luaCalls = 0;
	int64_t lastRenderEnd = 0;
} s_frame;

// Lua time per callback id (0..2047, anything else in the last slot).
constexpr int kCallbackSlots = 2048;
struct CbStat { uint64_t count; int64_t ticks; };
CbStat s_cb[kCallbackSlots] = {};

int s_luaDepth = 0;

typedef int(__cdecl* lua_pcall_t)(lua_State*, int, int, int);
typedef int(__cdecl* lua_pcallk_t)(lua_State*, int, int, int, intptr_t, void*);
lua_pcall_t s_realPcall = nullptr;
lua_pcallk_t s_realPcallk = nullptr;

inline int PeekCallbackId(lua_State* L, int nargs) {
	if (nargs >= 1 && lua_type(L, -nargs) == LUA_TNUMBER) {
		int id = (int)lua_tointeger(L, -nargs);
		if (id >= 0 && id < kCallbackSlots - 1) return id;
	}
	return kCallbackSlots - 1;
}

int __cdecl PcallHook(lua_State* L, int nargs, int nresults, int errfunc) {
	if (s_luaDepth++ != 0) {
		int r = s_realPcall(L, nargs, nresults, errfunc);
		--s_luaDepth;
		return r;
	}
	const int id = PeekCallbackId(L, nargs);
	const int64_t t0 = PerfMetrics::Now();
	int r = s_realPcall(L, nargs, nresults, errfunc);
	const int64_t dt = Now() - t0;
	--s_luaDepth;
	s_frame.lua += dt;
	s_frame.luaCalls++;
	s_cb[id].count++;
	s_cb[id].ticks += dt;
	return r;
}

int __cdecl PcallkHook(lua_State* L, int nargs, int nresults, int errfunc, intptr_t ctx, void* k) {
	if (s_luaDepth++ != 0) {
		int r = s_realPcallk(L, nargs, nresults, errfunc, ctx, k);
		--s_luaDepth;
		return r;
	}
	const int id = PeekCallbackId(L, nargs);
	const int64_t t0 = PerfMetrics::Now();
	int r = s_realPcallk(L, nargs, nresults, errfunc, ctx, k);
	const int64_t dt = Now() - t0;
	--s_luaDepth;
	s_frame.lua += dt;
	s_frame.luaCalls++;
	s_cb[id].count++;
	s_cb[id].ticks += dt;
	return r;
}

// Redirect one module's import of `func` from the Lua DLL to `hook`.
int PatchImport(HMODULE module, const char* func, void* expected, void* hook) {
	if (!module || !expected) return 0;
	auto base = (uint8_t*)module;
	auto dos = (IMAGE_DOS_HEADER*)base;
	auto nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
	auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IAT];
	if (!dir.VirtualAddress || !dir.Size) return 0;
	// Walk the whole IAT and swap every slot that holds the real function: this does not depend on the
	// import names, which the game's packer does not keep in a usable form.
	auto slot = (void**)(base + dir.VirtualAddress);
	auto end = (void**)(base + dir.VirtualAddress + dir.Size);
	int n = 0;
	for (; slot < end; ++slot) {
		if (*slot == expected) {
			DWORD old;
			VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old);
			*slot = hook;
			VirtualProtect(slot, sizeof(void*), old, &old);
			++n;
		}
	}
	(void)func;
	return n;
}

// --- sampler ------------------------------------------------------------------------------------
HANDLE s_mainThread = nullptr;
std::atomic<bool> s_samplerRun{ false };
FILE* s_samples = nullptr;

struct CodeRange { uintptr_t lo, hi; };
std::vector<CodeRange> s_code;

bool InCode(uintptr_t a) {
	for (auto& r : s_code) if (a >= r.lo && a < r.hi) return true;
	return false;
}

// A stack word is taken as a return address if it points into a loaded module's code right after a call.
bool LooksLikeReturn(uintptr_t a) {
	if (!InCode(a)) return false;
	const uint8_t* p = (const uint8_t*)a;
	__try {
		if (p[-5] == 0xE8) return true;                                  // call rel32
		if (p[-2] == 0xFF && ((p[-1] & 0x38) == 0x10)) return true;      // call reg / [reg]
		if (p[-3] == 0xFF && ((p[-2] & 0x38) == 0x10)) return true;      // call [reg+disp8]
		if (p[-6] == 0xFF && ((p[-5] & 0x38) == 0x10)) return true;      // call [disp32] / [reg+disp32]
		if (p[-7] == 0xFF && ((p[-6] & 0x38) == 0x10)) return true;      // call [sib+disp32]
	}
	__except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
	return false;
}

void CollectModules() {
	HMODULE mods[512];
	DWORD needed = 0;
	FILE* f = fopen("perf_modules.txt", "w");
	if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) {
		for (DWORD i = 0; i < needed / sizeof(HMODULE); ++i) {
			MODULEINFO mi;
			char path[MAX_PATH];
			GetModuleInformation(GetCurrentProcess(), mods[i], &mi, sizeof(mi));
			GetModuleFileNameA(mods[i], path, MAX_PATH);
			s_code.push_back({ (uintptr_t)mi.lpBaseOfDll, (uintptr_t)mi.lpBaseOfDll + mi.SizeOfImage });
			if (f) fprintf(f, "%08x %08x %s\n", (unsigned)(uintptr_t)mi.lpBaseOfDll, (unsigned)mi.SizeOfImage, path);
		}
	}
	if (f) fclose(f);
}

void SamplerLoop() {
	timeBeginPeriod(1);
	NT_TIB tib{};
	std::vector<uint32_t> rec;
	rec.reserve(128); // no heap allocation while the main thread is suspended
	uint32_t modulesRefresh = 0;
	while (s_samplerRun.load()) {
		Sleep(1);
		if ((++modulesRefresh % 5000) == 1) {
			s_code.clear();
			CollectModules();
		}
		if (SuspendThread(s_mainThread) == (DWORD)-1) continue;
		CONTEXT ctx{};
		ctx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
		if (GetThreadContext(s_mainThread, &ctx)) {
			rec.clear();
			rec.push_back((uint32_t)ctx.Eip);
			// scan up to 64 KB of stack for return addresses
			uintptr_t sp = ctx.Esp;
			MEMORY_BASIC_INFORMATION mbi;
			if (VirtualQuery((void*)sp, &mbi, sizeof(mbi))) {
				uintptr_t top = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
				uintptr_t end = (std::min)(top, sp + 65536);
				for (uintptr_t p = sp; p + 4 <= end && rec.size() < 96; p += 4) {
					uintptr_t v = *(uintptr_t*)p;
					if (LooksLikeReturn(v)) rec.push_back((uint32_t)v);
				}
			}
		}
		ResumeThread(s_mainThread);
		if (!rec.empty()) {
			uint32_t n = (uint32_t)rec.size();
			uint32_t frame = g_Manager ? g_Manager->_framecount : 0;
			fwrite(&frame, 4, 1, s_samples);
			fwrite(&n, 4, 1, s_samples);
			fwrite(rec.data(), 4, n, s_samples);
		}
	}
	timeEndPeriod(1);
}

// --- LuaJIT profiler ----------------------------------------------------------------------------
// The VM's own sampling profiler (1 ms timer, stacks taken at the next safe point inside the VM).
// Stacks are aggregated per 300-frame window into perf_luaprof.txt as "<count> <vmstate>;<root;...;leaf>".
typedef void(*luaJIT_profile_callback)(void* data, lua_State* L, int samples, int vmstate);
typedef void(__cdecl* luaJIT_profile_start_t)(lua_State* L, const char* mode, luaJIT_profile_callback cb, void* data);
typedef const char* (__cdecl* luaJIT_profile_dumpstack_t)(lua_State* L, const char* fmt, int depth, size_t* len);

luaJIT_profile_start_t s_profStart = nullptr;
luaJIT_profile_dumpstack_t s_profDump = nullptr;
bool s_luaprofWanted = false;
bool s_luaprofRunning = false;
FILE* s_luaprof = nullptr;
std::unordered_map<std::string, uint32_t> s_luaprofAgg;

void LuaProfCallback(void*, lua_State* L, int, int vmstate) {
	size_t len = 0;
	const char* s = s_profDump(L, "pF;", -48, &len);
	std::string key;
	key.reserve(len + 2);
	key.push_back((char)vmstate);
	key.push_back(';');
	key.append(s, len);
	++s_luaprofAgg[key];
}

void LuaProfMaybeStart() {
	if (!s_luaprofWanted || s_luaprofRunning || !g_LuaEngine || !g_LuaEngine->_state) return;
	s_luaprofRunning = true;
	s_profStart(g_LuaEngine->_state, "fi1", &LuaProfCallback, nullptr);
	ZHL::Log("[PerfMetrics] LuaJIT profiler started\n");
}

void LuaProfFlush(uint32_t frame) {
	if (!s_luaprof) return;
	fprintf(s_luaprof, "# frame %u\n", frame);
	for (auto& kv : s_luaprofAgg) fprintf(s_luaprof, "%u %s\n", kv.second, kv.first.c_str());
	s_luaprofAgg.clear();
	fflush(s_luaprof);
}

void Init() {
	char buf[16];
	if (!GetEnvironmentVariableA("REPENTOGON_PERF", buf, sizeof(buf)) || buf[0] == '0') return;
	LARGE_INTEGER f;
	QueryPerformanceFrequency(&f);
	s_usPerTick = 1e6 / (double)f.QuadPart;
	s_frames = fopen("perf_frames.csv", "w");
	s_callbacks = fopen("perf_callbacks.csv", "w");
	if (!s_frames || !s_callbacks) return;
	setvbuf(s_frames, nullptr, _IOFBF, 1 << 20);
	fprintf(s_frames, "frame,update_us,render_us,gap_us,lua_us,lua_calls\n");
	fprintf(s_callbacks, "frame,callback,count,us\n");
	fflush(s_frames);
	fflush(s_callbacks);

	HMODULE lua = GetModuleHandleA("Lua5.3.3r.dll");
	void* pcall = (void*)GetProcAddress(lua, "lua_pcall");
	void* pcallk = (void*)GetProcAddress(lua, "lua_pcallk");
	s_realPcall = (lua_pcall_t)pcall;
	s_realPcallk = (lua_pcallk_t)pcallk;
	int n = 0;
	for (const char* m : { (const char*)nullptr, "libzhl.dll", "zhlREPENTOGON.dll" }) {
		HMODULE h = GetModuleHandleA(m);
		n += PatchImport(h, "lua_pcall", pcall, (void*)&PcallHook);
		n += PatchImport(h, "lua_pcallk", pcallk, (void*)&PcallkHook);
	}
	ZHL::Log("[PerfMetrics] enabled, %d Lua call imports redirected\n", n);
	s_enabled = true;

	if (GetEnvironmentVariableA("REPENTOGON_PERF_LUAPROF", buf, sizeof(buf)) && buf[0] != '0') {
		s_profStart = (luaJIT_profile_start_t)GetProcAddress(lua, "luaJIT_profile_start");
		s_profDump = (luaJIT_profile_dumpstack_t)GetProcAddress(lua, "luaJIT_profile_dumpstack");
		if (s_profStart && s_profDump && (s_luaprof = fopen("perf_luaprof.txt", "w"))) {
			s_luaprofWanted = true;
		}
		else {
			ZHL::Log("[PerfMetrics] LuaJIT profiler not available\n");
		}
	}

	if (GetEnvironmentVariableA("REPENTOGON_PERF_SAMPLE", buf, sizeof(buf)) && buf[0] != '0') {
		DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &s_mainThread,
			THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
		s_samples = fopen("perf_samples.bin", "wb");
		if (s_samples) {
			setvbuf(s_samples, nullptr, _IOFBF, 1 << 20);
			s_sample = true;
			s_samplerRun = true;
			std::thread(SamplerLoop).detach();
			ZHL::Log("[PerfMetrics] main thread sampler started\n");
		}
	}
}

void EndFrame(int64_t renderEnd) {
	const uint32_t frame = g_Manager->_framecount;
	const int64_t gap = s_frame.lastRenderEnd ? s_frame.updateStart - s_frame.lastRenderEnd : 0;
	fprintf(s_frames, "%u,%.1f,%.1f,%.1f,%.1f,%u\n", frame, Us(s_frame.update), Us(s_frame.render), Us(gap),
		Us(s_frame.lua), s_frame.luaCalls);
	if (frame % 300 == 0) {
		for (int i = 0; i < kCallbackSlots; ++i) {
			if (s_cb[i].count) fprintf(s_callbacks, "%u,%d,%llu,%.0f\n", frame, i, s_cb[i].count, Us(s_cb[i].ticks));
		}
		fflush(s_callbacks);
		if (s_samples) fflush(s_samples);
		LuaProfFlush(frame);
	}
	if (frame % 60 == 0) {
		fflush(s_frames);
		LuaProfMaybeStart();
	}
	s_frame.update = s_frame.render = s_frame.lua = 0;
	s_frame.luaCalls = 0;
	s_frame.lastRenderEnd = renderEnd;
}

} // namespace PerfMetrics

// Outermost hooks (lowest priority installs last, so it runs first).
HOOK_STATIC_PRIORITY(Manager, Update, -1000000, (bool unk) -> void, __stdcall) {
	using namespace PerfMetrics;
	if (!s_enabled) {
		static bool once = false;
		if (!once) {
			once = true;
			PerfMetrics::Init();
		}
		if (!s_enabled) return super(unk);
	}
	const int64_t t0 = PerfMetrics::Now();
	s_frame.updateStart = t0;
	super(unk);
	s_frame.update += PerfMetrics::Now() - t0;
}

HOOK_METHOD_PRIORITY(Manager, Render, -1000000, () -> void) {
	using namespace PerfMetrics;
	if (!s_enabled) return super();
	const int64_t t0 = PerfMetrics::Now();
	super();
	const int64_t t1 = PerfMetrics::Now();
	s_frame.render += t1 - t0;
	PerfMetrics::EndFrame(t1);
}
