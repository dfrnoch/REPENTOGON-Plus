// 1.9.7.20 port: see PortAllocator.h.
#include <Windows.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "PortAllocator.h"

namespace {
	// Start of the game's allocator (.20 0xa84770):
	//   push ebp; mov ebp,esp; sub esp,0xc; push ebx; push esi; mov esi,[stats]; push edi; lea edi,[esi+0x30];
	//   test esi,esi; jne +5; mov edi,[global stats]; movzx eax,cl; sub eax,0
	// Calling convention: cl = mode (0 allocate, 1 free), edx = alignment, then three cdecl stack arguments:
	// size low, size high, pointer to free.
	const int16_t kPattern[] = {
		0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c, 0x53, 0x56, 0x8b, 0x35, -1, -1, -1, -1, 0x57, 0x8d, 0x7e, 0x30,
		0x85, 0xf6, 0x75, 0x05, 0xbf, -1, -1, -1, -1, 0x0f, 0xb6, 0xc1, 0x83, 0xe8, 0x00, 0x74,
	};

	enum : LONG { kUnknown = 0, kFound = 1, kMissing = 2 };
	volatile LONG s_state = kUnknown;
	void* s_gameAllocator = nullptr;

	void* FindGameAllocator() {
		auto base = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
		if (!base) {
			return nullptr;
		}
		auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
		auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
		IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
		const size_t patternSize = sizeof(kPattern) / sizeof(kPattern[0]);
		void* found = nullptr;
		int matches = 0;

		for (unsigned s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++section) {
			if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) {
				continue;
			}
			uint8_t* start = base + section->VirtualAddress;
			size_t size = section->Misc.VirtualSize;
			if (size < patternSize) {
				continue;
			}
			for (size_t i = 0; i + patternSize <= size; ++i) {
				size_t j = 0;
				for (; j < patternSize; ++j) {
					if (kPattern[j] >= 0 && start[i + j] != (uint8_t)kPattern[j]) {
						break;
					}
				}
				if (j == patternSize) {
					if (!found) {
						found = start + i;
					}
					++matches;
				}
			}
		}
		return matches == 1 ? found : nullptr;
	}

	void* GetGameAllocator() {
		LONG state = s_state;
		if (state == kUnknown) {
			// Racing threads compute the same value, so no lock is needed.
			void* fn = FindGameAllocator();
			s_gameAllocator = fn;
			InterlockedExchange(&s_state, fn ? kFound : kMissing);
			state = fn ? kFound : kMissing;
		}
		return state == kFound ? s_gameAllocator : nullptr;
	}

	void* CallGameAllocator(void* fn, unsigned mode, unsigned alignment, size_t bytes, void* block) {
		void* result;
		__asm {
			push block
			push 0
			push bytes
			mov edx, alignment
			mov ecx, mode
			call fn
			add esp, 12
			mov result, eax
		}
		return result;
	}

	// Same block format as the game's allocator, without its memory counters.
	void* FallbackAlloc(size_t size, size_t alignment) {
		if (alignment == 0) {
			alignment = 1;
		}
		if (size > SIZE_MAX - alignment - 7) {
			return nullptr;
		}
		size_t total = size + alignment + 7;
		uint8_t* raw = static_cast<uint8_t*>(malloc(total));
		if (!raw) {
			return nullptr;
		}
		uintptr_t p = reinterpret_cast<uintptr_t>(raw) + 8;
		if (p % alignment) {
			p += alignment - (p % alignment);
		}
		reinterpret_cast<uint32_t*>(p)[-1] = static_cast<uint32_t>(total);
		reinterpret_cast<void**>(p)[-2] = raw;
		return reinterpret_cast<void*>(p);
	}

	void FallbackFree(void* ptr) {
		free(reinterpret_cast<void**>(ptr)[-2]);
	}
}

namespace PortCompat {
	LIBZHL_API void* GameAlloc(size_t size, size_t alignment) {
		if (alignment < 8) {
			alignment = 8;
		}
		if (void* fn = GetGameAllocator()) {
			return CallGameAllocator(fn, 0, static_cast<unsigned>(alignment), size, nullptr);
		}
		return FallbackAlloc(size, alignment);
	}

	LIBZHL_API void GameFree(void* ptr) {
		if (!ptr) {
			return;
		}
		if (void* fn = GetGameAllocator()) {
			CallGameAllocator(fn, 1, 1, 0, ptr);
			return;
		}
		FallbackFree(ptr);
	}

	LIBZHL_API bool GameAllocatorFound() {
		return GetGameAllocator() != nullptr;
	}

	LIBZHL_API bool RescanGameAllocator() {
		// The game's code may still have been packed (SteamStub) when the first allocation happened. Blocks from
		// the fallback use the same format, so switching later is safe.
		if (s_state == kMissing) {
			InterlockedExchange(&s_state, kUnknown);
		}
		return GetGameAllocator() != nullptr;
	}
}

#include "PortAllocatorOverrides.inl"
