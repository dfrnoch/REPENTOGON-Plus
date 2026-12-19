ffi.cdef [[
    struct OptionsConfig {
        float MusicVolume : 0x18; // PORT 1.9.7.20: unchanged
        float SFXVolume : 0x1c; // PORT 1.9.7.20: unchanged
        float MapOpacity : 0x20; // PORT 1.9.7.20: unchanged
        bool Fullscreen : 0x24; // PORT 1.9.7.20: unchanged
        bool Filter : 0x25; // PORT 1.9.7.20: unchanged
        float Gamma : 0x28; // PORT 1.9.7.20: unchanged
        float Exposure : 0x2c; // PORT 1.9.7.20: unchanged
        float Brightness : 0x30; // PORT 1.9.7.20: unchanged
        float Contrast : 0x34; // PORT 1.9.7.20: unchanged
        int DisplayPopups : 0x3c; // PORT 1.9.7.20: unchanged
        bool FoundHUD : 0x40; // PORT 1.9.7.20: unchanged
        int CameraStyle : 0x44; // PORT 1.9.7.20: unchanged
        int ExtraHUDStyle : 0x48; // PORT 1.9.7.20: unchanged
        float HUDOffset : 0x4c; // PORT 1.9.7.20: unchanged
        bool RumbleEnabled : 0x52; // PORT 1.9.7.20: unchanged
        bool ChargeBars : 0x53; // PORT 1.9.7.20: unchanged
        bool BulletVisibility : 0x54; // PORT 1.9.7.20: unchanged
        bool AimLockEnabled : 0x55; // PORT 1.9.7.20: unchanged
        int TouchMode : 0x58; // PORT 1.9.7.20: unchanged
        bool DebugConsoleEnabled : 0x5c; // PORT 1.9.7.20: unchanged
        bool VSync : 0x67; // PORT 1.9.7.20: was 0x5d (options.ini loader .20 0x9396c0)
        bool PauseOnFocusLost : 0x69; // PORT 1.9.7.20: was 0x5f (options.ini loader .20 0x9396c0)
        bool MouseControl : 0x6a; // PORT 1.9.7.20: was 0x60 (options.ini loader .20 0x9396c0)
        uint32_t MaxScale : 0x6c; // PORT 1.9.7.20: was 0x64 (options.ini loader .20 0x9396c0)
        uint32_t MaxRenderScale : 0x70; // PORT 1.9.7.20: was 0x68 (options.ini loader .20 0x9396c0)
        int WindowWidth : 0x74; // PORT 1.9.7.20: was 0x6c (options.ini loader .20 0x9396c0)
        int WindowHeight : 0x78; // PORT 1.9.7.20: was 0x70 (options.ini loader .20 0x9396c0)
        int WindowPosX : 0x7c; // PORT 1.9.7.20: was 0x74 (options.ini loader .20 0x9396c0)
        int WindowPosY : 0x80; // PORT 1.9.7.20: was 0x78 (options.ini loader .20 0x9396c0)
        uint32_t ConsoleFont : 0x60; // PORT 1.9.7.20: was 0x7c (options.ini loader .20 0x9396c0)
        bool FadedConsoleDisplay : 0x64; // PORT 1.9.7.20: was 0x80 (options.ini loader .20 0x9396c0)
        bool SaveCommandHistory : 0x65; // PORT 1.9.7.20: was 0x81 (options.ini loader .20 0x9396c0)
        private bool UseExclusiveFullscreen : 0x66; // PORT 1.9.7.20: replaces UseBorderlessFullscreen (0x82) with the inverted meaning; Options.UseBorderlessFullscreen goes through L_Options_*BorderlessFullscreen
        bool BossHPOnBottom : 0x90; // PORT 1.9.7.20: was 0x8e (options.ini loader .20 0x9396c0)
        int AnnouncerVoiceMode : 0x94; // PORT 1.9.7.20: was 0x90 (options.ini loader .20 0x9396c0)
        int JacobEsauControls : 0x98; // PORT 1.9.7.20: was 0x94 (options.ini loader .20 0x9396c0)
        bool AscentVoiceOver : 0x9c; // PORT 1.9.7.20: was 0x98 (options.ini loader .20 0x9396c0)
        int OnlineHUD : 0xa0; // PORT 1.9.7.20: was 0x9c (options.ini loader .20 0x9396c0)
        bool StreamerMode : 0xa4; // PORT 1.9.7.20: was 0xa0 (options.ini loader .20 0x9396c0)
        int OnlinePlayerVolume : 0xa8; // PORT 1.9.7.20: was 0xa4 (options.ini loader .20 0x9396c0)
        int OnlinePlayerOpacity : 0xac; // PORT 1.9.7.20: was 0xa8 (options.ini loader .20 0x9396c0)
        bool OnlineChatEnabled : 0xb0; // PORT 1.9.7.20: was 0xac (options.ini loader .20 0x9396c0)
        bool OnlineChatFilterEnabled : 0xb1; // PORT 1.9.7.20: was 0xad (options.ini loader .20 0x9396c0)
        int OnlineColorSet : 0xb4; // PORT 1.9.7.20: was 0xb0 (options.ini loader .20 0x9396c0)
        int OnlineInputDelay : 0xb8; // PORT 1.9.7.20: was 0xb4 (options.ini loader .20 0x9396c0)
    } : 0xc8; // PORT 1.9.7.20: was 0xbc

    struct OptionsConfig* L_Options_Get();
    const char* L_Options_GetLanguage();
    void L_Options_SetFullscreen(bool);
    bool L_Options_GetBorderlessFullscreen();
    void L_Options_SetBorderlessFullscreen(bool);
    void L_Options_SetVSync(bool);
    void L_Options_SetMusicVolume(float);
    void L_Options_ClearSFXVolumeModifier();
    bool L_Options_GetRepentogonOption(int);
    void L_Options_SetRepentogonOption(int, bool);
]]

