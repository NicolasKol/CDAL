-- God Mode & Sandbox (BSX Lua API 8 showcase mod)
-- Clean single-panel cheats without overlapping Combat Overhaul Kit or Player Toolkit.

local S = "GodModeSandbox"
local INF_ITEMS_LABELS = { "Off (Vanilla)", "Keep Minimum 1", "Never Consume" }

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

local cfg = {
    god_mode            = config.bool(S, "GodMode", false),
    infinite_stamina    = config.bool(S, "InfiniteStamina", false),
    infinite_mp         = config.bool(S, "InfiniteMP", false),
    no_fall_damage      = config.bool(S, "NoFallDamage", false),
    unbreakable_gear    = config.bool(S, "UnbreakableGear", false),
    infinite_ammo       = config.bool(S, "InfiniteAmmo", false),
    infinite_items      = math.max(0, math.min(2, math.floor(config.int(S, "InfiniteItems", 0)))),
    no_timewrap_cd      = config.bool(S, "NoTimeWrapCooldown", false),
    free_fly            = config.bool(S, "FreeFly", false),
    fly_speed           = clamp(config.float(S, "FlySpeed", 25.0), 5.0, 150.0),
    move_speed          = clamp(config.float(S, "MoveSpeed", 1.0), 0.5, 4.0),
    jump_scale          = clamp(config.float(S, "JumpScale", 1.0), 0.5, 4.0),
    flight_freedom      = config.bool(S, "FlightFreedom", false),
    stealth             = config.bool(S, "Stealth", false),
    no_wanted           = config.bool(S, "NoWanted", false),
    craft_cost_scale    = clamp(config.float(S, "CraftCostScale", 1.0), 0.0, 1.0),
    shop_price_scale    = clamp(config.float(S, "ShopPriceScale", 1.0), 0.0, 2.0),
    skill_xp_mult       = clamp(config.float(S, "SkillXpMultiplier", 1.0), 0.5, 20.0),
    fly_hotkey          = config.string(S, "FlyHotkey", "f7"),
}

local cfg_dirty = false
local world_ready = false
local syncing_ui = false
local hotkey_handle = nil

local panel = bsx.ui.panel("God Mode & Sandbox")
local status_lbl = nil
local w = {}

local function flush_settings()
    if not cfg_dirty then return end
    cfg_dirty = false
    if config and config.save then
        pcall(config.save)
    end
end

local function set_cfg(key, val, immediate)
    if not (config and config.set) then return end
    config.set(S, key, val)
    if immediate then
        cfg_dirty = false
        if config.save then pcall(config.save) end
    else
        cfg_dirty = true
    end
end

local function toast_msg(msg, level)
    if bsx.ui and bsx.ui.toast then
        pcall(bsx.ui.toast, msg, { level = level or "info", duration_ms = 2400 })
    end
end

local function safe_call(fn, ...)
    if type(fn) ~= "function" then return false end
    local ok, res = pcall(fn, ...)
    return ok and res ~= false
end

