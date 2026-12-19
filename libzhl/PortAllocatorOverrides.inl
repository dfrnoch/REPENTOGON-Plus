// 1.9.7.20 port: replacement global operator new/delete that use the game's allocator (see PortAllocator.h).
// Include this in exactly one .cpp file of each module (DLL) whose C++ objects can be freed by the game or that
// frees game-allocated memory.

#include <new>
#include "PortAllocator.h"

namespace PortAllocatorDetail {
	inline void* AllocOrThrow(size_t size, size_t alignment) {
		void* p = PortCompat::GameAlloc(size, alignment);
		if (!p) {
			throw std::bad_alloc();
		}
		return p;
	}
}

void* operator new(size_t size) { return PortAllocatorDetail::AllocOrThrow(size, 8); }
void* operator new[](size_t size) { return PortAllocatorDetail::AllocOrThrow(size, 8); }
void* operator new(size_t size, const std::nothrow_t&) noexcept { return PortCompat::GameAlloc(size, 8); }
void* operator new[](size_t size, const std::nothrow_t&) noexcept { return PortCompat::GameAlloc(size, 8); }
void* operator new(size_t size, std::align_val_t al) { return PortAllocatorDetail::AllocOrThrow(size, (size_t)al); }
void* operator new[](size_t size, std::align_val_t al) { return PortAllocatorDetail::AllocOrThrow(size, (size_t)al); }
void* operator new(size_t size, std::align_val_t al, const std::nothrow_t&) noexcept { return PortCompat::GameAlloc(size, (size_t)al); }
void* operator new[](size_t size, std::align_val_t al, const std::nothrow_t&) noexcept { return PortCompat::GameAlloc(size, (size_t)al); }

void operator delete(void* p) noexcept { PortCompat::GameFree(p); }
void operator delete[](void* p) noexcept { PortCompat::GameFree(p); }
void operator delete(void* p, size_t) noexcept { PortCompat::GameFree(p); }
void operator delete[](void* p, size_t) noexcept { PortCompat::GameFree(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { PortCompat::GameFree(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { PortCompat::GameFree(p); }
void operator delete(void* p, std::align_val_t) noexcept { PortCompat::GameFree(p); }
void operator delete[](void* p, std::align_val_t) noexcept { PortCompat::GameFree(p); }
void operator delete(void* p, size_t, std::align_val_t) noexcept { PortCompat::GameFree(p); }
void operator delete[](void* p, size_t, std::align_val_t) noexcept { PortCompat::GameFree(p); }
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept { PortCompat::GameFree(p); }
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept { PortCompat::GameFree(p); }
