ffi.cdef[[
	struct ItemOverlay {
        int State : 0x0;
        int OverlayID : 0x4;
        struct Sprite Sprite : 0x8;
        int Delay : 0x119c; // PORT 1.9.7.20: 0x1144 -> 0x119c (exact:confirmed:_delay)
        private struct EntityPlayer* Player : 0x11a0; // PORT 1.9.7.20: 0x1148 -> 0x11a0 (exact:confirmed:_player)
        struct Sprite MegaMushPlayerSprite : 0x11a4; // PORT 1.9.7.20: 0x114c -> 0x11a4 (exact:confirmed:_megaMushPlayerSprite)
	} : 0x12b8;

    struct ItemOverlay* L_ItemOverlay_Get();
    void L_ItemOverlay_Show(int, int, struct EntityPlayer*);
]]

local ffi = ffi
local repentogon = ffidll

ffi.reentrant(repentogon.L_ItemOverlay_Show)

local ItemOverlayMT
ItemOverlayMT = {
    __type = "ItemOverlay",
}

ItemOverlayMT.__index = ItemOverlayMT

local ItemOverlayT = ffi.metatype("struct ItemOverlay", ItemOverlayMT)

local function GetItemOverlay()
    local result = repentogon.L_ItemOverlay_Get() return result
end

ItemOverlay = {
    GetDelay = function()
        return GetItemOverlay().Delay
    end,
    GetMegaMushPlayerSprite = function()
        return GetItemOverlay().MegaMushPlayerSprite
    end,
    GetOverlayID = function()
        return GetItemOverlay().OverlayID
    end,
    GetPlayer = function()
        local result = ffi.getprivate(GetItemOverlay(), "Player") return result
    end,
    GetSprite = function()
        return GetItemOverlay().Sprite
    end,
    Show = function(giantbookID, delay, player)
        giantbookID = ffichecks.checkinteger(1, giantbookID)
        delay = delay or 0
        delay = ffichecks.checkinteger(2, delay)
        ffichecks.checkcdata(3, player, "EntityPlayer", true)
        repentogon.L_ItemOverlay_Show(giantbookID, delay, player)
    end,
}
