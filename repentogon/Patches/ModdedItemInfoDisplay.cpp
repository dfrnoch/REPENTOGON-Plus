// 1.9.7.20 port: modded collectibles, trinkets, cards and pill effects in the pause menu's "MY STUFF!" page.
//
// Repentance+ 1.9.7.20 added the "MY STUFF!" pause page (gfx/ui/PauseScreen_MyStuff.anm2). The page object lives
// at PauseScreen+0x838 (.20 0x9cd8aa update, 0x9cef95 render) with .20 0x8dcb20 init, 0x8dd1f0 update and
// 0x8dd4d0 render. It has four sections: the item list (0x8dd720 update / 0x8de850 render), the selected
// collectible (record at page+0x38, 0x8df350), the held trinket (page+0x50, 0x8ddf10 / 0x8df550) and the pocket
// item (page+0x68 record, page+0x6c sprite, 0x8de180 / 0x8df700). None of them read ItemConfig for the text: they
// look the id up in the game's item info table at Manager+0x2a800, four MSVC std::map<int, ItemInfo>
// (collectibles +0x0, trinkets +0x8, pill effects +0x10, cards +0x18) plus a default "Unknown" record at +0x20
// used when the id has no entry (.20 0x8ddd04 collectibles, 0x8ddc70 trinkets, 0x858b70 pill effects,
// 0x858bd0 cards). The same table also feeds the in-world item info popup (.20 0x8451c0).
//
// The table is filled by the info_display.xml loader (.20 0x858050, thiscall(this=Manager+0x2a800,
// const char* path, ModEntry* mod)). For the vanilla file (mod == NULL) it first clears the maps and creates a
// record for every collectible 0..732 and trinket 0..189 with .20 0x858530
// (thiscall(this, ItemConfig_Item* item, bool addItemDescription)), every card 0..97 and pill effect 0..49
// inline, then applies the XML (.20 0x85ddc0 <cards>, 0x85c5f0 <pills>). Those bounds are hard-coded, and the
// loader runs before ModManager::LoadConfigs loads the mods' items.xml / pocketitems.xml (Manager::LoadConfigs
// .20 0x967e80: 0x968292 vanilla configs, 0x96884b ModManager::LoadConfigs). Mods only get records if they ship
// their own content/info_display.xml (ModManager::LoadConfigs passes it to the same loader, .20 0x8fecaf), which
// no pre-Repentance+ mod does - so every modded collectible and trinket shows up as "Unknown". Modded cards and
// pill effects do get a record from the pocketitems.xml loader, but a half-done one (see FixModdedPocketRecords).
//
// Fix: after ModManager::LoadConfigs (and again whenever the pause screen opens, which is cheap and catches
// anything registered later), fix the modded pocket item records and create the missing records:
// - collectibles and trinkets with the game's own function, exactly like the game does for TMTRAINER items
//   (.20 0x9f7df9: `push 1; push item; lea ecx,[Manager+0x2a800]; call 0x858530`), i.e. with the item's
//   items.xml description as the description line (a "#KEY" description is resolved through the string table);
// - cards and pill effects the way the <cards>/<pills> XML loaders do (.20 0x85de9d.., 0x85c6cd..): a default
//   record from the map's operator[] (.20 0x85f5f0), type 3 (card) / 2 (pill effect), the id, the name from the
//   string table ("PocketItems", current language, like .20 0x72bfb0) and the pocketitems.xml description as an
//   unconditional info line.
// Items that already have a record (all vanilla ones, and modded ones described by a mod's info_display.xml) are
// left untouched. The icons are fixed separately below.
//
// PORT 1.9.7.20: confirmed (Repentance+-only code, no .12 counterpart) - 0x858530 by signature plus its callers
// (vanilla loader 0x858050 at 0x858160 / 0x8581ce; 0x9f7df9 TMTRAINER and 0x9f8422, both with
// this=Manager+0x2a800, the only four calls in the exe); 0x85f5f0 as the call at
// 0x858530+0xf0, checked byte-for-byte at runtime, also called by the <cards>/<pills> loaders (0x85ded6, 0x85c70b);
// 0x858810 / 0x858970 (card / pill effect record) only called from the pocketitems.xml loader 0x7349b0 (0x735bf5,
// 0x735ece); the My Stuff page offsets from its update/render functions listed above. Each lookup that fails
// logs a line and leaves the vanilla behaviour in place.

