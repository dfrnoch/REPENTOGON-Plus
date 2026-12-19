// 1.9.7.20 port: modded collectibles/trinkets in the pause menu's "MY STUFF!" page.
//
// Repentance+ 1.9.7.20 added the "MY STUFF!" pause page (gfx/ui/PauseScreen_MyStuff.anm2, .20 0x8dcb20 init,
// 0x8dd1f0 update, 0x8dd4d0 render). It doesn't read ItemConfig directly: for the selected history entry it
// looks the item id up in the game's item info table at Manager+0x2a800 (.20 0x8ddd04 / 0x8ddc70), two MSVC
// std::map<int, ItemInfo> (collectibles at +0x0, trinkets at +0x8) plus a default "Unknown" record at +0x20 used
// when the id has no entry. The record carries the name, the description lines and the id whose ItemConfig gfx
// is used for the icons (no record -> "Unknown", no icon, no description).
//
// The table is filled by the info_display.xml loader (.20 0x858050, thiscall(this=Manager+0x2a800,
// const char* path, ModEntry* mod)). For the vanilla file (mod == NULL) it first clears the maps and creates a
// record for every collectible 0..732 and trinket 0..189 with .20 0x858530
// (thiscall(this, ItemConfig_Item* item, bool addItemDescription)), then applies the XML. Those bounds are
// hard-coded, and the loader runs before ModManager::LoadConfigs loads the mods' items.xml (Manager::LoadConfigs
// .20 0x967e80: 0x968292 vanilla configs, 0x96884b ModManager::LoadConfigs). Mods only get records if they ship
// their own content/info_display.xml (ModManager::LoadConfigs passes it to the same loader, .20 0x8fecaf), which
// no pre-Repentance+ mod does - so every modded item shows up as "Unknown".
//
// Fix: after ModManager::LoadConfigs, create the missing records with the game's own function, exactly like the
// game does for TMTRAINER items (.20 0x9f7df9: `push 1; push item; lea ecx,[Manager+0x2a800]; call 0x858530`),
// i.e. with the item's items.xml description as the description line. Items that already have a record (all
// vanilla items, and modded items described by a mod's info_display.xml) are left untouched. The list icons are
// fixed separately below.

#include <string>
#include <unordered_map>

#include "IsaacRepentance.h"
#include "HookSystem.h"
#include "SigScan.h"
#include "Log.h"

namespace {
	constexpr size_t kInfoTableOffset = 0x2a800;   // Manager+0x2a800 (.20 0x969450, 0x8feca8, 0x9f7df3)
	constexpr size_t kCollectibleMapOffset = 0x0;  // std::map<int, ItemInfo> {head, size}
	constexpr size_t kTrinketMapOffset = 0x8;

	typedef void(__thiscall* AddItemInfoFn)(void* infoTable, ItemConfig_Item* item, bool addItemDescription);

	AddItemInfoFn FindAddItemInfo() {
		static AddItemInfoFn fn = nullptr;
		static bool searched = false;
		if (!searched) {
			searched = true;
			// .20 0x858530 (unique)
			SigScan scanner("558bec6aff68????????64a1????????5081ec04030000a1????????33c58945??535657508d45??64a3????????8bd98b75??85f60f84????????833e028d7e040f85");
			if (scanner.Scan()) {
				fn = (AddItemInfoFn)scanner.GetAddress();
			}
			else {
				ZHL::Log("[REPENTOGON] ModdedItemInfoDisplay: item info function not found, modded items stay \"Unknown\" in My Stuff\n");
			}
		}
		return fn;
	}

	// MSVC std::map node: _Left 0x0, _Parent 0x4, _Right 0x8, _Color 0xc, _Isnil 0xd, key 0x10.
	bool MapContains(char* map, int key) {
		char* head = *(char**)map;
		if (!head) return false;
		char* node = *(char**)(head + 0x4);
		while (node && !*(bool*)(node + 0xd)) {
			const int k = *(int*)(node + 0x10);
			if (key < k) node = *(char**)(node + 0x0);
			else if (k < key) node = *(char**)(node + 0x8);
			else return true;
		}
		return false;
	}

