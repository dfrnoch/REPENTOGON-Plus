#include "IsaacRepentance.h"
#include "HookSystem.h"
#include "ModReloading.h"

// UpdateWorkshopMods copies subscribed/updated workshop items from steamapps\workshop\content into the mods folder.
// Upstream REPENTOGON skips it because its launcher syncs the mods before starting the game. The drop-in has no
// launcher, so without this new subscriptions and mod updates never reach the mods folder (they are missing from
// the mods list). If the sync changed anything the game resets the mods, which GameRestart turns into a restart;
// DidModReset skips the sync on that restart so it can't loop.
HOOK_METHOD(ModManager, UpdateWorkshopMods, () -> void) {
	bool res = repentogonOptions.GetBool("internal", "DidModReset");
	if (!res && !repentogonOptions.preventModUpdates) {
		super();
	}
	else {
		ZHL::Log("[REPENTOGON] Skipping workshop mod sync (%s)\n", res ? "restarted after a mod reset" : "PreventModUpdates is set");
	}
	repentogonOptions.Write("internal", "DidModReset", "0");
	// UpdateWorkshopMods gets called unconditionally by IsaacStartup, so we can guarantee that the bool is properly reset by doing it here
}

HOOK_METHOD(ModManager, Reset, () -> void) {
		GameRestart(); //if we ever walk back from this, for whateevr reason, we will need to recheck some stuff regarding a few xml reloads on xmldata
}