#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "IsaacRepentance.h"
#include "ASMPatcher.hpp"
#include "HookSystem.h"
#include "SigScan.h"
#include "Log.h"

namespace {
	constexpr size_t kInfoTableOffset = 0x2a800;   // Manager+0x2a800 (.20 0x969450, 0x8feca8, 0x9f7df3)
	constexpr size_t kCollectibleMapOffset = 0x0;  // std::map<int, ItemInfo> {head, size}
	constexpr size_t kTrinketMapOffset = 0x8;
	constexpr size_t kPillMapOffset = 0x10;        // .20 0x858b70 (head at +0x10), 0x85c5f0
	constexpr size_t kCardMapOffset = 0x18;        // .20 0x858bd0 (head at +0x18), 0x85ddc0

	constexpr int kInfoTypePill = 2;               // .20 0x85c6ff `mov [eax], 2`; 0x8dfcb0 checks it for "unidentified"
	constexpr int kInfoTypeCard = 3;               // .20 0x85decd `mov [eax], 3`
	constexpr int kLastVanillaCardId = 97;         // .20 0x858050 card loop `cmp 0x62`; 0x7b41d0 `cmp id, 0x61`
	constexpr int kLastVanillaPillEffect = 49;     // .20 0x858050 pill effect loop `cmp 0x32`

	// One description line (0x68 bytes): .20 0x8564b0 constructor, 0x856df0 destructor. The six vectors hold the
	// <info> conditions (player, notplayer, collectible, notcollectible, trinket, nottrinket; filled by
	// .20 0x85ddc0), achievement and tag follow. An all-empty line is shown unconditionally (.20 0x857900).
	struct InfoLine {
		std::string text;
		std::vector<int> conditions[6];
		int achievement = 0;
		int tag = 0;
	};
	static_assert(sizeof(InfoLine) == 0x68, "ItemInfo line layout");

	// The record (0x114 bytes, .20 0x856c00 constructor). Only the leading fields are touched here.
	struct ItemInfo {
		int type;                          // 0x00: 0 collectible, 1 trinket, 2 pill effect, 3 card
		int id;                            // 0x04
		std::string name;                  // 0x08: drawn as is (.20 0x8df8a0, 0x8dfcb0)
		std::vector<InfoLine> statLines;   // 0x20: generated stat lines (.20 0x858c10)
		std::vector<InfoLine> infoLines;   // 0x2c: <info> lines / items.xml description (.20 0x858530, 0x85f421)
	};
	static_assert(offsetof(ItemInfo, name) == 0x8 && offsetof(ItemInfo, statLines) == 0x20 &&
		offsetof(ItemInfo, infoLines) == 0x2c, "ItemInfo record layout");

	typedef void(__thiscall* AddItemInfoFn)(void* infoTable, ItemConfig_Item* item, bool addItemDescription);
	typedef ItemInfo* (__thiscall* MapIndexFn)(void* map, const int* key);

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