local ffi = ffi
local repentogon = ffidll

local options
local function Config()
    if options == nil then
        options = repentogon.L_Options_Get()
    end
    return options
end

local getters = {}
local setters = {}

local function CheckedBool(name, writable)
    getters[name] = function()
        return Config()[name]
    end
    if writable then
        setters[name] = function(value)
            Config()[name] = ffichecks.checkboolean(1, value)
        end
    end
end

local function Number(name, writable)
    getters[name] = function()
        return Config()[name]
    end
    if writable then
        setters[name] = function(value)
            value = ffichecks.checknumber(1, value)
            Config()[name] = value
        end
    end
end

local function Integer(name, writable, min, max)
    getters[name] = function()
        return Config()[name]
    end
    if writable then
        setters[name] = function(value)
            value = ffichecks.checkinteger(1, value)
            if min and value < min then
                value = min
            end
            if max and value > max then
                value = max
            end
            Config()[name] = value
        end
    end
end

local function Clamped(name, min, max, apply)
    getters[name] = function()
        return Config()[name]
    end
    setters[name] = function(value)
        value = ffichecks.checknumber(1, value)
        if value < min then
            value = min
        end
        if value > max then
            value = max
        end
        if apply then
            apply(value)
        else
            Config()[name] = value
        end
    end
end

local function Unsigned(name, min, max)
    Integer(name, true, min, max)
end

getters.Language = function()
    local result = ffi.string(repentogon.L_Options_GetLanguage()) return result
end
setters.Language = function()
    error("'Language' is read-only", 0)
end

Integer("JacobEsauControls", true, 0, 1)
CheckedBool("DebugConsoleEnabled", true)
CheckedBool("SaveCommandHistory", true)
CheckedBool("FadedConsoleDisplay", true)
Unsigned("ConsoleFont", 0, 2)
Unsigned("MaxRenderScale", 1, 99)
Unsigned("MaxScale", 1, 99)
Integer("AnnouncerVoiceMode", true, 0, 2)
CheckedBool("MouseControl", true)
CheckedBool("PauseOnFocusLost", true)
CheckedBool("BulletVisibility", true)
CheckedBool("ChargeBars", true)
CheckedBool("RumbleEnabled", true)
CheckedBool("FoundHUD", true)
Integer("ExtraHUDStyle", true, 0, 2)
Integer("CameraStyle", true, 1, 2)
Integer("DisplayPopups", true, 0, 2)
Clamped("Gamma", 0.5, 1.5)
CheckedBool("Filter", true)

getters.VSync = function()
    return Config().VSync
end
setters.VSync = function(value)
    repentogon.L_Options_SetVSync(not not value)
end

getters.UseBorderlessFullscreen = function()
    return repentogon.L_Options_GetBorderlessFullscreen()
end
setters.UseBorderlessFullscreen = function(value)
    repentogon.L_Options_SetBorderlessFullscreen(ffichecks.checkboolean(1, value))
end

getters.Fullscreen = function()
    return Config().Fullscreen
end
setters.Fullscreen = function(value)
    repentogon.L_Options_SetFullscreen(not not value)
end

Clamped("HUDOffset", 0, 1)
Clamped("MapOpacity", 0, 1)
Clamped("MusicVolume", 0, 1, function(value)
    repentogon.L_Options_SetMusicVolume(value)
end)

getters.SFXVolume = function()
    return Config().SFXVolume
end
setters.SFXVolume = function(value)
    value = ffichecks.checknumber(1, value)
    if value < 0 then
        value = 0
    end
    if value > 1 then
        value = 1
    end

    Config().SFXVolume = math.floor(value * 10 + 0.5) / 10
    repentogon.L_Options_ClearSFXVolumeModifier()
end

Integer("OnlineHUD")
CheckedBool("StreamerMode")
CheckedBool("OnlineChatEnabled")
Integer("OnlinePlayerVolume")
Integer("OnlinePlayerOpacity")
Integer("OnlineColorSet")
Integer("OnlineInputDelay")
Number("Exposure", true)
Number("Brightness", true)
Number("Contrast", true)
CheckedBool("BossHPOnBottom", true)
Integer("TouchMode", true)
CheckedBool("AimLockEnabled", true)
CheckedBool("AscentVoiceOver", true)
CheckedBool("OnlineChatFilterEnabled")
Integer("WindowWidth", true)
Integer("WindowHeight", true)
Integer("WindowPosX", true, 8, 65535)
Integer("WindowPosY", true, 8, 65535)

