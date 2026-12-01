-- Gameplay Tweaks (Lua API 4):
-- Safe host-owned gameplay modifiers (instant interact, unbreakable gear, gather
-- multiplier, auto breath) and paginated Bag Manager / Diff snapshots.

local panel = bsx.ui.panel("Gameplay Tweaks")
local panel2 = bsx.ui.panel("Combat & Exploration")
local panel3 = bsx.ui.panel("Movement & World")

local PAGE_SIZE = 8
local SNAPSHOT_KEY = "bag_snapshot"
local BREATH_KEYWORDS = { "breath", "oxygen", "o2", "lung" }
local INF_ITEMS_LABELS = { "Off", "Keep > 1", "Never Consume" }

local world_ready = false
local logged_panel = false
local logged_ready = false
local initial_applied = false

local instant_interact = config.bool("GameplayTweaks", "InstantInteract", false)
local unbreakable_gear = config.bool("GameplayTweaks", "UnbreakableGear", false)
local gather_mult = math.max(1, math.min(10, math.floor(config.int("GameplayTweaks", "GatherMultiplier", 1))))
local damage_dealt = math.max(0.1, math.min(20.0, config.float("GameplayTweaks", "DamageDealt", 1.0)))
local damage_taken = math.max(0.0, math.min(5.0, config.float("GameplayTweaks", "DamageTaken", 1.0)))
local god_mode = config.bool("GameplayTweaks", "GodMode", false) or (damage_taken == 0.0)
local keep_breath = config.bool("GameplayTweaks", "AutoBreath", false)
local mini_hud = config.bool("GameplayTweaks", "MiniHud", false)
local skill_xp_mult = math.max(0.0, math.min(100.0, config.float("GameplayTweaks", "SkillXpMultiplier", 1.0)))
local inf_stamina = config.bool("GameplayTweaks", "InfiniteStamina", false)
local inf_mp = config.bool("GameplayTweaks", "InfiniteMp", false)
local ammo_saving = config.bool("GameplayTweaks", "AmmoSaving", false)
local inf_items_mode = math.max(0, math.min(2, math.floor(config.int("GameplayTweaks", "InfiniteItemsMode", 0))))
local parry_scale = math.max(0.5, math.min(5.0, config.float("GameplayTweaks", "ParryWindowScale", 1.0)))
local flight_freedom = config.bool("GameplayTweaks", "FlightFreedom", false)
local no_timewrap_cd = config.bool("GameplayTweaks", "NoTimeWrapCooldown", false)
local menu_pause = config.bool("GameplayTweaks", "MenuPause", false)
local fov_override = config.bool("GameplayTweaks", "CameraFovOverride", false)
local fov_deg = math.max(30.0, math.min(140.0, config.float("GameplayTweaks", "CameraFovDeg", 70.0)))
local craft_cost_scale = math.max(0.0, math.min(1.0, config.float("GameplayTweaks", "CraftCostScale", 1.0)))
local map_zoom_scale = math.max(0.2, math.min(4.0, config.float("GameplayTweaks", "MapZoomScale", 1.0)))
local mw = {
    free_fly = config.bool("GameplayTweaks", "FreeFly", false),
    free_fly_hotkey = config.string("GameplayTweaks", "FreeFlyHotkey", "f7"),
    free_fly_handle = nil,
    fly_speed = math.max(5.0, math.min(200.0, config.float("GameplayTweaks", "FlySpeed", 25.0))),
    move_speed = math.max(0.1, math.min(10.0, config.float("GameplayTweaks", "MoveSpeed", 1.0))),
    jump_scale = math.max(0.1, math.min(5.0, config.float("GameplayTweaks", "JumpScale", 1.0))),
    game_speed_override = config.bool("GameplayTweaks", "GameSpeedOverride", false),
    game_speed_val = math.max(0.05, math.min(5.0, config.float("GameplayTweaks", "GameSpeed", 1.0))),
    stealth_mode = config.bool("GameplayTweaks", "Stealth", false),
    no_wanted_mode = config.bool("GameplayTweaks", "NoWanted", false),
    shop_price_mult = math.max(0.0, math.min(5.0, config.float("GameplayTweaks", "ShopPriceScale", 1.0))),
    profile_names = { "Default", "Combat", "Exploration", "Custom 1", "Custom 2" },
    profile_slugs = { "default", "combat", "exploration", "custom_1", "custom_2" },
    profile_idx = 1,
}

local hud_panel = nil
local hud_line1_id = nil
local hud_line2_id = nil

local breath_scan_cursor = 0
local breath_scan_done = false
local breath_stat_id = nil
local breath_stat_name = nil
local breath_fallback_id = nil
local breath_fallback_name = nil
local breath_warned = false

local bag_all = {}
local bag_labels = { "(press Load Bag)" }
local bag_page_items = {}
local bag_page = 1
local bag_idx = 1

local status_id = panel:text("Waiting for world_ready...")
local readout_id = panel:text("Gameplay: hold=native | wear=100% | gather=1x")
local status2_id = panel2:text("Combat & Exploration: waiting for world_ready...")
mw.status_id = panel3:text("Movement & World: waiting for world_ready...")

local skill_xp_slider_id
local inf_stam_cb_id
local inf_mp_cb_id
local ammo_cb_id
local inf_items_combo_id
local parry_slider_id
local flight_cb_id
local timewrap_cb_id
local menu_pause_cb_id
local fov_slider_id
local craft_cost_slider_id
local map_zoom_slider_id

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

local function clamp_text(text)
    local s = tostring(text or "")
    if #s > 127 then
        return string.sub(s, 1, 124) .. "..."
    end
    return s
end

local function item_label(row)
    local disp = game.item_display_name(row)
    if disp and disp ~= "" then return disp end
    return game.item_name(row) or ("Row " .. tostring(row))
end

local function update_readout()
    local hold = game.gameplay and game.gameplay.interact_hold and game.gameplay.interact_hold() or nil
    local wear = game.gameplay and game.gameplay.durability_wear and game.gameplay.durability_wear() or 1.0
    local gather = game.gameplay and game.gameplay.gather_multiplier and game.gameplay.gather_multiplier() or 1
    local dealt = game.gameplay and game.gameplay.damage_dealt and game.gameplay.damage_dealt() or 1.0
    local taken = game.gameplay and game.gameplay.damage_taken and game.gameplay.damage_taken() or 1.0
    local hold_str = hold ~= nil and string.format("%.2fs", hold) or "native"
    local wear_pct = math.floor(wear * 100 + 0.5)
    local taken_str = taken == 0.0 and "GOD" or string.format("%.1fx", taken)
    local breath_str = ""
    if breath_stat_id ~= nil then
        local actor = world_ready and game.player() or nil
        local st = actor and game.stats.read(actor, breath_stat_id) or nil
        if st and st.current and st.max then
            breath_str = string.format(" | O2=%d/%d", st.current, st.max)
        else
            breath_str = string.format(" | O2=%s[%d]", tostring(breath_stat_name or "id"), breath_stat_id)
        end
    end
    local summary = clamp_text(string.format(
        "dmg=%.1fx/%s | gather=%dx | wear=%d%% | hold=%s%s", dealt, taken_str, gather, wear_pct, hold_str, breath_str))
    panel:set_text(readout_id, summary)
    if hud_panel and hud_panel:active() then
        local fov_val = game.camera and game.camera.fov and game.camera.fov() or nil
        local fov_tag = fov_val and string.format("FOV %.0f", fov_val) or "FOV native"
        local combat_line = clamp_text(string.format(
            "Dmg %.1fx/%s | Parry %.1fx | %s", dealt, god_mode and "GOD" or string.format("%.1fx", taken), parry_scale, fov_tag))
        local misc_line = clamp_text(string.format(
            "Gather %dx | Wear %d%%%s%s%s%s",
            gather, wear_pct,
            mw.free_fly and " | FreeFly" or "",
            mw.stealth_mode and " | Stealth" or "",
            mw.no_wanted_mode and " | NoCrime" or "",
            keep_breath and " | O2 ON" or ""))
        hud_panel:set_text(hud_line1_id, combat_line)
        hud_panel:set_text(hud_line2_id, misc_line)
    end
end

local instant_cb_id
local unbreakable_cb_id
local breath_cb_id
local hud_cb_id
local god_cb_id
local gather_slider_id
local dealt_slider_id
local taken_slider_id