	// std::map<int, ItemInfo>::operator[] (.20 0x85f5f0). The same 12-instruction body is instantiated for a dozen
	// maps in the exe, so take it from the trinket branch of .20 0x858530 instead:
	// 0x858620 `lea ecx,[ebx+8]; call 0x85f5f0` (= function + 0xf0). Also used by the <cards>/<pills> loaders
	// (.20 0x85ded6, 0x85c70b).
	MapIndexFn FindMapIndex() {
		static MapIndexFn fn = nullptr;
		static bool searched = false;
		if (!searched) {
			searched = true;
			unsigned char* addInfo = (unsigned char*)FindAddItemInfo();
			if (addInfo && memcmp(addInfo + 0xf0, "\x8d\x4b\x08\xe8", 4) == 0) {
				unsigned char* target = addInfo + 0xf8 + *(int*)(addInfo + 0xf4);
				// 55 8b ec 83 e4 f8 83 ec 08 8d 04 24 ff 75 08 50 e8 .. .. .. .. 8b 00 83 c0 14 (value at node+0x14)
				if (memcmp(target, "\x55\x8b\xec\x83\xe4\xf8\x83\xec\x08\x8d\x04\x24\xff\x75\x08\x50\xe8", 17) == 0 &&
					memcmp(target + 0x15, "\x8b\x00\x83\xc0\x14", 5) == 0) {
					fn = (MapIndexFn)target;
				}
			}
			if (!fn) {
				ZHL::Log("[REPENTOGON] ModdedItemInfoDisplay: item info map insert not found, cards and pill effects without a record stay \"Unknown\" in My Stuff\n");
			}
		}
		return fn;
	}

	// MSVC std::map node: _Left 0x0, _Parent 0x4, _Right 0x8, _Color 0xc, _Isnil 0xd, key 0x10, value 0x14.
	ItemInfo* MapFind(char* map, int key) {
		char* head = *(char**)map;
		if (!head) return nullptr;
		char* node = *(char**)(head + 0x4);
		while (node && !*(bool*)(node + 0xd)) {
			const int k = *(int*)(node + 0x10);
			if (key < k) node = *(char**)(node + 0x0);
			else if (k < key) node = *(char**)(node + 0x8);
			else return (ItemInfo*)(node + 0x14);
		}
		return nullptr;
	}

	// "#KEY" -> the string table entry for the current language (what the game's own name getters do, .20 0x737a10
	// "Items" / 0x72bfb0 "PocketItems"). Anything else, or a key the table doesn't know, is returned unchanged.
	std::string Localize(const char* category, const std::string& raw) {
		if (raw.size() < 2 || raw[0] != '#' || !g_Manager)
			return raw;
		StringTable* table = g_Manager->GetStringTable();
		bool found = false;
		const char* text = table->GetString(category, table->language, raw.c_str() + 1, &found);
		if (!text || !*text || strcmp(text, "StringTable::InvalidKey") == 0)
			return raw;
		return text;
	}

	int AddMissingItems(AddItemInfoFn addInfo, char* table, size_t mapOffset, std::vector<ItemConfig_Item*>* items) {
		int added = 0;
		for (size_t i = 1; i < items->size(); ++i) {
			ItemConfig_Item* item = (*items)[i];
			if (!item || MapFind(table + mapOffset, item->id))
				continue;
			addInfo(table, item, true);
			++added;
			// 0x858530 copies the raw items.xml description; resolve a "#KEY" one.
			ItemInfo* info = MapFind(table + mapOffset, item->id);
			if (info && !info->infoLines.empty()) {
				std::string& text = info->infoLines.back().text;
				if (!text.empty() && text[0] == '#')
					text = Localize("Items", text);
			}
		}
		return added;
	}

	template<typename Config>
	int AddMissingPocketItems(MapIndexFn index, char* map, int type, std::vector<Config*>* configs) {
		int added = 0;
		for (size_t i = 1; i < configs->size(); ++i) {
			Config* config = (*configs)[i];
			if (!config || MapFind(map, config->id))
				continue;
			const int id = config->id;
			ItemInfo* info = index(map, &id);  // default-constructed record
			if (!info)
				continue;
			info->type = type;
			info->id = id;
			info->name = Localize("PocketItems", config->name);
			const std::string desc = Localize("PocketItems", config->desc);
			if (!desc.empty()) {
				InfoLine line;
				line.text = desc;
				info->infoLines.push_back(std::move(line));
			}
			++added;
		}
		return added;
	}