	int AddMissing(AddItemInfoFn addInfo, char* table, size_t mapOffset, std::vector<ItemConfig_Item*>* items) {
		int added = 0;
		for (size_t i = 1; i < items->size(); ++i) {
			ItemConfig_Item* item = (*items)[i];
			if (!item || MapContains(table + mapOffset, item->id))
				continue;
			addInfo(table, item, true);
			++added;
		}
		return added;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// List icons. The "MY STUFF!" item list (.20 0x8de850) draws vanilla collectibles (id < 733) as frames of the
// "Items" layer of PauseScreen_MyStuff.anm2 at slot + (110, 29), and everything else with
// ModManager::RenderCustomCollectionItem at slot - (36, 15) (.20 0x8dedc0..0x8dee31). That function draws the
// item's sketch from the mod's death-screen sprite (gfx/death items.anm2: ModEntry+0xcf4, frame = item+0xdc,
// loaded flag ModEntry+0xde5; .20 0x904850), or ModManager's "Default" sprite when the mod has none - centred on
// the position it's given. In the My Stuff list that position is off the page (above the top of the screen), so
// modded slots stay empty. While the My Stuff page renders (PauseScreen state 3, .20 0x9cef9b), move the
// position onto the slot, and when the mod has no death-screen sketch, draw the item's own gfx there instead.
// Other callers (death screen, the pause menu's item strip, .20 0x9d024d) are left alone.
namespace {
	constexpr int kPauseStateMyStuff = 3;           // PauseScreen::Render switch, .20 0x9cef9b
	constexpr float kSlotOffsetX = 62.0f;           // RenderCustomCollectionItem pos -> centre of the list slot
	constexpr float kSlotOffsetY = 65.0f;           //   (measured against the vanilla sketches, same units as pos)
	constexpr float kItemGfxScale = 0.5f;           // 32x32 item gfx -> 16x16, the size of a death-screen sketch
	constexpr float kItemGfxPivotY = 10.0f;         // collectible sprite pivot is bottom centre: half its height + 2

	bool s_inMyStuffRender = false;

	struct ItemIcon {
		ANM2* sprite = nullptr;
		std::string gfx;
	};
	std::unordered_map<int, ItemIcon> s_itemIcons;

	ANM2* GetItemIcon(ItemConfig_Item* item) {
		ItemIcon& icon = s_itemIcons[item->id];
		const std::string gfx = item->gfxFilename;
		if (icon.sprite && icon.gfx == gfx)
			return icon.sprite;
		if (!icon.sprite) {
			icon.sprite = new ANM2();
			std::string anm2 = "gfx/005.100_collectible.anm2";
			icon.sprite->Load(anm2, true);
		}
		std::string sheet = gfx;
		icon.sprite->ReplaceSpritesheet(1, sheet);
		icon.sprite->LoadGraphics(true);
		icon.sprite->Play("Idle", true);
		icon.sprite->Update();
		icon.gfx = gfx;
		return icon.sprite;
	}
}

HOOK_METHOD(PauseScreen, Render, () -> void) {
	s_inMyStuffRender = this->state == kPauseStateMyStuff;
	super();
	s_inMyStuffRender = false;
}

HOOK_METHOD(ModManager, RenderCustomCollectionItem, (unsigned int itemID, Vector* pos, Vector* scale, ColorMod* color, BlendMode* blendMode) -> void) {
	if (!s_inMyStuffRender || !pos || !scale)
		return super(itemID, pos, scale, color, blendMode);

	Vector slot(pos->x + kSlotOffsetX * scale->x, pos->y + kSlotOffsetY * scale->y);
	ItemConfig_Item* item = g_Manager->GetItemConfig()->GetCollectible(itemID);
	char* mod = item ? *(char**)((char*)item + 0xe0) : nullptr;  // owning ModEntry (.20 0x904874)
	const bool modHasSketch = mod && *(bool*)(mod + 0xde5);         // .20 0x904879
	if (!item || !mod || modHasSketch || item->gfxFilename.empty())
		return super(itemID, &slot, scale, color, blendMode);

	ANM2* sprite = GetItemIcon(item);
	Vector at(slot.x, slot.y + kItemGfxPivotY * scale->y);
	Vector zero(0.0f, 0.0f);
	sprite->_scale = Vector(kItemGfxScale * scale->x, kItemGfxScale * scale->y);
	if (color)
		sprite->_color = *color;
	sprite->RenderLayer(1, &at, &zero, &zero);
}
HOOK_METHOD(ModManager, LoadConfigs, () -> void) {
	super();

	AddItemInfoFn addInfo = FindAddItemInfo();
	if (!addInfo || !g_Manager)
		return;

	ItemConfig* config = g_Manager->GetItemConfig();
	char* table = (char*)g_Manager + kInfoTableOffset;
	const int collectibles = AddMissing(addInfo, table, kCollectibleMapOffset, config->GetCollectibles());
	const int trinkets = AddMissing(addInfo, table, kTrinketMapOffset, config->GetTrinkets());
	ZHL::Log("[REPENTOGON] ModdedItemInfoDisplay: added My Stuff info for %d collectibles, %d trinkets\n", collectibles, trinkets);
}