local function apply_mini_hud(enabled)
    mini_hud = enabled == true
    if mini_hud then
        if (not hud_panel or not hud_panel:active()) and bsx.ui and bsx.ui.hud then
            hud_panel = bsx.ui.hud("Gameplay HUD", { alpha = 0.65, x = 24, y = 24 })
            hud_line1_id = hud_panel:text("Combat: 1.0x / 1.0x")
            hud_line2_id = hud_panel:text("Gather 1x | Wear 100%")
        end
        update_readout()
        panel:set_text(status_id, "Mini HUD: ON (always visible when overlay closed)")
    else
        if hud_panel then
            pcall(function() hud_panel:remove() end)
            hud_panel = nil
            hud_line1_id = nil
            hud_line2_id = nil
        end
        panel:set_text(status_id, "Mini HUD: OFF")
    end
end

local function apply_interact(enabled)
    instant_interact = enabled == true
    if not world_ready then
        panel:set_text(status_id, "Waiting for world_ready before applying Instant Interact")
        return false
    end
    if not (game.gameplay and game.gameplay.set_interact_hold) then
        panel:set_text(status_id, "Instant Interact blocked: approval or ServerCommands required")
        bsx.log("gameplay_tweaks: Instant Interact blocked: set_interact_hold unavailable")
        return false
    end
    local ok, why = game.gameplay.set_interact_hold(instant_interact and 0.0 or nil)
    if ok then
        panel:set_text(status_id, instant_interact and "Instant Interact: ON (0.0s hold)" or "Instant Interact: OFF (native)")
        bsx.log("gameplay_tweaks: Instant Interact=" .. tostring(instant_interact))
        update_readout()
        return true
    end
    local msg = "Instant Interact blocked: " .. tostring(why)
    panel:set_text(status_id, clamp_text(msg))
    bsx.log("gameplay_tweaks: " .. msg)
    return false
end

local function apply_durability(enabled)
    unbreakable_gear = enabled == true
    if not world_ready then
        panel:set_text(status_id, "Waiting for world_ready before applying Unbreakable Gear")
        return false
    end
    if not (game.gameplay and game.gameplay.set_durability_wear) then
        panel:set_text(status_id, "Unbreakable Gear blocked: approval or ServerCommands required")
        bsx.log("gameplay_tweaks: Unbreakable Gear blocked: set_durability_wear unavailable")
        return false
    end
    local ok, why = game.gameplay.set_durability_wear(unbreakable_gear and 0.0 or 1.0)
    if ok then
        panel:set_text(status_id, unbreakable_gear and "Unbreakable Gear: ON (0% wear)" or "Unbreakable Gear: OFF (100% wear)")
        bsx.log("gameplay_tweaks: Unbreakable Gear=" .. tostring(unbreakable_gear))
        update_readout()
        return true
    end
    local msg = "Unbreakable Gear blocked: " .. tostring(why)
    panel:set_text(status_id, clamp_text(msg))
    bsx.log("gameplay_tweaks: " .. msg)
    return false
end

local function apply_gather(mult)
    gather_mult = math.floor(clamp(mult + 0.5, 1, 10))
    if not world_ready then
        panel:set_text(status_id, clamp_text("Gather Multiplier staged: " .. tostring(gather_mult) .. "x (waiting world)"))
        return false
    end
    if not (game.gameplay and game.gameplay.set_gather_multiplier) then
        panel:set_text(status_id, "Gather Multiplier blocked: approval or ServerCommands required")
        bsx.log("gameplay_tweaks: Gather Multiplier blocked: set_gather_multiplier unavailable")
        return false
    end
    local ok, why = game.gameplay.set_gather_multiplier(gather_mult)
    if ok then
        panel:set_text(status_id, clamp_text("Gather Multiplier: " .. tostring(gather_mult) .. "x"))
        bsx.log("gameplay_tweaks: Gather Multiplier=" .. tostring(gather_mult))
        update_readout()
        return true
    end
    local msg = "Gather Multiplier blocked: " .. tostring(why)
    panel:set_text(status_id, clamp_text(msg))
    bsx.log("gameplay_tweaks: " .. msg)
    return false
end

local function apply_damage_dealt(scale)
    damage_dealt = clamp(math.floor(scale * 10 + 0.5) / 10, 0.1, 20.0)
    if not world_ready then
        panel:set_text(status_id, clamp_text(string.format("Damage Dealt staged: %.1fx (waiting world)", damage_dealt)))
        return false
    end
    if not (game.gameplay and game.gameplay.set_damage_dealt) then
        panel:set_text(status_id, "Damage Dealt blocked: approval or ServerCommands required")
        bsx.log("gameplay_tweaks: Damage Dealt blocked: set_damage_dealt unavailable")
        return false
    end
    local ok, why = game.gameplay.set_damage_dealt(damage_dealt)
    if ok then
        panel:set_text(status_id, clamp_text(string.format("Damage Dealt: %.1fx", damage_dealt)))
        bsx.log(string.format("gameplay_tweaks: Damage Dealt=%.1fx", damage_dealt))
        update_readout()
        return true
    end
    local msg = "Damage Dealt blocked: " .. tostring(why)
    panel:set_text(status_id, clamp_text(msg))
    bsx.log("gameplay_tweaks: " .. msg)
    return false
end

local function apply_damage_taken(scale, from_god_toggle)
    damage_taken = clamp(math.floor(scale * 10 + 0.5) / 10, 0.0, 5.0)
    if not from_god_toggle then
        god_mode = (damage_taken == 0.0)
        if god_cb_id then panel:set_value(god_cb_id, god_mode) end
    end
    if not world_ready then
        panel:set_text(status_id, clamp_text(god_mode and "God Mode staged (waiting world)" or string.format("Damage Taken staged: %.1fx", damage_taken)))
        return false
    end
    if not (game.gameplay and game.gameplay.set_damage_taken) then
        panel:set_text(status_id, "Damage Taken blocked: approval or ServerCommands required")
        bsx.log("gameplay_tweaks: Damage Taken blocked: set_damage_taken unavailable")
        return false
    end
    local ok, why = game.gameplay.set_damage_taken(damage_taken)
    if ok then
        local label = damage_taken == 0.0 and "God Mode: ON (0.0x damage taken)" or string.format("Damage Taken: %.1fx", damage_taken)
        panel:set_text(status_id, clamp_text(label))
        bsx.log("gameplay_tweaks: " .. label)
        update_readout()
        return true
    end
    local msg = "Damage Taken blocked: " .. tostring(why)
    panel:set_text(status_id, clamp_text(msg))
    bsx.log("gameplay_tweaks: " .. msg)
    return false
end