	// Records the game itself makes for modded cards and pill effects (pocketitems.xml loader .20 0x7349b0 ->
	// 0x858810 card / 0x858970 pill effect, thiscall(Manager+0x2a800, config, true)) copy the raw name and
	// description, and the card one is typed 0 (collectible, .20 0x85886d `mov [ebp-0x190], 0`; the pill effect
	// one is 2, 0x8589cd). The pocket section treats a type 0 record as a collectible id (.20 0x8dfcb0 calls
	// GetCollectible(id) and draws its charge bar), so give modded cards type 3 like the <cards> loader does, and
	// resolve "#KEY" names and descriptions. Vanilla ids (from info_display.xml) are never touched.
	template<typename Config>
	int FixModdedPocketRecords(char* map, int type, int lastVanillaId, std::vector<Config*>* configs) {
		int fixed = 0;
		for (size_t i = lastVanillaId + 1; i < configs->size(); ++i) {
			Config* config = (*configs)[i];
			ItemInfo* info = config ? MapFind(map, config->id) : nullptr;
			if (!info)
				continue;
			bool changed = false;
			if (info->type != type && info->type == 0) {
				info->type = type;
				changed = true;
			}
			if (info->name.size() > 1 && info->name[0] == '#') {
				std::string name = Localize("PocketItems", info->name);
				changed |= name != info->name;
				info->name = std::move(name);
			}
			for (InfoLine& line : info->infoLines) {
				if (line.text.size() > 1 && line.text[0] == '#') {
					std::string text = Localize("PocketItems", line.text);
					changed |= text != line.text;
					line.text = std::move(text);
				}
			}
			fixed += changed;
		}
		return fixed;
	}