local function RepentogonOption(name, index, writable)
    getters[name] = function()
        local result = repentogon.L_Options_GetRepentogonOption(index) return result
    end
    if writable then
        setters[name] = function(value)
            repentogon.L_Options_SetRepentogonOption(index, ffichecks.checkboolean(1, value))
        end
    end
end

RepentogonOption("BetterVoidGeneration", 0, true)
RepentogonOption("HushPanicStateFix", 1, true)
RepentogonOption("StatHUDPlanetarium", 2, true)
RepentogonOption("QuickRoomClear", 3, true)
RepentogonOption("PreventModUpdates", 4, false)

--Vanilla Features Toggles
RepentogonOption("AbyssRework", 5, false)
RepentogonOption("MegaBeanRework", 6, false)
RepentogonOption("LilPortalRework", 7, false)
RepentogonOption("TammysHeadQuickUse", 8, false)
RepentogonOption("LemonMishapPuddle", 9, false)
RepentogonOption("MilkRework", 10, false)
RepentogonOption("TaintedLazarusFlipCharge", 11, false)
RepentogonOption("PortableSlotSlotMachineReward", 12, false)
RepentogonOption("VoidCharge", 13, false)
RepentogonOption("EpiphoraSmoothTears", 14, false)
RepentogonOption("GodsFleshRework", 15, false)
RepentogonOption("HushyRadialShots", 16, false)
RepentogonOption("ItHurtsBloodCreep", 17, false)
RepentogonOption("EvilCharmHazardImmunity", 18, false)
RepentogonOption("LingerBeanCloudRework", 19, false)
RepentogonOption("JupiterHeal", 20, false)
RepentogonOption("ButterBeanRecharge", 21, false)
RepentogonOption("TheBeanRecharge", 22, false)
RepentogonOption("KidneyBeanRecharge", 23, false)
RepentogonOption("DeadBirdRoomPersistence", 24, false)
RepentogonOption("DataminerGlitchedReroll", 25, false)
RepentogonOption("MarkPactEvilItems", 26, false)
RepentogonOption("ItemQualityChanges", 27, false)
RepentogonOption("ItemTagChanges", 28, false)
RepentogonOption("DeliriousBossRework", 29, false)
RepentogonOption("MotherVoidPortal", 30, false)
RepentogonOption("CardReadingShopPortal", 31, false)
RepentogonOption("RestockMachineSingleRestock", 32, false)
RepentogonOption("EdensBlessingItemCap", 33, false)
RepentogonOption("BerkanoAbyssLocusts", 34, false)
RepentogonOption("CodWormHiding", 35, false)
RepentogonOption("KinetiOnScreen", 36, false)
RepentogonOption("BloodCultistOnScreen", 37, false)
RepentogonOption("MegaFattyRedPukeHeight", 38, false)
RepentogonOption("SirenCharmHeartIncubus", 39, false)
RepentogonOption("AmnesiaHorsePillUnidentify", 40, false)
RepentogonOption("SharpPlugBleedingHearts", 41, false)
RepentogonOption("WheelOfFortuneCraneGame", 42, false)
RepentogonOption("PunchingBagBlockShots", 43, false)
RepentogonOption("TaintedLostPoolNoHourglassShadows", 44, false)
RepentogonOption("MeatCleaverAngelKeyPiece", 45, false)
RepentogonOption("MarsDashRework", 46, false)
RepentogonOption("JarOfWispsRework", 47, false)
RepentogonOption("GlitchedCrownPauseCycle", 48, false)
RepentogonOption("StarOfBethlehemHallowedGroundBoost", 49, false)
RepentogonOption("BeanWispsExpire", 50, false)
RepentogonOption("EnemySpawnIndicators", 51, false)
RepentogonOption("GoldenKeyBombBeggarPayment", 52, false)
RepentogonOption("BossThematicDrops", 53, false)
RepentogonOption("LudovicoShotSpeed", 54, false)
RepentogonOption("GreedShopD20Rarity", 55, false)
RepentogonOption("ProtectedStartingItems", 56, false)
RepentogonOption("ClickerStartingItems", 57, false)
RepentogonOption("NewSoundEffects", 58, false)

local OptionsT = {
    __propget = getters,
    __propset = setters,
}
OptionsT.__index = function(_, key)
    local getter = OptionsT.__propget[key]
    if getter then
        return getter()
    end
end
OptionsT.__newindex = function(_, key, value)
    local setter = OptionsT.__propset[key]
    if setter then
        setter(value)
        return
    end
    error(string.format("no writable variable '%s'", tostring(key)), 0)
end

Options = setmetatable(OptionsT, OptionsT)
