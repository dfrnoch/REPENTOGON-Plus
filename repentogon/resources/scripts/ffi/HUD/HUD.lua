ffi.cdef [[
    struct HUD {
        private struct PlayerHUD PlayerHUDs[8] : 0x0; // PORT 1.9.7.20: confirmed at 0x0; PlayerHUD is 0x6dc now, so the fields after it moved -0x20
        private struct Sprite ChargeBarSprite : 0x3778; // PORT 1.9.7.20: 0x3798 -> 0x3778 (exact:probable:_chargeBarSprite)
        private struct Sprite HeartsSprite : 0x39a0; // PORT 1.9.7.20: 0x39c0 -> 0x39a0 (exact:probable:_heartsSprite)
        private struct Sprite PickupHUDSprite : 0x3ab4; // PORT 1.9.7.20: 0x3ad4 -> 0x3ab4 (exact:probable:_pickupHUDSprite)
        private struct Sprite CardsPillsSprite : 0x3bc8; // PORT 1.9.7.20: 0x3be8 -> 0x3bc8 (exact:probable:_cardsPillsSprite)
        private struct HUDMessage MessageMain : 0x3cdc; // PORT 1.9.7.20: 0x3cfc -> 0x3cdc (exact:probable:_messageMain)
        private struct HUDMessage MessageStack[6] : 0x3ed0; // PORT 1.9.7.20: 0x3ef0 -> 0x3ed0 (exact:confirmed:_messageStack)
        private struct HUDMessage MessagePlayerHUD[4] : 0x4a88; // PORT 1.9.7.20: 0x4aa8 -> 0x4a88 (exact:probable:_messagePlayerHUD)
        private struct Sprite FortuneSprite : 0x5258; // PORT 1.9.7.20: 0x5278 -> 0x5258 (exact:probable:_fortuneSprite)
        private float BossHPBarFill : 0x5490; // PORT 1.9.7.20: 0x54b0 -> 0x5490 (exact:probable:_bossHPBarFill)
        private bool Visible : 0x54cc; // PORT 1.9.7.20: 0x54e4 -> 0x54cc (exact:confirmed:_isVisible)
        private struct Sprite CoopMenuSprite : 0x54dc; // PORT 1.9.7.20: 0x54f4 -> 0x54dc (exact:probable:_coopMenuSprite)
        private struct Sprite InventorySprite : 0x55f0; // PORT 1.9.7.20: 0x5608 -> 0x55f0 (bracket:_coopMenuSprite.._poopSpellsSprite:-0x18)
        private struct Sprite CraftingTableSprite : 0x5704; // PORT 1.9.7.20: 0x571c -> 0x5704 (bracket:_coopMenuSprite.._poopSpellsSprite:-0x18)
        private struct Sprite PoopSpellsSprite : 0x5818; // PORT 1.9.7.20: 0x5830 -> 0x5818 (exact:probable:_poopSpellsSprite)
        private struct HistoryHUD HistoryHUD : 0x5c54; // PORT 1.9.7.20: 0x5c64 -> 0x5c54 (exact:confirmed:_historyHUD)
    } : 0x5c90;
    typedef struct HUD* HUDPtr;

    void L_HUD_AssignPlayerHUDs(struct HUD*);
    void L_HUD_Update(struct HUD*);
    void L_HUD_PostUpdate(struct HUD*);
    void L_HUD_Render(struct HUD*);
    void L_HUD_ShowFortuneText(struct HUD*, const char**, int);
    void L_HUD_ShowStackedItemText(struct HUD*, const char*, const char*, bool, bool);
    void L_HUD_FlashChargeBar(struct HUD*, struct EntityPlayer*, int);
    void L_HUD_FlashRedHearts(struct HUD*, struct EntityPlayer*);
    void L_HUD_InvalidateActiveItem(struct HUD*, struct EntityPlayer*, int);
    void L_HUD_InvalidateCraftingItem(struct HUD*, struct EntityPlayer*);
    void L_HUD_ShowItemTextPlayer(struct HUD*, struct EntityPlayer*, struct ItemConfigItem*, bool);
]]

local repentogon = ffidll
local ffi = ffi

ffi.reentrant(repentogon.L_HUD_ShowFortuneText)
ffi.reentrant(repentogon.L_HUD_ShowStackedItemText)
ffi.reentrant(repentogon.L_HUD_ShowItemTextPlayer)
ffi.reentrant(repentogon.L_HUD_PostUpdate)
ffi.reentrant(repentogon.L_HUD_Render)
ffi.reentrant(repentogon.L_HUD_Update)

local MAX_FORTUNE_LINES = 32

local function IsString(value)
    return type(value) == "string" or type(value) == "number"
end

local function OptString(value)
    if value == nil then
        return ""
    end
    local result = tostring(value) return result
end

local function GetMessage(self, field, index, max)
    index = ffichecks.optnumber(index, 0)
    if index < 0 or index > max then
        ffichecks.argerror(1, string.format("invalid HUD message index %d", index), 3)
    end
    return ffi.getprivate(self, field)[index]
end

