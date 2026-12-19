#pragma once

// 1.9.7.20 port: Repentance+ v1.9.7.20 no longer uses plain malloc/free for operator new/delete. Its allocator
// (game function at .20 0xa84770, operator new 0xa28dd0, operator delete 0xa28e10) over-allocates and stores an
// 8 byte header in front of every block ([p-8] = pointer returned by malloc, [p-4] = malloc size) and keeps memory
// counters. Its operator delete frees [p-8], so a block that REPENTOGON allocated with the CRT's operator new and
// that the game later frees (or the other way round), e.g. the buffer of a std::string that a hook assigns to a game
// string, corrupts the heap (0xC0000374).
//
// libzhl and zhlREPENTOGON therefore replace their global operator new/delete with these functions, which call the
// game's allocator (found by a signature scan of the game module) or, if it cannot be found, use the same header
// format themselves, so that memory can cross between the game and the mod in both directions.

#include <cstddef>
#include "libzhl.h"

namespace PortCompat {
	LIBZHL_API void* GameAlloc(size_t size, size_t alignment);
	LIBZHL_API void GameFree(void* ptr);
	// True when the game's own allocator was found (otherwise the compatible fallback is used).
	LIBZHL_API bool GameAllocatorFound();
	// Looks for the game's allocator again if an earlier scan failed. Returns GameAllocatorFound().
	LIBZHL_API bool RescanGameAllocator();
}