	void AddMissingInfo(bool log) {
		if (!g_Manager)
			return;
		AddItemInfoFn addInfo = FindAddItemInfo();
		MapIndexFn index = FindMapIndex();
		ItemConfig* config = g_Manager->GetItemConfig();
		char* table = (char*)g_Manager + kInfoTableOffset;
		int collectibles = 0, trinkets = 0, cards = 0, pills = 0;
		if (addInfo) {
			collectibles = AddMissingItems(addInfo, table, kCollectibleMapOffset, config->GetCollectibles());
			trinkets = AddMissingItems(addInfo, table, kTrinketMapOffset, config->GetTrinkets());
		}
		if (index) {
			cards = AddMissingPocketItems(index, table + kCardMapOffset, kInfoTypeCard, config->GetCards());
			pills = AddMissingPocketItems(index, table + kPillMapOffset, kInfoTypePill, config->GetPillEffects());
		}
		const int fixedCards = FixModdedPocketRecords(table + kCardMapOffset, kInfoTypeCard, kLastVanillaCardId, config->GetCards());
		const int fixedPills = FixModdedPocketRecords(table + kPillMapOffset, kInfoTypePill, kLastVanillaPillEffect, config->GetPillEffects());
		if (log || collectibles || trinkets || cards || pills || fixedCards || fixedPills) {
			ZHL::Log("[REPENTOGON] ModdedItemInfoDisplay: added My Stuff info for %d collectibles, %d trinkets, %d cards, %d pill effects; "
				"fixed %d card and %d pill effect records\n", collectibles, trinkets, cards, pills, fixedCards, fixedPills);
		}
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
	std::unordered_map<ItemConfig_Item*, ItemIcon> s_itemIcons;  // collectible and trinket ids overlap

	ANM2* GetItemIcon(ItemConfig_Item* item) {
		ItemIcon& icon = s_itemIcons[item];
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

// ---------------------------------------------------------------------------------------------------------------
// Pocket card icon. The pocket section (.20 0x8de180) loads the icon into the page's sprite (page+0x6c, drawn by
// 0x8dfcb0 when loaded) only when the pocket item changes (page+0x180 = pocket type, 0 pill / 1 card; page+0x68 =
// record). For a card it shows frame <id> of "CardFronts" in gfx/ui/ui_cardspills.anm2 and, when that frame
// doesn't exist (any modded card), falls back to the "HUD" animation of the card's pickup sprite
// (EntityConfig 5.300.<pickup>), which modded pickups don't have - so modded cards get no icon or the wrong one.
// The HUD draws modded card fronts from the card's own sprite instead (Entity_Player::AnimateCard, .20 0x7b41b0:
// id > 97 with ItemConfig_Card::moddedCardFront, the mod's content/gfx/ui_cardfronts.anm2, playing the card's
// "hud" animation). Do the same for the page's sprite while the My Stuff page is shown.
namespace {
	constexpr size_t kPauseMyStuffPage = 0x838;     // PauseScreen+0x838 (.20 0x9cd8aa, 0x9cef95)
	constexpr size_t kPagePocketInfo = 0x68;        // ItemInfo* (.20 0x8de2ae, 0x8de3ff)
	constexpr size_t kPagePocketSprite = 0x6c;      // ANM2 (.20 0x8de48a, 0x8dfcb0 `param_2 + 0x109`)
	constexpr size_t kPagePocketType = 0x180;       // .20 0x8de223
	constexpr int kPocketTypeCard = 1;

	int s_pocketCardApplied = 0;                    // card id whose front is in the page sprite, 0 = none

	void FixPocketCardIcon(PauseScreen* pause) {
		char* page = (char*)pause + kPauseMyStuffPage;
		ItemInfo* info = *(ItemInfo**)(page + kPagePocketInfo);
		if (!info || *(int*)(page + kPagePocketType) != kPocketTypeCard || info->id <= kLastVanillaCardId) {
			s_pocketCardApplied = 0;
			return;
		}
		ItemConfig_Card* card = g_Manager->GetItemConfig()->GetCard(info->id);
		if (!card || !card->moddedCardFront || card->hudAnim.empty() || card->moddedCardFront->_filename.empty())
			return;
		ANM2* sprite = (ANM2*)(page + kPagePocketSprite);
		// The game reloads the sprite (with another file) whenever the pocket item changes.
		if (s_pocketCardApplied == info->id && sprite->_loaded && sprite->_filename == card->moddedCardFront->_filename)
			return;
		std::string path = card->moddedCardFront->_filename;
		sprite->Load(path, true);
		sprite->Play(card->hudAnim.c_str(), true);
		s_pocketCardApplied = info->id;
	}
}

HOOK_METHOD(PauseScreen, Render, () -> void) {
	s_inMyStuffRender = this->state == kPauseStateMyStuff;
	if (s_inMyStuffRender)
		FixPocketCardIcon(this);
	super();
	s_inMyStuffRender = false;
}

HOOK_METHOD(PauseScreen, Show, () -> void) {
	// Cheap (a map lookup per item); catches items registered after ModManager::LoadConfigs.
	AddMissingInfo(false);
	s_pocketCardApplied = 0;
	super();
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

// ---------------------------------------------------------------------------------------------------------------
// Trinket list icons. Smelted trinkets in the item list are drawn as frame <id - 1> of the "Trinkets" layer of the
// list's death screen sprite (gfx/ui/Death Screen.anm2 at list+0x420; .20 0x8dee6e: `cmp edi,1; jge; mov
// [ebp-0x50],0xbe; jmp; lea eax,[edi-1]; mov [ebp-0x50],eax`, then 0x8deeff sets the frame and 0x8def04.. draws
// it at origin + (110, 29)). The id is the raw one, so a golden trinket (id | 0x8000) and a modded one (> 189, past
// the layer's last frame 188) both end up on the clamped last frame, the "?" sketch. Replace that computation:
// golden trinkets use their base trinket's frame; modded trinkets hide the layer for that slot (the draw,
// .20 0x40a3f0, skips layers whose LayerState+0x74 is clear; the list sets it again for every entry,
// 0x8dee61 trinket / 0x8df083 collectible) and get the trinket's own gfx drawn where a modded collectible's
// icon goes.
namespace {
	constexpr int kLastVanillaTrinket = 189;        // .20 0x858050 trinket loop `cmp 0xbe`; Trinkets frames 0..188
	constexpr int kTrinketIdMask = 0x7fff;          // .20 0x8deb67 `and ecx,0x7fff` (the list's trinket config lookup)
	constexpr int kUnknownTrinketFrame = 0xbe;      // what the list uses for ids < 1
	constexpr size_t kListDeathSprite = 0x420;      // .20 0x8dee5b `lea ecx,[esi+0x420]; GetLayer("Trinkets")`
	constexpr float kCustomItemOffsetX = -36.0f;    // RenderCustomCollectionItem gets origin - (36, 15), scale 1
	constexpr float kCustomItemOffsetY = -15.0f;    //   (.20 0x8dedd9 [0xbcfae4], 0x8dee06 [0xbcfa48])

	// args: the list render's argument pointer (its aligned-stack ebx; [ebx+8] = the Vector* position argument).
	int __stdcall MyStuffTrinketFrame(int rawId, char* listSection, char* frame, char* args) {
		const int id = rawId & kTrinketIdMask;
		if (id < 1)
			return kUnknownTrinketFrame;
		if (id <= kLastVanillaTrinket)
			return id - 1;

		ItemConfig_Item* item = g_Manager->GetItemConfig()->GetTrinket(id);
		if (!item || item->gfxFilename.empty())
			return kUnknownTrinketFrame;
		ANM2* list = (ANM2*)(listSection + kListDeathSprite);
		LayerState* layer = list->GetLayer("Trinkets");
		if (!layer)
			return kUnknownTrinketFrame;
		layer->_visible = false;

		// Slot origin = list position (render argument, [ebx+8]) + slot offset ([ebp-0x58], [ebp-0x5c]),
		// as in .20 0x8def0b.. `movss xmm0,[ebp-0x58]; addss [0xbcfbe4]; addss [edx]`.
		const Vector* origin = *(Vector**)(args + 0x8);
		const float x = *(float*)(frame - 0x58) + origin->x + kCustomItemOffsetX + kSlotOffsetX;
		const float y = *(float*)(frame - 0x5c) + origin->y + kCustomItemOffsetY + kSlotOffsetY + kItemGfxPivotY;
		ANM2* sprite = GetItemIcon(item);
		Vector at(x, y);
		Vector zero(0.0f, 0.0f);
		sprite->_scale = Vector(kItemGfxScale, kItemGfxScale);
		sprite->RenderLayer(1, &at, &zero, &zero);
		return kUnknownTrinketFrame;
	}

	void PatchTrinketListFrame() {
		static bool done = false;
		if (done)
			return;
		done = true;
		// .20 0x8dee6a (unique): `mov byte [eax+0x74],0` (hide "Items"), then the 20-byte frame computation.
		SigScan scanner("c640740083ff017d09c745b0be000000eb068d47ff8945b0");
		if (!scanner.Scan()) {
			ZHL::Log("[REPENTOGON] ModdedItemInfoDisplay: trinket list frame code not found, golden and modded trinkets keep the \"?\" sketch in My Stuff\n");
			return;
		}
		char* addr = (char*)scanner.GetAddress() + 4;
		// Registers here: edi = raw trinket id, esi = list section, ebx = argument pointer, ebp = frame.
		ASMPatch::SavedRegisters saved(ASMPatch::SavedRegisters::Registers::GP_REGISTERS_STACKLESS & ~ASMPatch::SavedRegisters::Registers::EAX, true);
		ASMPatch patch;
		patch.PreserveRegisters(saved)
			.Push(ASMPatch::Registers::EBX)
			.Push(ASMPatch::Registers::EBP)
			.Push(ASMPatch::Registers::ESI)
			.Push(ASMPatch::Registers::EDI)
			.AddInternalCall(MyStuffTrinketFrame)
			.RestoreRegisters(saved)
			.AddBytes("\x89\x45\xb0")  // mov [ebp-0x50], eax
			.AddRelativeJump(addr + 20);
		sASMPatcher.PatchAt(addr, &patch);
	}
}

HOOK_METHOD(ModManager, LoadConfigs, () -> void) {
	super();
	AddMissingInfo(true);
	PatchTrinketListFrame();
}