local function apply_combat_setting(label, fn_name, val)
    if not world_ready then
        panel2:set_text(status2_id, clamp_text(label .. " staged (waiting world)"))
        return false
    end
    local fn = game.gameplay and game.gameplay[fn_name]
    if not fn then
        local msg = label .. " blocked: approval or ServerCommands required"
        panel2:set_text(status2_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
        return false
    end
    local ok, why = fn(val)
    if ok then
        local msg = label .. ": " .. tostring(val)
        panel2:set_text(status2_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
        update_readout()
        return true
    end
    local msg = label .. " blocked: " .. tostring(why)
    panel2:set_text(status2_id, clamp_text(msg))
    bsx.log("gameplay_tweaks: " .. msg)
    return false
end

local function apply_camera_fov(deg_or_nil)
    if not world_ready then
        panel2:set_text(status2_id, "Camera FOV staged (waiting world)")
        return false
    end
    if not (game.camera and game.camera.set_fov) then
        panel2:set_text(status2_id, "Camera FOV blocked: approval or ServerCommands required")
        return false
    end
    local ok, why = game.camera.set_fov(deg_or_nil)
    if ok then
        local msg = deg_or_nil and string.format("Camera FOV: %.0f deg", deg_or_nil) or "Camera FOV: native"
        panel2:set_text(status2_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
        update_readout()
        return true
    end
    local msg = "Camera FOV blocked: " .. tostring(why)
    panel2:set_text(status2_id, clamp_text(msg))
    bsx.log("gameplay_tweaks: " .. msg)
    return false
end

local function apply_map_zoom_scale(scale)
    if not world_ready then
        panel2:set_text(status2_id, "Map Zoom Scale staged (waiting world)")
        return false
    end
    if not (game.world and game.world.set_map_zoom_scale) then
        panel2:set_text(status2_id, "Map Zoom Scale blocked: approval or ServerCommands required")
        return false
    end
    local ok, why = game.world.set_map_zoom_scale(scale)
    if ok then
        local msg = string.format("Map Zoom Scale: %.2fx", scale)
        panel2:set_text(status2_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
        update_readout()
        return true
    end
    local msg = "Map Zoom Scale blocked: " .. tostring(why)
    panel2:set_text(status2_id, clamp_text(msg))
    bsx.log("gameplay_tweaks: " .. msg)
    return false
end

local function matches_breath_name(name)
    local lower = string.lower(tostring(name or ""))
    for i = 1, #BREATH_KEYWORDS do
        if string.find(lower, BREATH_KEYWORDS[i], 1, true) then
            return true
        end
    end
    return false
end

local function step_breath_discovery()
    if breath_stat_id ~= nil or breath_scan_done or not world_ready then return end
    local n27 = game.stat_name(27)
    if string.lower(tostring(n27 or "")) == "breath" then
        breath_stat_id = 27
        breath_stat_name = n27
        breath_scan_done = true
        bsx.log(string.format("gameplay_tweaks: discovered breath stat %s [id:%d]",
            tostring(breath_stat_name), breath_stat_id))
        update_readout()
        return
    end
    local batches = 0
    while breath_scan_cursor ~= nil and batches < 16 do
        local page, next_c = game.stats.list(8, breath_scan_cursor)
        if not page then
            breath_scan_done = true
            break
        end
        for i = 1, #page do
            local entry = page[i]
            local lower = string.lower(tostring(entry.name or ""))
            if lower == "breath" then
                breath_stat_id = entry.row
                breath_stat_name = entry.name
                breath_scan_done = true
                bsx.log(string.format("gameplay_tweaks: discovered breath stat %s [id:%d]",
                    tostring(breath_stat_name), breath_stat_id))
                update_readout()
                return
            elseif breath_fallback_id == nil and matches_breath_name(entry.name) then
                breath_fallback_id = entry.row
                breath_fallback_name = entry.name
            end
        end
        breath_scan_cursor = next_c
        batches = batches + 1
    end
    if breath_scan_cursor == nil or breath_scan_done then
        breath_scan_done = true
        if breath_fallback_id ~= nil then
            breath_stat_id = breath_fallback_id
            breath_stat_name = breath_fallback_name
            bsx.log(string.format("gameplay_tweaks: discovered breath stat %s [id:%d]",
                tostring(breath_stat_name), breath_stat_id))
            update_readout()
        elseif not breath_warned then
            breath_warned = true
            bsx.log("gameplay_tweaks: no Breath/Oxygen stat name matched StatusInfo")
        end
    end
end

local function apply_keep_breath()
    if not keep_breath or not world_ready then return end
    step_breath_discovery()
    if breath_stat_id == nil then return end
    local actor = game.player()
    if not actor then return end
    local st = game.stats.read(actor, breath_stat_id)
    if st and st.max and st.current and st.current < (st.max - 1) then
        local delta = math.min(1000000, math.ceil(st.max - st.current))
        if delta > 0 then
            game.stats.add(breath_stat_id, delta)
        end
    end
end

local bag_summary_id
local bag_listbox_id
local selected_info_id
local snapshot_status_id

local function current_bag_entry()
    return bag_all[bag_idx]
end

local function update_selected_bag_info()
    local e = current_bag_entry()
    if not e then
        panel:set_text(selected_info_id, "Selected: --")
        return
    end
    local disp = game.item_display_name(e.row)
    local internal = game.item_name(e.row)
    local title = (disp and disp ~= "" and internal and disp ~= internal)
        and string.format("%s (%s)", disp, internal) or (disp or internal or ("Row " .. e.row))
    panel:set_text(selected_info_id, clamp_text(string.format(
        "Sel b%d#%d r%d: %s x%s", e.bucket, e.index, e.row, title, e.count_str)))
end

local function populate_bag_listbox()
    local list_items = {}
    if #bag_all == 0 then
        list_items[1] = { label = "(bag empty)", category = "Info" }
        bag_idx = 0
        panel:set_items(bag_listbox_id, list_items, 0)
    else
        for i = 1, #bag_all do
            local it = bag_all[i]
            list_items[#list_items + 1] = {
                label = it.label,
                category = "Bucket " .. tostring(it.bucket),
            }
        end
        if bag_idx < 1 or bag_idx > #bag_all then
            bag_idx = 1
        end
        panel:set_items(bag_listbox_id, list_items, bag_idx)
    end
    update_selected_bag_info()
    return #bag_all
end

local function reload_bag()
    local inv, why = game.inventory.list(512)
    if not inv then
        local msg = "Bag read failed: " .. tostring(why)
        panel:set_text(bag_summary_id, clamp_text(msg))
        return false, msg
    end
    local prev_e = current_bag_entry()
    local prev_b = prev_e and prev_e.bucket or nil
    local prev_i = prev_e and prev_e.index or nil
    local items = {}
    for i = 1, #inv do
        local it = inv[i]
        local cnt = tonumber(it.count) or 0
        if it.row and cnt > 0 then
            local disp = game.item_display_name(it.row)
            local internal = game.item_name(it.row)
            local title = (disp and disp ~= "" and internal and disp ~= internal)
                and string.format("%s (%s)", disp, internal) or (disp or internal or ("Row " .. it.row))
            if #title > 52 then title = string.sub(title, 1, 49) .. "..." end
            items[#items + 1] = {
                bucket = it.bucket,
                index = it.index,
                row = it.row,
                count_str = tostring(it.count or cnt),
                count_num = cnt,
                label = clamp_text(string.format("%s x%s [b%d#%d r%d]", title, tostring(it.count or cnt), it.bucket, it.index, it.row)),
            }
        end
    end
    table.sort(items, function(a, b)
        if a.bucket ~= b.bucket then return a.bucket < b.bucket end
        return a.index < b.index
    end)
    bag_all = items
    bag_idx = 1
    if prev_b ~= nil and prev_i ~= nil then
        for i = 1, #bag_all do
            if bag_all[i].bucket == prev_b and bag_all[i].index == prev_i then
                bag_idx = i
                break
            end
        end
    end
    local total = populate_bag_listbox()
    panel:set_text(bag_summary_id, clamp_text(string.format(
        "Bag: %d occupied slot(s)%s", total, inv.truncated and "+" or "")))
    return true, total
end

local function modify_selected_qty(add_amt)
    local e = current_bag_entry()
    if not e then
        panel:set_text(status_id, "Select a bag item first (press Load Bag)")
        return
    end
    if not (game.inventory and game.inventory.add) then
        local msg = "Add blocked: approval or ServerCommands required"
        panel:set_text(status_id, msg)
        return bsx.log("gameplay_tweaks: " .. msg)
    end
    local ok, why = game.inventory.add(e.row, add_amt)
    if ok then
        local msg = string.format("Added +%d x r%d (%s)", add_amt, e.row, item_label(e.row))
        panel:set_text(status_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
        bsx.after(150, reload_bag)
    else
        local msg = "Add blocked: " .. tostring(why)
        panel:set_text(status_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
    end
end

local function decode_snapshot(raw)
    if type(raw) == "table" then return raw end
    if type(raw) == "string" and raw ~= "" and bsx.json and bsx.json.decode then
        local ok, parsed = pcall(bsx.json.decode, raw)
        if ok and type(parsed) == "table" then return parsed end
    end
    return nil
end

local function resolve_live_bag_slot(e)
    if not e or not (game.inventory and game.inventory.list) then return e end
    local inv = game.inventory.list(512)
    if not inv then return e end
    for i = 1, #inv do
        local it = inv[i]
        local cnt = tonumber(it.count) or 0
        if it.bucket == e.bucket and it.index == e.index and it.row == e.row and cnt > 0 then
            return { bucket = it.bucket, index = it.index, row = it.row, count_num = cnt }
        end
    end
    for i = 1, #inv do
        local it = inv[i]
        local cnt = tonumber(it.count) or 0
        if it.row == e.row and cnt > 0 then
            return { bucket = it.bucket, index = it.index, row = it.row, count_num = cnt }
        end
    end
    return nil, string.format("%s is no longer in bag (reloaded)", item_label(e.row))
end

local function equip_selected_bag_item()
    local e = current_bag_entry()
    if not e then
        panel:set_text(status_id, "Select a bag item first (press Load Bag)")
        return
    end
    if not (game.equipment and game.equipment.equip) then
        local msg = "Equip blocked: approval or ServerCommands required"
        panel:set_text(status_id, msg)
        return bsx.log("gameplay_tweaks: " .. msg)
    end
    local live_e, slot_err = resolve_live_bag_slot(e)
    if not live_e then
        local msg = "Equip blocked: " .. tostring(slot_err)
        panel:set_text(status_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
        pcall(reload_bag)
        return
    end
    local ok, why = game.equipment.equip(live_e.bucket, live_e.index)
    if ok then
        local msg = string.format("Equipped %s from b%d#%d", item_label(live_e.row), live_e.bucket, live_e.index)
        panel:set_text(status_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
        bsx.after(180, reload_bag)
    else
        local msg = "Equip blocked: " .. tostring(why)
        panel:set_text(status_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
    end
end

local function remove_selected(all_in_stack)
    local e = current_bag_entry()
    if not e then
        panel:set_text(status_id, "Select a bag slot first (press Load Bag)")
        return
    end
    if not (game.inventory and game.inventory.remove) then
        local msg = "Remove blocked: approval or ServerCommands required"
        panel:set_text(status_id, msg)
        return bsx.log("gameplay_tweaks: " .. msg)
    end
    local live_e, slot_err = resolve_live_bag_slot(e)
    if not live_e then
        local msg = "Remove blocked: " .. tostring(slot_err)
        panel:set_text(status_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
        pcall(reload_bag)
        return
    end
    local amount = all_in_stack and math.min(10000000, math.max(1, math.floor(live_e.count_num))) or 1
    local ok, why = game.inventory.remove(live_e.bucket, live_e.index, amount)
    if ok then
        local msg = string.format("Queued remove x%d from b%d#%d (%s)", amount, live_e.bucket, live_e.index, item_label(live_e.row))
        panel:set_text(status_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
        bsx.after(150, reload_bag)
    else
        local msg = "Remove blocked: " .. tostring(why)
        panel:set_text(status_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
    end
end

local function refresh_snapshot_label()
    local raw, why = bsx.save.get(SNAPSHOT_KEY)
    local saved = decode_snapshot(raw)
    if saved and saved.rows then
        panel:set_text(snapshot_status_id, clamp_text(string.format(
            "Snapshot: %d distinct item(s) saved", tonumber(saved.distinct) or 0)))
    elseif why and string.find(tostring(why), "CoSave", 1, true) then
        panel:set_text(snapshot_status_id, "Snapshot: enable [BSX] CoSave=1")
    else
        panel:set_text(snapshot_status_id, "Snapshot: none saved")
    end
end

panel:section("Gameplay Modifiers", true)
instant_cb_id = panel:checkbox("Instant Interact", instant_interact, function(checked)
    apply_interact(checked)
end)
panel:same_line()
unbreakable_cb_id = panel:checkbox("Unbreakable Gear", unbreakable_gear, function(checked)
    apply_durability(checked)
end)
breath_cb_id = panel:checkbox("Keep Breath (O2)", keep_breath, function(checked)
    keep_breath = checked == true
    if keep_breath then step_breath_discovery() end
    local msg = keep_breath
        and ("Keep Breath (O2): ON (" .. (breath_stat_id and ("id=" .. breath_stat_id) or "scanning") .. ")")
        or "Keep Breath (O2): OFF"
    panel:set_text(status_id, clamp_text(msg))
    bsx.log("gameplay_tweaks: " .. msg)
    update_readout()
end)
panel:same_line()
hud_cb_id = panel:checkbox("Mini HUD", mini_hud, function(checked)
    apply_mini_hud(checked)
end)
gather_slider_id = panel:slider("Gather Multiplier", 1.0, 10.0, gather_mult, function(val)
    apply_gather(val)
end)
dealt_slider_id = panel:slider("Damage Dealt", 0.5, 10.0, clamp(damage_dealt, 0.5, 10.0), function(val)
    apply_damage_dealt(val)
end)
taken_slider_id = panel:slider("Damage Taken", 0.0, 5.0, clamp(god_mode and 0.0 or damage_taken, 0.0, 5.0), function(val)
    apply_damage_taken(val, false)
end)
god_cb_id = panel:checkbox("God Mode", god_mode, function(checked)
    god_mode = checked == true
    local target = god_mode and 0.0 or 1.0
    panel:set_value(taken_slider_id, target)
    apply_damage_taken(target, true)
end)
panel:same_line()
panel:button("Reset Gameplay", function()
    instant_interact = false
    unbreakable_gear = false
    keep_breath = false
    god_mode = false
    gather_mult = 1
    damage_dealt = 1.0
    damage_taken = 1.0
    panel:set_value(instant_cb_id, false)
    panel:set_value(unbreakable_cb_id, false)
    panel:set_value(breath_cb_id, false)
    panel:set_value(god_cb_id, false)
    panel:set_value(gather_slider_id, 1.0)
    panel:set_value(dealt_slider_id, 1.0)
    panel:set_value(taken_slider_id, 1.0)
    if world_ready and game.gameplay then
        if game.gameplay.set_interact_hold then game.gameplay.set_interact_hold(nil) end
        if game.gameplay.set_durability_wear then game.gameplay.set_durability_wear(1.0) end
        if game.gameplay.set_gather_multiplier then game.gameplay.set_gather_multiplier(1) end
        if game.gameplay.set_damage_dealt then game.gameplay.set_damage_dealt(1.0) end
        if game.gameplay.set_damage_taken then game.gameplay.set_damage_taken(1.0) end
    end
    update_readout()
    panel:set_text(status_id, "Gameplay modifiers reset to native defaults")
    bsx.log("gameplay_tweaks: reset gameplay modifiers")
end)
panel:end_section()

panel:section("Bag Manager & Loadouts", true)
bag_summary_id = panel:text("Bag: press Load Bag")
panel:button("Load Bag", function()
    local ok, res = reload_bag()
    if ok then
        panel:set_text(status_id, clamp_text("Loaded " .. tostring(res) .. " occupied bag slot(s)"))
    else
        panel:set_text(status_id, clamp_text(res))
    end
end)
bag_listbox_id = panel:listbox("Bag Items", { { label = "(press Load Bag)", category = "Info" } }, { height = 240, searchable = true }, function(idx)
    bag_idx = idx
    update_selected_bag_info()
end)
selected_info_id = panel:text("Selected: --")
panel:button("+1", function() modify_selected_qty(1) end)
panel:same_line()
panel:button("+10", function() modify_selected_qty(10) end)
panel:same_line()
panel:button("Equip Selected", equip_selected_bag_item)
panel:button("Remove 1", function() remove_selected(false) end)
panel:same_line()
panel:button("Remove Stack", function() remove_selected(true) end)
snapshot_status_id = panel:text("Snapshot: none saved")
panel:button("Save Bag Snapshot", function()
    local inv, why = game.inventory.list(512)
    if not inv then
        local msg = "Snapshot failed: " .. tostring(why)
        panel:set_text(status_id, clamp_text(msg))
        return bsx.log("gameplay_tweaks: " .. msg)
    end
    local rows = {}
    local labels = {}
    local distinct = 0
    for i = 1, #inv do
        local it = inv[i]
        local cnt = tonumber(it.count) or 0
        if it.row and cnt > 0 then
            local k = tostring(it.row)
            if not rows[k] then
                rows[k] = 0
                labels[k] = item_label(it.row)
                distinct = distinct + 1
            end
            rows[k] = rows[k] + cnt
        end
    end
    local payload = (bsx.json and bsx.json.encode) and bsx.json.encode({
        distinct = distinct,
        rows = rows,
        labels = labels,
        saved_at = os.time(),
    }) or ""
    local ok, save_why = bsx.save.set(SNAPSHOT_KEY, payload)
    if ok then
        panel:set_text(snapshot_status_id, clamp_text(string.format("Snapshot: %d distinct item(s) saved", distinct)))
        panel:set_text(status_id, "Saved bag snapshot to CoSave")
        bsx.log(string.format("gameplay_tweaks: saved bag snapshot (%d distinct item rows)", distinct))
    else
        local msg = "Snapshot blocked: " .. tostring(save_why)
        panel:set_text(snapshot_status_id, clamp_text(msg))
        panel:set_text(status_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
    end
end)
panel:same_line()
panel:button("Log Diff", function()
    local raw, why = bsx.save.get(SNAPSHOT_KEY)
    local saved = decode_snapshot(raw)
    if not saved or type(saved.rows) ~= "table" then
        local msg = why and ("Diff unavailable: " .. tostring(why)) or "No saved bag snapshot yet"
        panel:set_text(snapshot_status_id, clamp_text(msg))
        panel:set_text(status_id, clamp_text(msg))
        return bsx.log("gameplay_tweaks: " .. msg)
    end
    local inv, inv_why = game.inventory.list(512)
    if not inv then
        local msg = "Diff failed: " .. tostring(inv_why)
        panel:set_text(status_id, clamp_text(msg))
        return bsx.log("gameplay_tweaks: " .. msg)
    end
    local now_rows = {}
    local seen = {}
    for i = 1, #inv do
        local it = inv[i]
        local cnt = tonumber(it.count) or 0
        if it.row and cnt > 0 then
            local k = tostring(it.row)
            now_rows[k] = (now_rows[k] or 0) + cnt
            seen[k] = true
        end
    end
    for k, _ in pairs(saved.rows) do
        seen[k] = true
    end
    local changes = 0
    for k, _ in pairs(seen) do
        local prev_c = tonumber(saved.rows[k]) or 0
        local curr_c = tonumber(now_rows[k]) or 0
        if curr_c ~= prev_c then
            changes = changes + 1
            local r = tonumber(k)
            local lbl = (r and item_label(r)) or (saved.labels and saved.labels[k]) or ("Row " .. k)
            bsx.log(string.format("gameplay_tweaks: diff [%s] %s: %d -> %d (%+d)",
                k, lbl, prev_c, curr_c, curr_c - prev_c))
        end
    end
    local summary = string.format("Diff: %d item row(s) changed (see bsx.log)", changes)
    panel:set_text(snapshot_status_id, clamp_text(summary))
    panel:set_text(status_id, clamp_text(summary))
    if changes == 0 then
        bsx.log("gameplay_tweaks: bag matches saved snapshot (0 changes)")
    end
end)
panel:end_section()

local function reset_all_extended()
    skill_xp_mult = 1.0
    inf_stamina = false
    inf_mp = false
    ammo_saving = false
    inf_items_mode = 0
    parry_scale = 1.0
    flight_freedom = false
    no_timewrap_cd = false
    menu_pause = false
    fov_override = false
    fov_deg = 70.0
    craft_cost_scale = 1.0
    map_zoom_scale = 1.0
    panel2:set_value(skill_xp_slider_id, 1.0)
    panel2:set_value(inf_stam_cb_id, false)
    panel2:set_value(inf_mp_cb_id, false)
    panel2:set_value(ammo_cb_id, false)
    panel2:set_items(inf_items_combo_id, INF_ITEMS_LABELS, 1)
    panel2:set_value(parry_slider_id, 1.0)
    panel2:set_value(flight_cb_id, false)
    panel2:set_value(timewrap_cb_id, false)
    panel2:set_value(menu_pause_cb_id, false)
    panel2:set_value(fov_slider_id, 70.0)
    panel2:set_value(craft_cost_slider_id, 1.0)
    panel2:set_value(map_zoom_slider_id, 1.0)
    if world_ready then
        if game.gameplay then
            if game.gameplay.set_skill_xp_multiplier then game.gameplay.set_skill_xp_multiplier(1.0) end
            if game.gameplay.set_stamina_cost_scale then game.gameplay.set_stamina_cost_scale(1.0) end
            if game.gameplay.set_mp_cost_scale then game.gameplay.set_mp_cost_scale(1.0) end
            if game.gameplay.set_ammo_saving then game.gameplay.set_ammo_saving(false) end
            if game.gameplay.set_infinite_items then game.gameplay.set_infinite_items(0) end
            if game.gameplay.set_parry_window_scale then game.gameplay.set_parry_window_scale(1.0) end
            if game.gameplay.set_flight_freedom then game.gameplay.set_flight_freedom(false) end
            if game.gameplay.set_no_timewrap_cooldown then game.gameplay.set_no_timewrap_cooldown(false) end
            if game.gameplay.set_menu_time_scale then game.gameplay.set_menu_time_scale(nil) end
            if game.gameplay.set_craft_cost_scale then game.gameplay.set_craft_cost_scale(1.0) end
        end
        if game.camera and game.camera.set_fov then game.camera.set_fov(nil) end
        if game.world and game.world.set_map_zoom_scale then game.world.set_map_zoom_scale(1.0) end
    end
    update_readout()
    panel2:set_text(status2_id, "Combat & Exploration reset to native defaults")
end

panel2:section("Resources & Progression", true)
skill_xp_slider_id = panel2:slider("Skill XP Mult", 0.5, 20.0, clamp(skill_xp_mult, 0.5, 20.0), function(val)
    skill_xp_mult = math.floor(clamp(val, 0.5, 20.0) * 10 + 0.5) / 10
    apply_combat_setting("Skill XP", "set_skill_xp_multiplier", skill_xp_mult)
end)
inf_stam_cb_id = panel2:checkbox("Infinite Stamina", inf_stamina, function(on)
    inf_stamina = on == true
    apply_combat_setting("Stamina Cost", "set_stamina_cost_scale", inf_stamina and 0.0 or 1.0)
end)
panel2:same_line()
inf_mp_cb_id = panel2:checkbox("Infinite MP", inf_mp, function(on)
    inf_mp = on == true
    apply_combat_setting("MP Cost", "set_mp_cost_scale", inf_mp and 0.0 or 1.0)
end)
ammo_cb_id = panel2:checkbox("Ammo Saving", ammo_saving, function(on)
    ammo_saving = on == true
    apply_combat_setting("Ammo Saving", "set_ammo_saving", ammo_saving)
end)
inf_items_combo_id = panel2:combo("Infinite Items", INF_ITEMS_LABELS, inf_items_mode + 1, function(idx)
    inf_items_mode = math.max(0, math.min(2, math.floor(idx - 1)))
    apply_combat_setting("Infinite Items", "set_infinite_items", inf_items_mode)
end)
craft_cost_slider_id = panel2:slider("Craft Cost Scale (0=Free)", 0.0, 1.0, craft_cost_scale, function(val)
    craft_cost_scale = math.floor(clamp(val, 0.0, 1.0) * 20 + 0.5) / 20
    apply_combat_setting("Craft Cost Scale", "set_craft_cost_scale", craft_cost_scale)
end)
panel2:end_section()

panel2:section("Combat & Freedom", true)
parry_slider_id = panel2:slider("Parry Window", 0.5, 5.0, parry_scale, function(val)
    parry_scale = math.floor(clamp(val, 0.5, 5.0) * 10 + 0.5) / 10
    apply_combat_setting("Parry Window", "set_parry_window_scale", parry_scale)
end)
flight_cb_id = panel2:checkbox("Mount Flight Freedom (No-Fly)", flight_freedom, function(on)
    flight_freedom = on == true
    apply_combat_setting("Mount Flight Freedom", "set_flight_freedom", flight_freedom)
end)
panel2:same_line()
timewrap_cb_id = panel2:checkbox("No Rest Cooldown", no_timewrap_cd, function(on)
    no_timewrap_cd = on == true
    apply_combat_setting("No Rest Cooldown", "set_no_timewrap_cooldown", no_timewrap_cd)
end)
menu_pause_cb_id = panel2:checkbox("Menu Full Pause", menu_pause, function(on)
    menu_pause = on == true
    apply_combat_setting("Menu Time Scale", "set_menu_time_scale", menu_pause and 0.0 or nil)
end)
panel2:end_section()

panel2:section("Camera & Map", true)
fov_slider_id = panel2:slider("Camera FOV (deg)", 50.0, 120.0, clamp(fov_deg, 50.0, 120.0), function(val)
    fov_override = true
    fov_deg = math.floor(clamp(val, 50.0, 120.0) + 0.5)
    apply_camera_fov(fov_deg)
end)
map_zoom_slider_id = panel2:slider("Map Zoom Scale", 0.2, 4.0, clamp(map_zoom_scale, 0.2, 4.0), function(val)
    map_zoom_scale = math.floor(clamp(val, 0.2, 4.0) * 20 + 0.5) / 20
    apply_map_zoom_scale(map_zoom_scale)
end)
panel2:button("Reset FOV Native", function()
    fov_override = false
    fov_deg = 70.0
    panel2:set_value(fov_slider_id, 70.0)
    apply_camera_fov(nil)
end)
panel2:same_line()
panel2:button("Reset Extended", reset_all_extended)
panel2:end_section()

local function apply_panel3_setting(tbl_name, label, fn_name, val)
    if not world_ready then
        panel3:set_text(mw.status_id, clamp_text(label .. " staged (waiting world)"))
        return false
    end
    local tbl = game and game[tbl_name]
    local fn = tbl and tbl[fn_name]
    if not fn then
        panel3:set_text(mw.status_id, clamp_text(label .. " blocked: approval or ServerCommands required"))
        return false
    end
    local ok, why = fn(val)
    if ok then
        local val_str = val == nil and "native" or tostring(val)
        local msg = string.format("%s: %s", label, val_str)
        panel3:set_text(mw.status_id, clamp_text(msg))
        bsx.log("gameplay_tweaks: " .. msg)
        update_readout()
        return true
    end
    local msg = label .. " blocked: " .. tostring(why)
    panel3:set_text(mw.status_id, clamp_text(msg))
    bsx.log("gameplay_tweaks: " .. msg)
    return false
end

local function set_game_speed_preset(val)
    mw.game_speed_override = math.abs(val - 1.0) > 0.01
    mw.game_speed_val = val
    panel3:set_value(mw.game_speed_slider_id, val)
    apply_panel3_setting("world", "Game Speed", "set_game_speed", mw.game_speed_override and val or nil)
end

local function reset_all_movement_world()
    mw.free_fly = false
    mw.fly_speed = 25.0
    mw.move_speed = 1.0
    mw.jump_scale = 1.0
    mw.game_speed_override = false
    mw.game_speed_val = 1.0
    mw.stealth_mode = false
    mw.no_wanted_mode = false
    mw.shop_price_mult = 1.0
    panel3:set_value(mw.free_fly_cb_id, false)
    panel3:set_value(mw.fly_speed_slider_id, 25.0)
    panel3:set_value(mw.move_speed_slider_id, 1.0)
    panel3:set_value(mw.jump_scale_slider_id, 1.0)
    panel3:set_value(mw.game_speed_slider_id, 1.0)
    panel3:set_value(mw.stealth_cb_id, false)
    panel3:set_value(mw.no_wanted_cb_id, false)
    panel3:set_value(mw.shop_price_slider_id, 1.0)
    if world_ready then
        if game.movement then
            if game.movement.set_free_fly then game.movement.set_free_fly(false) end
            if game.movement.set_fly_speed then game.movement.set_fly_speed(25.0) end
            if game.movement.set_speed then game.movement.set_speed(1.0) end
            if game.movement.set_jump_scale then game.movement.set_jump_scale(1.0) end
        end
        if game.world and game.world.set_game_speed then game.world.set_game_speed(nil) end
        if game.gameplay then
            if game.gameplay.set_stealth then game.gameplay.set_stealth(false) end
            if game.gameplay.set_no_wanted then game.gameplay.set_no_wanted(false) end
            if game.gameplay.set_shop_price_scale then game.gameplay.set_shop_price_scale(1.0) end
        end
    end
    update_readout()
    panel3:set_text(mw.status_id, "Movement & World reset to native defaults")
end

local function notify_toast(msg, level)
    if bsx.ui and bsx.ui.toast then
        pcall(bsx.ui.toast, clamp_text(msg), { level = level or "info", duration_ms = 2600 })
    end
end

local profiles = require("helpers.profiles")
local json_encode_flat = profiles.json_encode_flat
local json_decode_flat = profiles.json_decode_flat
local PROFILE_PRESETS = profiles.PROFILE_PRESETS

local function build_profile_p12(t)
    t.instant_interact, t.unbreakable_gear, t.gather_mult = instant_interact, unbreakable_gear, gather_mult
    t.damage_dealt, t.damage_taken, t.god_mode, t.keep_breath = damage_dealt, damage_taken, god_mode, keep_breath
    t.skill_xp_mult, t.inf_stamina, t.inf_mp, t.ammo_saving, t.inf_items_mode = skill_xp_mult, inf_stamina, inf_mp, ammo_saving, inf_items_mode
    t.parry_scale, t.flight_freedom, t.no_timewrap_cd, t.menu_pause = parry_scale, flight_freedom, no_timewrap_cd, menu_pause
    t.fov_override, t.fov_deg, t.craft_cost_scale, t.map_zoom_scale = fov_override, fov_deg, craft_cost_scale, map_zoom_scale
end

local function build_profile_p3(t)
    t.free_fly, t.fly_speed, t.move_speed, t.jump_scale = mw.free_fly, mw.fly_speed, mw.move_speed, mw.jump_scale
    t.game_speed_override, t.game_speed_val = mw.game_speed_override, mw.game_speed_val
    t.stealth_mode, t.no_wanted_mode, t.shop_price_mult = mw.stealth_mode, mw.no_wanted_mode, mw.shop_price_mult
end

local function apply_b(v, tgt, wid, fn)
    local b = v == true; tgt:set_value(wid, b); fn(b); return b
end
local function apply_n(v, lo, hi, def, tgt, wid, fn)
    local n = clamp(tonumber(v) or def, lo, hi); tgt:set_value(wid, n); fn(n); return n
end

local function apply_profile_p1(p)
    if p.instant_interact ~= nil then instant_interact = apply_b(p.instant_interact, panel, instant_cb_id, apply_interact) end
    if p.unbreakable_gear ~= nil then unbreakable_gear = apply_b(p.unbreakable_gear, panel, unbreakable_cb_id, apply_durability) end
    if p.gather_mult ~= nil then gather_mult = math.floor(apply_n(p.gather_mult, 1, 10, 1, panel, gather_slider_id, apply_gather)) end
    if p.damage_dealt ~= nil then damage_dealt = apply_n(p.damage_dealt, 0.1, 20.0, 1.0, panel, dealt_slider_id, apply_damage_dealt) end
    if p.god_mode ~= nil or p.damage_taken ~= nil then
        god_mode = p.god_mode == true
        damage_taken = god_mode and 0.0 or clamp(tonumber(p.damage_taken) or 1.0, 0.0, 5.0)
        panel:set_value(god_cb_id, god_mode); panel:set_value(taken_slider_id, damage_taken); apply_damage_taken(damage_taken, god_mode)
    end
    if p.keep_breath ~= nil then keep_breath = p.keep_breath == true; panel:set_value(breath_cb_id, keep_breath) end
end

local function ap_c(lbl, fn, v) apply_combat_setting(lbl, fn, v) end
local function ap_p3(t, lbl, fn, v) apply_panel3_setting(t, lbl, fn, v) end
local function apply_profile_p2(p)
    local b, n = apply_b, apply_n
    if p.skill_xp_mult ~= nil then skill_xp_mult = n(p.skill_xp_mult, 0.5, 20.0, 1.0, panel2, skill_xp_slider_id, function(v) ap_c("Skill XP", "set_skill_xp_multiplier", v) end) end
    if p.inf_stamina ~= nil then inf_stamina = b(p.inf_stamina, panel2, inf_stam_cb_id, function(v) ap_c("Stamina Cost", "set_stamina_cost_scale", v and 0.0 or 1.0) end) end
    if p.inf_mp ~= nil then inf_mp = b(p.inf_mp, panel2, inf_mp_cb_id, function(v) ap_c("MP Cost", "set_mp_cost_scale", v and 0.0 or 1.0) end) end
    if p.ammo_saving ~= nil then ammo_saving = b(p.ammo_saving, panel2, ammo_cb_id, function(v) ap_c("Ammo Saving", "set_ammo_saving", v) end) end
    if p.inf_items_mode ~= nil then
        inf_items_mode = math.max(0, math.min(2, math.floor(tonumber(p.inf_items_mode) or 0)))
        panel2:set_items(inf_items_combo_id, INF_ITEMS_LABELS, inf_items_mode + 1)
        ap_c("Infinite Items", "set_infinite_items", inf_items_mode)
    end
    if p.parry_scale ~= nil then parry_scale = n(p.parry_scale, 0.5, 5.0, 1.0, panel2, parry_slider_id, function(v) ap_c("Parry Window", "set_parry_window_scale", v) end) end
    if p.flight_freedom ~= nil then flight_freedom = b(p.flight_freedom, panel2, flight_cb_id, function(v) ap_c("Mount Flight Freedom", "set_flight_freedom", v) end) end
    if p.no_timewrap_cd ~= nil then no_timewrap_cd = b(p.no_timewrap_cd, panel2, timewrap_cb_id, function(v) ap_c("No Rest Cooldown", "set_no_timewrap_cooldown", v) end) end
    if p.menu_pause ~= nil then menu_pause = b(p.menu_pause, panel2, menu_pause_cb_id, function(v) ap_c("Menu Time Scale", "set_menu_time_scale", v and 0.0 or nil) end) end
    if p.fov_override ~= nil or p.fov_deg ~= nil then
        fov_override = p.fov_override == true
        fov_deg = clamp(tonumber(p.fov_deg) or 70.0, 50.0, 120.0)
        panel2:set_value(fov_slider_id, fov_deg); apply_camera_fov(fov_override and fov_deg or nil)
    end
    if p.craft_cost_scale ~= nil then craft_cost_scale = n(p.craft_cost_scale, 0.0, 1.0, 1.0, panel2, craft_cost_slider_id, function(v) ap_c("Craft Cost Scale", "set_craft_cost_scale", v) end) end
    if p.map_zoom_scale ~= nil then map_zoom_scale = n(p.map_zoom_scale, 0.2, 4.0, 1.0, panel2, map_zoom_slider_id, apply_map_zoom_scale) end
end

local function apply_profile_p3(p)
    local b, n = apply_b, apply_n
    if p.free_fly ~= nil then mw.free_fly = b(p.free_fly, panel3, mw.free_fly_cb_id, function(v) ap_p3("movement", "Free Fly", "set_free_fly", v) end) end
    if p.fly_speed ~= nil then mw.fly_speed = n(p.fly_speed, 5.0, 150.0, 25.0, panel3, mw.fly_speed_slider_id, function(v) ap_p3("movement", "Fly Speed", "set_fly_speed", v) end) end
    if p.move_speed ~= nil then mw.move_speed = n(p.move_speed, 0.5, 4.0, 1.0, panel3, mw.move_speed_slider_id, function(v) ap_p3("movement", "Move Speed", "set_speed", v) end) end
    if p.jump_scale ~= nil then mw.jump_scale = n(p.jump_scale, 0.5, 4.0, 1.0, panel3, mw.jump_scale_slider_id, function(v) ap_p3("movement", "Jump Boost", "set_jump_scale", v) end) end
    if p.game_speed_override ~= nil or p.game_speed_val ~= nil then
        mw.game_speed_override = p.game_speed_override == true
        mw.game_speed_val = clamp(tonumber(p.game_speed_val) or 1.0, 0.1, 3.0)
        panel3:set_value(mw.game_speed_slider_id, mw.game_speed_val); ap_p3("world", "Game Speed", "set_game_speed", mw.game_speed_override and mw.game_speed_val or nil)
    end
    if p.stealth_mode ~= nil then mw.stealth_mode = b(p.stealth_mode, panel3, mw.stealth_cb_id, function(v) ap_p3("gameplay", "Stealth", "set_stealth", v) end) end
    if p.no_wanted_mode ~= nil then mw.no_wanted_mode = b(p.no_wanted_mode, panel3, mw.no_wanted_cb_id, function(v) ap_p3("gameplay", "No Bounty", "set_no_wanted", v) end) end
    if p.shop_price_mult ~= nil then mw.shop_price_mult = n(p.shop_price_mult, 0.0, 2.0, 1.0, panel3, mw.shop_price_slider_id, function(v) ap_p3("gameplay", "Shop Price", "set_shop_price_scale", v) end) end
end

local function load_selected_profile()
    local idx = math.max(1, math.min(#mw.profile_slugs, mw.profile_idx))
    local slug = mw.profile_slugs[idx]
    local label = mw.profile_names[idx]
    local p = nil
    if bsx.fs and bsx.fs.read then
        local ok, raw = pcall(bsx.fs.read, "profiles/" .. slug .. ".json")
        if ok and type(raw) == "string" and raw ~= "" then
            p = json_decode_flat(raw)
        end
    end
    if not p then p = PROFILE_PRESETS[slug] end
    if not p then
        local msg = "Profile " .. label .. " not saved yet"
        panel3:set_text(mw.status_id, msg)
        notify_toast(msg, "warn")
        return false
    end
    apply_profile_p1(p)
    apply_profile_p2(p)
    apply_profile_p3(p)
    update_readout()
    local msg = "Loaded profile: " .. label
    panel3:set_text(mw.status_id, msg)
    bsx.log("gameplay_tweaks: " .. msg)
    notify_toast(msg, "ok")
    return true
end

local function save_selected_profile()
    if not (bsx.fs and bsx.fs.write) then
        panel3:set_text(mw.status_id, "Profile save unavailable (bsx.fs required)")
        return false
    end
    local idx = math.max(1, math.min(#mw.profile_slugs, mw.profile_idx))
    local slug = mw.profile_slugs[idx]
    local label = mw.profile_names[idx]
    local snap = {}
    build_profile_p12(snap)
    build_profile_p3(snap)
    local ok, why = pcall(bsx.fs.write, "profiles/" .. slug .. ".json", json_encode_flat(snap))
    if ok then
        local msg = "Saved profile: " .. label
        panel3:set_text(mw.status_id, msg)
        bsx.log("gameplay_tweaks: " .. msg)
        notify_toast(msg, "ok")
        return true
    end
    local msg = "Save profile failed: " .. tostring(why)
    panel3:set_text(mw.status_id, clamp_text(msg))
    notify_toast(msg, "warn")
    return false
end

local function save_all_ini()
    local kv = {
        { "InstantInteract", instant_interact }, { "UnbreakableGear", unbreakable_gear },
        { "GatherMultiplier", gather_mult }, { "DamageDealt", damage_dealt },
        { "DamageTaken", damage_taken }, { "GodMode", god_mode },
        { "AutoBreath", keep_breath }, { "MiniHud", mini_hud },
        { "SkillXpMultiplier", skill_xp_mult }, { "InfiniteStamina", inf_stamina },
        { "InfiniteMp", inf_mp }, { "AmmoSaving", ammo_saving },
        { "InfiniteItemsMode", inf_items_mode }, { "ParryWindowScale", parry_scale },
        { "FlightFreedom", flight_freedom }, { "NoTimeWrapCooldown", no_timewrap_cd },
        { "MenuPause", menu_pause }, { "CameraFovOverride", fov_override },
        { "CameraFovDeg", fov_deg }, { "CraftCostScale", craft_cost_scale },
        { "MapZoomScale", map_zoom_scale }, { "FreeFly", mw.free_fly },
        { "FreeFlyHotkey", mw.free_fly_hotkey }, { "FlySpeed", mw.fly_speed },
        { "MoveSpeed", mw.move_speed }, { "JumpScale", mw.jump_scale },
        { "GameSpeedOverride", mw.game_speed_override }, { "GameSpeed", mw.game_speed_val },
        { "Stealth", mw.stealth_mode }, { "NoWanted", mw.no_wanted_mode },
        { "ShopPriceScale", mw.shop_price_mult },
    }
    for i = 1, #kv do config.set("GameplayTweaks", kv[i][1], kv[i][2]) end
end

local function save_all_defaults_ini()
    if not (config.set and config.save) then
        panel3:set_text(mw.status_id, "INI save unavailable (requires Lua API 4)")
        return false
    end
    save_all_ini()
    local ok, why = config.save()
    if ok then
        local msg = "Saved Gameplay Tweaks defaults to settings.ini"
        panel3:set_text(mw.status_id, msg)
        bsx.log("gameplay_tweaks: " .. msg)
        notify_toast(msg, "ok")
        return true
    end
    local msg = "INI save failed: " .. tostring(why)
    panel3:set_text(mw.status_id, clamp_text(msg))
    notify_toast(msg, "warn")
    return false
end

local function toggle_free_fly()
    mw.free_fly = not mw.free_fly
    panel3:set_value(mw.free_fly_cb_id, mw.free_fly)
    if apply_panel3_setting("movement", "Free Fly", "set_free_fly", mw.free_fly) then
        notify_toast(mw.free_fly and "Free Fly: ON" or "Free Fly: OFF", mw.free_fly and "ok" or "info")
    end
end

local function rebind_free_fly_hotkey(new_key, persist)
    local key = tostring(new_key or "")
    local prev = mw.free_fly_hotkey
    if mw.free_fly_handle then
        pcall(function() mw.free_fly_handle:off() end)
        mw.free_fly_handle = nil
    end
    if key == "" then
        mw.free_fly_hotkey = ""
        if persist and config.set and config.save then
            config.set("GameplayTweaks", "FreeFlyHotkey", "")
            config.save()
        end
        panel3:set_text(mw.status_id, "Free Fly hotkey cleared")
        notify_toast("Free Fly hotkey cleared", "info")
        return true
    end
    if bsx.hotkey then
        local ok, h = pcall(bsx.hotkey, key, toggle_free_fly)
        if not ok then
            if prev ~= "" then
                local pok, ph = pcall(bsx.hotkey, prev, toggle_free_fly)
                if pok then mw.free_fly_handle = ph end
            end
            if mw.free_fly_hotkey_id then panel3:set_value(mw.free_fly_hotkey_id, prev) end
            local msg = "Busy or invalid hotkey: " .. key
            panel3:set_text(mw.status_id, clamp_text(msg))
            notify_toast(msg, "warn")
            return false
        end
        mw.free_fly_handle = h
    end
    mw.free_fly_hotkey = key
    if persist and config.set and config.save then
        config.set("GameplayTweaks", "FreeFlyHotkey", key)
        config.save()
        notify_toast("Free Fly hotkey: " .. key, "ok")
    end
    panel3:set_text(mw.status_id, clamp_text("Free Fly hotkey: " .. key))
    return true
end

panel3:section("Free Fly & Movement", true)
mw.free_fly_cb_id = panel3:checkbox("Free Fly (WASD/Space/Ctrl/Shift)", mw.free_fly, function(on)
    mw.free_fly = on == true
    apply_panel3_setting("movement", "Free Fly", "set_free_fly", mw.free_fly)
end)
mw.free_fly_hotkey_id = panel3:hotkey("Free Fly Hotkey", mw.free_fly_hotkey, function(new_key)
    rebind_free_fly_hotkey(new_key, true)
end)
mw.fly_speed_slider_id = panel3:slider("Fly Speed", 5.0, 150.0, clamp(mw.fly_speed, 5.0, 150.0), function(val)
    mw.fly_speed = math.floor(clamp(val, 5.0, 150.0) + 0.5)
    apply_panel3_setting("movement", "Fly Speed", "set_fly_speed", mw.fly_speed)
end)
mw.move_speed_slider_id = panel3:slider("Move Speed", 0.5, 4.0, clamp(mw.move_speed, 0.5, 4.0), function(val)
    mw.move_speed = math.floor(clamp(val, 0.5, 4.0) * 10 + 0.5) / 10
    apply_panel3_setting("movement", "Move Speed", "set_speed", mw.move_speed)
end)
mw.jump_scale_slider_id = panel3:slider("Jump Boost", 0.5, 4.0, clamp(mw.jump_scale, 0.5, 4.0), function(val)
    mw.jump_scale = math.floor(clamp(val, 0.5, 4.0) * 10 + 0.5) / 10
    apply_panel3_setting("movement", "Jump Boost", "set_jump_scale", mw.jump_scale)
end)
panel3:end_section()

panel3:section("Time, Stealth & Shops", true)
mw.game_speed_slider_id = panel3:slider("Game Speed", 0.1, 3.0, clamp(mw.game_speed_val, 0.1, 3.0), function(val)
    local snapped = math.floor(clamp(val, 0.1, 3.0) * 20 + 0.5) / 20
    mw.game_speed_override = math.abs(snapped - 1.0) > 0.01
    mw.game_speed_val = snapped
    apply_panel3_setting("world", "Game Speed", "set_game_speed", mw.game_speed_override and snapped or nil)
end)
panel3:button("0.25x", function() set_game_speed_preset(0.25) end)
panel3:same_line()
panel3:button("0.5x", function() set_game_speed_preset(0.5) end)
panel3:same_line()
panel3:button("1x", function() set_game_speed_preset(1.0) end)
panel3:same_line()
panel3:button("2x", function() set_game_speed_preset(2.0) end)
mw.stealth_cb_id = panel3:checkbox("Stealth (Hide from NPCs)", mw.stealth_mode, function(on)
    mw.stealth_mode = on == true
    apply_panel3_setting("gameplay", "Stealth", "set_stealth", mw.stealth_mode)
end)
panel3:same_line()
mw.no_wanted_cb_id = panel3:checkbox("No Bounty / Crime", mw.no_wanted_mode, function(on)
    mw.no_wanted_mode = on == true
    apply_panel3_setting("gameplay", "No Bounty", "set_no_wanted", mw.no_wanted_mode)
end)
mw.shop_price_slider_id = panel3:slider("Shop Price Scale", 0.0, 2.0, clamp(mw.shop_price_mult, 0.0, 2.0), function(val)
    mw.shop_price_mult = math.floor(clamp(val, 0.0, 2.0) * 10 + 0.5) / 10
    apply_panel3_setting("gameplay", "Shop Price", "set_shop_price_scale", mw.shop_price_mult)
end)
panel3:button("Reset Movement & World", reset_all_movement_world)
panel3:end_section()

panel3:section("Profiles & Settings", true)
mw.profile_combo_id = panel3:combo("Profile", mw.profile_names, mw.profile_idx, function(idx)
    mw.profile_idx = math.max(1, math.min(#mw.profile_slugs, math.floor(idx)))
end)
panel3:button("Load Profile", load_selected_profile)
panel3:same_line()
panel3:button("Save Profile", save_selected_profile)
panel3:button("Save Defaults to INI", save_all_defaults_ini)
panel3:end_section()

if mw.free_fly_hotkey ~= "" and bsx.hotkey then
    local ok, h = pcall(bsx.hotkey, mw.free_fly_hotkey, toggle_free_fly)
    if ok then mw.free_fly_handle = h end
end

local function apply_initial_settings()
    if initial_applied then return end
    initial_applied = true
    if mini_hud then apply_mini_hud(true) end
    if instant_interact then apply_interact(true) end
    if unbreakable_gear then apply_durability(true) end
    if gather_mult > 1 then apply_gather(gather_mult) end
    if damage_dealt ~= 1.0 then apply_damage_dealt(damage_dealt) end
    if god_mode or damage_taken ~= 1.0 then apply_damage_taken(god_mode and 0.0 or damage_taken, god_mode) end
    if skill_xp_mult ~= 1.0 then apply_combat_setting("Skill XP", "set_skill_xp_multiplier", skill_xp_mult) end
    if inf_stamina then apply_combat_setting("Stamina Cost", "set_stamina_cost_scale", 0.0) end
    if inf_mp then apply_combat_setting("MP Cost", "set_mp_cost_scale", 0.0) end
    if ammo_saving then apply_combat_setting("Ammo Saving", "set_ammo_saving", true) end
    if inf_items_mode > 0 then apply_combat_setting("Infinite Items", "set_infinite_items", inf_items_mode) end
    if parry_scale ~= 1.0 then apply_combat_setting("Parry Window", "set_parry_window_scale", parry_scale) end
    if flight_freedom then apply_combat_setting("Mount Flight Freedom", "set_flight_freedom", true) end
    if no_timewrap_cd then apply_combat_setting("No Rest Cooldown", "set_no_timewrap_cooldown", true) end
    if menu_pause then apply_combat_setting("Menu Time Scale", "set_menu_time_scale", 0.0) end
    if fov_override then apply_camera_fov(fov_deg) end
    if craft_cost_scale ~= 1.0 then apply_combat_setting("Craft Cost Scale", "set_craft_cost_scale", craft_cost_scale) end
    if map_zoom_scale ~= 1.0 then apply_map_zoom_scale(map_zoom_scale) end
    if mw.fly_speed ~= 25.0 then apply_panel3_setting("movement", "Fly Speed", "set_fly_speed", mw.fly_speed) end
    if mw.free_fly then apply_panel3_setting("movement", "Free Fly", "set_free_fly", true) end
    if mw.move_speed ~= 1.0 then apply_panel3_setting("movement", "Move Speed", "set_speed", mw.move_speed) end
    if mw.jump_scale ~= 1.0 then apply_panel3_setting("movement", "Jump Boost", "set_jump_scale", mw.jump_scale) end
    if mw.game_speed_override then apply_panel3_setting("world", "Game Speed", "set_game_speed", mw.game_speed_val) end
    if mw.stealth_mode then apply_panel3_setting("gameplay", "Stealth", "set_stealth", true) end
    if mw.no_wanted_mode then apply_panel3_setting("gameplay", "No Bounty", "set_no_wanted", true) end
    if mw.shop_price_mult ~= 1.0 then apply_panel3_setting("gameplay", "Shop Price", "set_shop_price_scale", mw.shop_price_mult) end
    refresh_snapshot_label()
    update_readout()
end

local function on_world_entered()
    if world_ready then return end
    world_ready = true
    apply_initial_settings()
    pcall(reload_bag)
    if not logged_ready then
        logged_ready = true
        panel:set_text(status_id, "Ready")
        panel2:set_text(status2_id, "Ready")
        panel3:set_text(mw.status_id, "Ready")
        bsx.log("GAMEPLAY_TWEAKS_READY")
    end
end

local function sync_world_ready()
    if world_ready then return end
    local ps = game.player_state()
    if ps and ps.world_ready then
        on_world_entered()
    end
end

local function on_world_left()
    world_ready, logged_ready, initial_applied = false, false, false
    panel:set_text(status_id, "Waiting for world_ready...")
    panel2:set_text(status2_id, "Combat & Exploration: waiting for world_ready...")
    panel3:set_text(mw.status_id, "Movement & World: waiting for world_ready...")
end

bsx.on("world_ready", on_world_entered)
bsx.on("save_loaded", function() refresh_snapshot_label() end)
bsx.on("save_load", on_world_left)
pcall(bsx.on, "load_request", on_world_left)
pcall(bsx.on, "title_screen", on_world_left)

local last_keep_poll = 0
local last_ui_poll = 0
bsx.on("frame", function()
    if not logged_panel then
        logged_panel = true
        bsx.log("gameplay_tweaks: panel active dev=" .. tostring(bsx.dev_mode))
    end
    sync_world_ready()
    if not world_ready then return end
    if not breath_scan_done and breath_stat_id == nil then
        step_breath_discovery()
    end
    local now = os.clock()
    if keep_breath and (now - last_keep_poll >= 0.08) then
        last_keep_poll = now
        apply_keep_breath()
    end
    if now - last_ui_poll >= 1.0 then
        last_ui_poll = now
        update_readout()
    end
end)