local HUDMT
HUDMT = {
    __type = "HUD",
    AssignPlayerHUDs = function(self)
        repentogon.L_HUD_AssignPlayerHUDs(self)
    end,
    FlashChargeBar = function(self, player, slot)
        ffichecks.checkcdata(1, player, "EntityPlayer", true)
        slot = slot or 0
        slot = ffichecks.checkinteger(2, slot)
        repentogon.L_HUD_FlashChargeBar(self, player, slot)
    end,
    FlashRedHearts = function(self, player)
        ffichecks.checkcdata(1, player, "EntityPlayer")
        repentogon.L_HUD_FlashRedHearts(self, player)
    end,
    GetBossHPBarFill = function(self)
        local result = ffi.getprivate(self, "BossHPBarFill") return result
    end,
    GetCardsPillsSprite = function(self)
        local result = ffi.getprivate(self, "CardsPillsSprite") return result
    end,
    GetChargeBarSprite = function(self)
        local result = ffi.getprivate(self, "ChargeBarSprite") return result
    end,
    GetCoopMenuSprite = function(self)
        local result = ffi.getprivate(self, "CoopMenuSprite") return result
    end,
    GetCoopPlayerMessage = function(self, index)
        return GetMessage(self, "MessagePlayerHUD", index, 3)
    end,
    GetCraftingSprite = function(self)
        local result = ffi.getprivate(self, "CraftingTableSprite") return result
    end,
    GetFortuneSprite = function(self)
        local result = ffi.getprivate(self, "FortuneSprite") return result
    end,
    GetHeartsSprite = function(self)
        local result = ffi.getprivate(self, "HeartsSprite") return result
    end,
    GetHistoryHUD = function(self)
        local result = ffi.getprivate(self, "HistoryHUD") return result
    end,
    GetInventorySprite = function(self)
        local result = ffi.getprivate(self, "InventorySprite") return result
    end,
    GetMainMessage = function(self)
        local result = ffi.getprivate(self, "MessageMain") return result
    end,
    GetPickupsHUDSprite = function(self)
        local result = ffi.getprivate(self, "PickupHUDSprite") return result
    end,
    GetPlayerHUD = function(self, index)
        index = ffichecks.optnumber(index, 0)
        if index < 0 or index > 7 then
            ffichecks.argerror(1, string.format("invalid index %d, value must be between 0 and 7", index))
        end
        return ffi.getprivate(self, "PlayerHUDs")[index]
    end,
    GetPoopSpellSprite = function(self)
        local result = ffi.getprivate(self, "PoopSpellsSprite") return result
    end,
    GetStackedMessage = function(self, index)
        return GetMessage(self, "MessageStack", index, 5)
    end,
    GetStreakSprite = function(self)
        local result = ffi.getprivate(ffi.getprivate(self, "MessageMain"), "Sprite") return result
    end,
    InvalidateActiveItem = function(self, player, slot)
        ffichecks.checkcdata(1, player, "EntityPlayer", true)
        slot = slot or 0
        slot = ffichecks.checkinteger(2, slot)
        repentogon.L_HUD_InvalidateActiveItem(self, player, slot)
    end,
    InvalidateCraftingItem = function(self, player)
        ffichecks.checkcdata(1, player, "EntityPlayer", true)
        repentogon.L_HUD_InvalidateCraftingItem(self, player)
    end,
    IsVisible = function(self)
        local result = ffi.getprivate(self, "Visible") return result
    end,
    PostUpdate = function(self)
        repentogon.L_HUD_PostUpdate(self)
    end,
    Render = function(self)
        repentogon.L_HUD_Render(self)
    end,
    SetBossHPBarFill = function(self, fill)
        fill = ffichecks.checknumber(1, fill)
        ffi.setprivate(self, "BossHPBarFill", fill)
    end,
    SetVisible = function(self, visible)
        ffi.setprivate(self, "Visible", not not visible)
    end,
    ShowFortuneText = function(self, ...)
        local lines = {}
        for i = 1, math.min(select("#", ...), MAX_FORTUNE_LINES) do
            local line = select(i, ...)
            if type(line) ~= "string" then
                break
            end
            lines[i] = line
        end
        local buffer = ffi.new("const char*[?]", #lines + 1, lines)
        repentogon.L_HUD_ShowFortuneText(self, buffer, #lines)
    end,
    ShowItemText = function(self, ...)
        local first, second, third, fourth = ...
        if IsString(first) or IsString(second) then
            repentogon.L_HUD_ShowStackedItemText(self, OptString(first), OptString(second),
                ffichecks.optboolean(third, false), ffichecks.optboolean(fourth, true))
        else
            ffichecks.checkcdata(1, first, "EntityPlayer")
            ffichecks.checkcdata(2, second, "ItemConfigItem")
            repentogon.L_HUD_ShowItemTextPlayer(self, first, second, ffichecks.optboolean(third, true))
        end
    end,
    Update = function(self)
        repentogon.L_HUD_Update(self)
    end,
}

HUDMT.__index = HUDMT

ffi.metatype("struct HUD", HUDMT)

HUD = setmetatable({}, {
    __class = HUDMT,
})
