#pragma once

// 1.9.7.20 port: some ZHL definitions have no 1.9.7.20 counterpart (see the "PORT 1.9.7.20: UNRESOLVED"
// comments in libzhl/functions). libzhl leaves them null instead of refusing to load (Definition::Init),
// skips hooks on them, and lists them in zhl_unresolved.log. Code that calls one must check first and
// degrade (feature disabled, logged once) instead of calling a null pointer.
//
// This header deliberately does not include HookSystem_private.h (it #undefs VOID, which breaks Windows headers
// included after it).

#include "libzhl.h"

namespace PortCompat {
	// True if every ZHL definition with this short name ("Class::Name" or "g_Name") was found in the game.
	LIBZHL_API bool IsResolved(const char* name);

	// Logs once per call site when the definition is missing.
	LIBZHL_API bool CheckResolved(const char* name, const char* feature, bool& logged);
}

// True if the ZHL function ("Class::Name") or variable ("g_Name") was found. Cached per call site.
#define ZHL_RESOLVED(name, feature) ([]() -> bool { \
	static bool logged = false; \
	static const bool resolved = PortCompat::CheckResolved(name, feature, logged); \
	return resolved; \
}())

// For Lua bindings: raise a Lua error instead of calling a missing function.
#define ZHL_REQUIRE_LUA(L, name) do { \
	if (!ZHL_RESOLVED(name, "a Lua API function")) { \
		return luaL_error(L, "%s is not available on Repentance+ v1.9.7.20 (REPENTOGON port)", name); \
	} \
} while (0)