local function update_status(override_msg)
    if not status_lbl then return end
    if override_msg and override_msg ~= "" then
        panel:set_text(status_lbl, override_msg)
        return
    end
    local active = {}
    if cfg.god_mode then active[#active + 1] = "GodMode" end
    if cfg.infinite_stamina then active[#active + 1] = "InfStam" end
    if cfg.infinite_mp then active[#active + 1] = "InfMP" end
    if cfg.free_fly then active[#active + 1] = "FreeFly" end
    if cfg.no_fall_damage then active[#active + 1] = "NoFall" end
    if cfg.unbreakable_gear then active[#active + 1] = "Unbreakable" end
    if cfg.infinite_ammo then active[#active + 1] = "InfAmmo" end
    if cfg.infinite_items > 0 then active[#active + 1] = "InfItems" end
    if cfg.stealth then active[#active + 1] = "Stealth" end
    if #active == 0 then
        panel:set_text(status_lbl, world_ready and "Status: Vanilla (all toggles off)" or "Status: Waiting for world_ready...")
    else
        panel:set_text(status_lbl, "Active: " .. table.concat(active, ", "))
    end
end

local function apply_setting(tbl_name, fn_name, val, skip_if_vanilla, is_vanilla)
    if skip_if_vanilla and is_vanilla then return end
    local tbl = game and game[tbl_name]
    local fn = tbl and tbl[fn_name]
    if fn then safe_call(fn, val) end
end

local function apply_non_default()
    if not world_ready then return end
    apply_setting("gameplay", "set_damage_taken", 0.0, true, not cfg.god_mode)
    apply_setting("gameplay", "set_stamina_cost_scale", 0.0, true, not cfg.infinite_stamina)
    apply_setting("gameplay", "set_mp_cost_scale", 0.0, true, not cfg.infinite_mp)
    apply_setting("gameplay", "set_no_fall_damage", true, true, not cfg.no_fall_damage)
    apply_setting("gameplay", "set_durability_wear", 0.0, true, not cfg.unbreakable_gear)
    apply_setting("gameplay", "set_ammo_saving", true, true, not cfg.infinite_ammo)
    apply_setting("gameplay", "set_infinite_items", cfg.infinite_items, true, cfg.infinite_items == 0)
    apply_setting("gameplay", "set_no_timewrap_cooldown", true, true, not cfg.no_timewrap_cd)
    apply_setting("gameplay", "set_flight_freedom", true, true, not cfg.flight_freedom)
    apply_setting("gameplay", "set_stealth", true, true, not cfg.stealth)
    apply_setting("gameplay", "set_no_wanted", true, true, not cfg.no_wanted)
    apply_setting("gameplay", "set_craft_cost_scale", cfg.craft_cost_scale, true, math.abs(cfg.craft_cost_scale - 1.0) <= 1e-3)
    apply_setting("gameplay", "set_shop_price_scale", cfg.shop_price_scale, true, math.abs(cfg.shop_price_scale - 1.0) <= 1e-3)
    apply_setting("gameplay", "set_skill_xp_multiplier", cfg.skill_xp_mult, true, math.abs(cfg.skill_xp_mult - 1.0) <= 1e-3)
    apply_setting("movement", "set_free_fly", true, true, not cfg.free_fly)
    apply_setting("movement", "set_fly_speed", cfg.fly_speed, true, math.abs(cfg.fly_speed - 25.0) <= 1e-3)
    apply_setting("movement", "set_speed", cfg.move_speed, true, math.abs(cfg.move_speed - 1.0) <= 1e-3)
    apply_setting("movement", "set_jump_scale", cfg.jump_scale, true, math.abs(cfg.jump_scale - 1.0) <= 1e-3)
    update_status()
end

local function restore_vanilla()
    if game.gameplay then
        safe_call(game.gameplay.set_damage_taken, 1.0)
        safe_call(game.gameplay.set_stamina_cost_scale, 1.0)
        safe_call(game.gameplay.set_mp_cost_scale, 1.0)
        safe_call(game.gameplay.set_no_fall_damage, false)
        safe_call(game.gameplay.set_durability_wear, 1.0)
        safe_call(game.gameplay.set_ammo_saving, false)
        safe_call(game.gameplay.set_infinite_items, 0)
        safe_call(game.gameplay.set_no_timewrap_cooldown, false)
        safe_call(game.gameplay.set_flight_freedom, false)
        safe_call(game.gameplay.set_stealth, false)
        safe_call(game.gameplay.set_no_wanted, false)
        safe_call(game.gameplay.set_craft_cost_scale, 1.0)
        safe_call(game.gameplay.set_shop_price_scale, 1.0)
        safe_call(game.gameplay.set_skill_xp_multiplier, 1.0)
    end
    if game.movement then
        safe_call(game.movement.set_free_fly, false)
        safe_call(game.movement.set_fly_speed, 25.0)
        safe_call(game.movement.set_speed, 1.0)
        safe_call(game.movement.set_jump_scale, 1.0)
    end
end

local function sync_ui()
    syncing_ui = true
    if w.god_mode then panel:set_value(w.god_mode, cfg.god_mode) end
    if w.infinite_stamina then panel:set_value(w.infinite_stamina, cfg.infinite_stamina) end
    if w.infinite_mp then panel:set_value(w.infinite_mp, cfg.infinite_mp) end
    if w.no_fall_damage then panel:set_value(w.no_fall_damage, cfg.no_fall_damage) end
    if w.unbreakable_gear then panel:set_value(w.unbreakable_gear, cfg.unbreakable_gear) end
    if w.infinite_ammo then panel:set_value(w.infinite_ammo, cfg.infinite_ammo) end
    if w.infinite_items then panel:set_items(w.infinite_items, INF_ITEMS_LABELS, cfg.infinite_items + 1) end
    if w.no_timewrap_cd then panel:set_value(w.no_timewrap_cd, cfg.no_timewrap_cd) end
    if w.free_fly then panel:set_value(w.free_fly, cfg.free_fly) end
    if w.fly_speed then panel:set_value(w.fly_speed, cfg.fly_speed) end
    if w.move_speed then panel:set_value(w.move_speed, cfg.move_speed) end
    if w.jump_scale then panel:set_value(w.jump_scale, cfg.jump_scale) end
    if w.flight_freedom then panel:set_value(w.flight_freedom, cfg.flight_freedom) end
    if w.stealth then panel:set_value(w.stealth, cfg.stealth) end
    if w.no_wanted then panel:set_value(w.no_wanted, cfg.no_wanted) end
    if w.craft_cost_scale then panel:set_value(w.craft_cost_scale, cfg.craft_cost_scale) end
    if w.shop_price_scale then panel:set_value(w.shop_price_scale, cfg.shop_price_scale) end
    if w.skill_xp_mult then panel:set_value(w.skill_xp_mult, cfg.skill_xp_mult) end
    syncing_ui = false
end

local function toggle_free_fly()
    cfg.free_fly = not cfg.free_fly
    if cfg.free_fly and not cfg.no_fall_damage then
        cfg.no_fall_damage = true
        set_cfg("NoFallDamage", true, false)
        apply_setting("gameplay", "set_no_fall_damage", true, false, false)
    end
    set_cfg("FreeFly", cfg.free_fly, true)
    apply_setting("movement", "set_free_fly", cfg.free_fly, false, false)
    sync_ui()
    update_status()
    toast_msg(cfg.free_fly and "Free Fly: ON" or "Free Fly: OFF", cfg.free_fly and "ok" or "info")
end

local function rebind_fly_hotkey(new_key, persist)
    local key = tostring(new_key or "")
    local prev = cfg.fly_hotkey
    if hotkey_handle then
        pcall(function() hotkey_handle:off() end)
        hotkey_handle = nil
    end
    if key == "" or key == "none" then
        cfg.fly_hotkey = ""
        if persist then set_cfg("FlyHotkey", "", true) end
        return true
    end
    if bsx.hotkey then
        local ok, h = pcall(bsx.hotkey, key, toggle_free_fly)
        if not ok then
            if prev ~= "" then
                local pok, ph = pcall(bsx.hotkey, prev, toggle_free_fly)
                if pok then hotkey_handle = ph end
            end
            if w.fly_hotkey then panel:set_value(w.fly_hotkey, prev) end
            toast_msg("Busy or invalid hotkey: " .. key, "warn")
            return false
        end
        hotkey_handle = h
    end
    cfg.fly_hotkey = key
    if persist then set_cfg("FlyHotkey", key, true) end
    return true
end

status_lbl = panel:text("Status: Initializing...")
panel:text("Toggle cheats cleanly here without overlapping other mods.")

panel:separator()
panel:text("Survival & Cheats")
w.god_mode = panel:checkbox("God Mode (No Damage Taken)", cfg.god_mode, function(v)
    if syncing_ui then return end
    cfg.god_mode = (v == true)
    set_cfg("GodMode", cfg.god_mode, true)
    apply_setting("gameplay", "set_damage_taken", cfg.god_mode and 0.0 or 1.0, false, false)
    update_status()
end)
w.infinite_stamina = panel:checkbox("Infinite Stamina (No Drain)", cfg.infinite_stamina, function(v)
    if syncing_ui then return end
    cfg.infinite_stamina = (v == true)
    set_cfg("InfiniteStamina", cfg.infinite_stamina, true)
    apply_setting("gameplay", "set_stamina_cost_scale", cfg.infinite_stamina and 0.0 or 1.0, false, false)
    update_status()
end)
w.infinite_mp = panel:checkbox("Infinite MP / Resource", cfg.infinite_mp, function(v)
    if syncing_ui then return end
    cfg.infinite_mp = (v == true)
    set_cfg("InfiniteMP", cfg.infinite_mp, true)
    apply_setting("gameplay", "set_mp_cost_scale", cfg.infinite_mp and 0.0 or 1.0, false, false)
    update_status()
end)
w.no_fall_damage = panel:checkbox("No Fall Damage", cfg.no_fall_damage, function(v)
    if syncing_ui then return end
    cfg.no_fall_damage = (v == true)
    set_cfg("NoFallDamage", cfg.no_fall_damage, true)
    apply_setting("gameplay", "set_no_fall_damage", cfg.no_fall_damage, false, false)
    update_status()
end)
w.unbreakable_gear = panel:checkbox("Unbreakable Gear (No Durability Loss)", cfg.unbreakable_gear, function(v)
    if syncing_ui then return end
    cfg.unbreakable_gear = (v == true)
    set_cfg("UnbreakableGear", cfg.unbreakable_gear, true)
    apply_setting("gameplay", "set_durability_wear", cfg.unbreakable_gear and 0.0 or 1.0, false, false)
    update_status()
end)
w.infinite_ammo = panel:checkbox("Infinite Ammo", cfg.infinite_ammo, function(v)
    if syncing_ui then return end
    cfg.infinite_ammo = (v == true)
    set_cfg("InfiniteAmmo", cfg.infinite_ammo, true)
    apply_setting("gameplay", "set_ammo_saving", cfg.infinite_ammo, false, false)
    update_status()
end)
w.infinite_items = panel:combo("Infinite Consumables", INF_ITEMS_LABELS, cfg.infinite_items + 1, function(idx)
    if syncing_ui then return end
    cfg.infinite_items = math.max(0, math.min(2, math.floor(idx - 1)))
    set_cfg("InfiniteItems", cfg.infinite_items, true)
    apply_setting("gameplay", "set_infinite_items", cfg.infinite_items, false, false)
    update_status()
end)
w.no_timewrap_cd = panel:checkbox("No Time-Wrap Cooldown", cfg.no_timewrap_cd, function(v)
    if syncing_ui then return end
    cfg.no_timewrap_cd = (v == true)
    set_cfg("NoTimeWrapCooldown", cfg.no_timewrap_cd, true)
    apply_setting("gameplay", "set_no_timewrap_cooldown", cfg.no_timewrap_cd, false, false)
    update_status()
end)

panel:separator()
panel:text("Movement & Free Fly")
w.free_fly = panel:checkbox("Free Fly (WASD/Space/Ctrl/Shift)", cfg.free_fly, function(v)
    if syncing_ui then return end
    cfg.free_fly = (v == true)
    if cfg.free_fly and not cfg.no_fall_damage then
        cfg.no_fall_damage = true
        set_cfg("NoFallDamage", true, false)
        apply_setting("gameplay", "set_no_fall_damage", true, false, false)
        sync_ui()
    end
    set_cfg("FreeFly", cfg.free_fly, true)
    apply_setting("movement", "set_free_fly", cfg.free_fly, false, false)
    update_status()
end)
w.fly_hotkey = panel:hotkey("Free Fly Hotkey", cfg.fly_hotkey, function(new_key)
    rebind_fly_hotkey(new_key, true)
end)
w.fly_speed = panel:slider("Free Fly Speed", 5.0, 150.0, cfg.fly_speed, function(v)
    if syncing_ui then return end
    cfg.fly_speed = math.floor(clamp(v, 5.0, 150.0) + 0.5)
    set_cfg("FlySpeed", cfg.fly_speed, false)
    apply_setting("movement", "set_fly_speed", cfg.fly_speed, false, false)
end)
w.move_speed = panel:slider("Movement Speed Scale", 0.5, 4.0, cfg.move_speed, function(v)
    if syncing_ui then return end
    cfg.move_speed = math.floor(clamp(v, 0.5, 4.0) * 10 + 0.5) / 10
    set_cfg("MoveSpeed", cfg.move_speed, false)
    apply_setting("movement", "set_speed", cfg.move_speed, false, false)
end)
w.jump_scale = panel:slider("Jump Height Scale", 0.5, 4.0, cfg.jump_scale, function(v)
    if syncing_ui then return end
    cfg.jump_scale = math.floor(clamp(v, 0.5, 4.0) * 10 + 0.5) / 10
    set_cfg("JumpScale", cfg.jump_scale, false)
    apply_setting("movement", "set_jump_scale", cfg.jump_scale, false, false)
end)
w.flight_freedom = panel:checkbox("Mount Flight Freedom (No-Fly Override)", cfg.flight_freedom, function(v)
    if syncing_ui then return end
    cfg.flight_freedom = (v == true)
    set_cfg("FlightFreedom", cfg.flight_freedom, true)
    apply_setting("gameplay", "set_flight_freedom", cfg.flight_freedom, false, false)
    update_status()
end)

panel:separator()
panel:text("Stealth, Crime & Sandbox Multipliers")
w.stealth = panel:checkbox("Stealth (Hide from Enemies)", cfg.stealth, function(v)
    if syncing_ui then return end
    cfg.stealth = (v == true)
    set_cfg("Stealth", cfg.stealth, true)
    apply_setting("gameplay", "set_stealth", cfg.stealth, false, false)
    update_status()
end)
w.no_wanted = panel:checkbox("No Wanted / Crime Bounty", cfg.no_wanted, function(v)
    if syncing_ui then return end
    cfg.no_wanted = (v == true)
    set_cfg("NoWanted", cfg.no_wanted, true)
    apply_setting("gameplay", "set_no_wanted", cfg.no_wanted, false, false)
    update_status()
end)
w.craft_cost_scale = panel:slider("Crafting Cost Scale (0 = Free)", 0.0, 1.0, cfg.craft_cost_scale, function(v)
    if syncing_ui then return end
    cfg.craft_cost_scale = math.floor(clamp(v, 0.0, 1.0) * 20 + 0.5) / 20
    set_cfg("CraftCostScale", cfg.craft_cost_scale, false)
    apply_setting("gameplay", "set_craft_cost_scale", cfg.craft_cost_scale, false, false)
end)
w.shop_price_scale = panel:slider("Shop Price Scale (0 = Free)", 0.0, 2.0, cfg.shop_price_scale, function(v)
    if syncing_ui then return end
    cfg.shop_price_scale = math.floor(clamp(v, 0.0, 2.0) * 20 + 0.5) / 20
    set_cfg("ShopPriceScale", cfg.shop_price_scale, false)
    apply_setting("gameplay", "set_shop_price_scale", cfg.shop_price_scale, false, false)
end)
w.skill_xp_mult = panel:slider("Skill XP Multiplier", 0.5, 20.0, cfg.skill_xp_mult, function(v)
    if syncing_ui then return end
    cfg.skill_xp_mult = math.floor(clamp(v, 0.5, 20.0) * 10 + 0.5) / 10
    set_cfg("SkillXpMultiplier", cfg.skill_xp_mult, false)
    apply_setting("gameplay", "set_skill_xp_multiplier", cfg.skill_xp_mult, false, false)
end)

panel:separator()
panel:button("Reset All to Vanilla", function()
    cfg.god_mode = false
    cfg.infinite_stamina = false
    cfg.infinite_mp = false
    cfg.no_fall_damage = false
    cfg.unbreakable_gear = false
    cfg.infinite_ammo = false
    cfg.infinite_items = 0
    cfg.no_timewrap_cd = false
    cfg.free_fly = false
    cfg.fly_speed = 25.0
    cfg.move_speed = 1.0
    cfg.jump_scale = 1.0
    cfg.flight_freedom = false
    cfg.stealth = false
    cfg.no_wanted = false
    cfg.craft_cost_scale = 1.0
    cfg.shop_price_scale = 1.0
    cfg.skill_xp_mult = 1.0

    set_cfg("GodMode", false, false)
    set_cfg("InfiniteStamina", false, false)
    set_cfg("InfiniteMP", false, false)
    set_cfg("NoFallDamage", false, false)
    set_cfg("UnbreakableGear", false, false)
    set_cfg("InfiniteAmmo", false, false)
    set_cfg("InfiniteItems", 0, false)
    set_cfg("NoTimeWrapCooldown", false, false)
    set_cfg("FreeFly", false, false)
    set_cfg("FlySpeed", 25.0, false)
    set_cfg("MoveSpeed", 1.0, false)
    set_cfg("JumpScale", 1.0, false)
    set_cfg("FlightFreedom", false, false)
    set_cfg("Stealth", false, false)
    set_cfg("NoWanted", false, false)
    set_cfg("CraftCostScale", 1.0, false)
    set_cfg("ShopPriceScale", 1.0, false)
    set_cfg("SkillXpMultiplier", 1.0, true)

    sync_ui()
    restore_vanilla()
    update_status("Status: Reset to vanilla")
    toast_msg("God Mode & Sandbox: Reset to vanilla", "info")
end)

bsx.every(350, flush_settings)

bsx.on("world_ready", function()
    world_ready = true
    apply_non_default()
end)

function on_unload()
    flush_settings()
    if hotkey_handle then
        pcall(function() hotkey_handle:off() end)
        hotkey_handle = nil
    end
end

rebind_fly_hotkey(cfg.fly_hotkey, false)
local ps = game.player_state and game.player_state() or nil
if ps and ps.world_ready then
    world_ready = true
    apply_non_default()
else
    update_status()
end
bsx.log("GODMODE_SANDBOX_READY")
