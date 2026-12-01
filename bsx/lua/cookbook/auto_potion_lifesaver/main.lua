-- Auto-Eat Food & Consumable Lifesaver (Changes tier, Lua API 7+)
local SEC = "AutoEat"
local enabled = config.bool(SEC, "Enabled", true)
local selected_row = config.int(SEC, "FoodRow", 0)
local fallback_next = config.bool(SEC, "FallbackNext", true)
local show_border = config.bool(SEC, "LowHpBorder", true)
local food_only = config.bool(SEC, "FoodOnly", true)
local hp_pct_trigger = math.max(10, math.min(95, config.int(SEC, "TriggerPct", 45)))
local cooldown_sec = math.max(1.0, math.min(30.0, config.float(SEC, "CooldownSec", 5.0)))

local last_use, world_up, eats_count = -999.0, false, 0
local bag_items, bag_idx = {}, 1
local failed_rows = {}
local FAIL_BACKOFF_SEC = 30.0
local FOOD_TERMS = {
    "food", "meal", "bread", "meat", "steak", "stew", "soup", "pie", "cheese", "fish",
    "fruit", "apple", "berry", "jerky", "roast", "cook", "eat", "ration", "drink", "wine",
    "ale", "tea", "potion", "elixir", "tonic", "herb", "bandage", "salve", "heal", "hp", "recover"
}

local p = bsx.ui.panel("Auto-Eat & Food Lifesaver")
local status_lbl = p:text("Status: waiting for world...")
local sel_lbl = p:text("Selected food: none (click Refresh Bag)")

local cfg_dirty = false
local function flush_settings()
    if not cfg_dirty then return end
    cfg_dirty = false
    if config and config.save then pcall(config.save) end
end
local function save_settings()
    config.set(SEC, "Enabled", enabled)
    config.set(SEC, "FoodRow", selected_row)
    config.set(SEC, "FallbackNext", fallback_next)
    config.set(SEC, "LowHpBorder", show_border)
    config.set(SEC, "FoodOnly", food_only)
    config.set(SEC, "TriggerPct", hp_pct_trigger)
    config.set(SEC, "CooldownSec", cooldown_sec)
    cfg_dirty = true
end
if bsx.every then bsx.every(350, flush_settings) end
function on_unload()
    flush_settings()
end

local function trim_text(s, n)
    s = tostring(s or ""):gsub("%z", " ")
    if #s <= n then return s end
    return string.sub(s, 1, n - 2) .. ".."
end

local function matches_food_terms(txt)
    local lo = tostring(txt or ""):lower():gsub("[%p_]+", " ")
    if #lo == 0 then return false end
    for i = 1, #FOOD_TERMS do
        if lo:find("%f[%w]" .. FOOD_TERMS[i] .. "%f[%W]") then return true end
    end
    return false
end

local function get_learned_heal(row)
    if not row or row <= 0 then return 0 end
    return config.int("FoodHeals", "r_" .. tostring(row), 0) or 0
end

local function classify_item(disp, internal, cat_name, item_type, cd_ms)
    if matches_food_terms(cat_name) or matches_food_terms(disp) or matches_food_terms(internal) then
        local lo = (tostring(disp or "") .. " " .. tostring(internal or "") .. " " .. tostring(cat_name or "")):lower()
        if lo:find("potion", 1, true) or lo:find("elixir", 1, true) or lo:find("tonic", 1, true) then
            return "Potions & Tonics", true
        end
        return "Food & Meals", true
    end
    if (cd_ms and cd_ms > 0) or item_type == 1 or item_type == 2 or item_type == 3 then
        return "Consumables", true
    end
    return (cat_name and #cat_name > 0) and cat_name or "Other Bag Items", false
end

local bag_listbox
local function update_selected_label()
    local cur = bag_items[bag_idx]
    if not cur and selected_row > 0 then
        for i = 1, #bag_items do
            if bag_items[i].row == selected_row then cur = bag_items[i]; bag_idx = i; break end
        end
    end
    if cur then
        local heal = get_learned_heal(cur.row)
        local htxt = (heal > 0) and string.format("~+%d HP", heal) or "untested heal"
        local cd_txt = (cur.cd_ms > 0) and string.format("%.1fs cd", cur.cd_ms / 1000.0) or "instant"
        p:set_text(sel_lbl, trim_text(string.format("Selected: %s (x%d, %s, %s) [row %d]",
            cur.title, cur.count, htxt, cd_txt, cur.row), 120))
    elseif selected_row > 0 then
        local nm = game.item_display_name(selected_row) or game.item_name(selected_row) or ("row#" .. tostring(selected_row))
        p:set_text(sel_lbl, trim_text(string.format("Selected: %s [row %d - 0 in bag]", nm, selected_row), 120))
    else
        p:set_text(sel_lbl, "Selected food: pick an item below")
    end
end

local function refresh_bag(silent)
    if not world_up then
        if not silent then p:set_text(status_lbl, "Status: enter world first") end
        return
    end
    local bag = game.inventory and game.inventory.list and game.inventory.list(512) or nil
    if not bag then
        bag_items = {}
        p:set_items(bag_listbox, { { label = "(bag unavailable)", category = "Info" } }, 0)
        return
    end
    local items, payload, pick = {}, {}, 1
    local found_saved = false
    for i = 1, #bag do
        local it = bag[i]
        local row = tonumber(it.row) or 0
        local cnt = tonumber(it.count) or 0
        if row > 0 and cnt > 0 then
            local disp = game.item_display_name and game.item_display_name(row) or ""
            local internal = game.item_name and game.item_name(row) or ""
            local info = game.item_info and game.item_info(row) or nil
            local cat_row = info and info.category_row or 0
            local item_type = info and info.item_type or 0
            local cd_ms = info and info.cooldown_ms or 0
            local cat_info = (cat_row > 0 and game.categories and game.categories.info) and game.categories.info(cat_row) or nil
            local cat_name = (cat_info and type(cat_info.name) == "string") and cat_info.name or ""
            local cat_label, is_food_like = classify_item(disp, internal, cat_name, item_type, cd_ms)
            if (not food_only) or is_food_like then
                local title = (disp ~= "" and internal ~= "" and disp ~= internal)
                    and string.format("%s (%s)", disp, internal) or (disp ~= "" and disp or (internal ~= "" and internal or ("row#" .. tostring(row))))
                local heal = get_learned_heal(row)
                local htxt = (heal > 0) and string.format(" | ~+%d HP", heal) or ""
                local ctxt = (cd_ms > 0) and string.format(" | %.1fs", cd_ms / 1000.0) or ""
                local entry = {
                    row = row, bucket = it.bucket, index = it.index, count = cnt,
                    title = title, category = cat_label, cd_ms = cd_ms, is_food = is_food_like,
                }
                items[#items + 1] = entry
                payload[#payload + 1] = {
                    label = trim_text(string.format("%s x%d%s%s", title, cnt, htxt, ctxt), 120),
                    category = cat_label,
                }
                if selected_row > 0 and row == selected_row then
                    pick = #items
                    found_saved = true
                end
            end
        end
    end
    bag_items = items
    if #payload == 0 then
        bag_idx = 0
        p:set_items(bag_listbox, { { label = food_only and "(no food/consumables found - uncheck filter)" or "(bag empty)", category = "Info" } }, 0)
    else
        bag_idx = found_saved and pick or math.max(1, math.min(bag_idx, #bag_items))
        if not found_saved and selected_row == 0 then
            selected_row = bag_items[1].row
            bag_idx = 1
        end
        p:set_items(bag_listbox, payload, bag_idx)
    end
    update_selected_label()
    if not silent then
        p:set_text(status_lbl, string.format("Bag scan: %d item(s) | Auto-eats: %d", #bag_items, eats_count))
    end
end

local function is_row_in_backoff(row)
    local t = failed_rows[row]
    return t ~= nil and (os.clock() - t) < FAIL_BACKOFF_SEC
end

local function make_live_entry(it, disp, internal)
    local d = (disp and disp ~= "") and disp or (game.item_display_name and game.item_display_name(it.row) or "")
    local n = (internal and internal ~= "") and internal or (game.item_name and game.item_name(it.row) or "")
    local title = (d ~= "" and n ~= "" and d ~= n)
        and string.format("%s (%s)", d, n) or (d ~= "" and d or (n ~= "" and n or ("row#" .. tostring(it.row))))
    return { row = it.row, bucket = it.bucket, index = it.index, title = title }
end

local function find_live_slot_for_row(bag, target_row)
    if not bag or not target_row or target_row <= 0 then return nil end
    for i = 1, #bag do
        local it = bag[i]
        if it.row == target_row and (tonumber(it.count) or 0) > 0 then
            return make_live_entry(it)
        end
    end
    return nil
end

local function try_use_entry(entry, reason_tag)
    if not entry or not (game.request and game.request.use_item) then
        return false, "game.request.use_item unavailable"
    end
    local bag = game.inventory and game.inventory.list and game.inventory.list(512) or nil
    local live = find_live_slot_for_row(bag, entry.row) or entry
    if not live or (tonumber(live.bucket) == nil) or (tonumber(live.index) == nil) then
        return false, "item no longer in bag"
    end
    local actor = game.player and game.player() or nil
    local hp_before = (actor and game.stats and game.stats.read) and game.stats.read(actor, 0) or nil
    local ok, err = game.request.use_item(live.bucket, live.index)
    if ok then
        failed_rows[live.row] = nil
        last_use = os.clock()
        eats_count = eats_count + 1
        local row_used = live.row
        local title_used = live.title
        bsx.ui.toast(trim_text(string.format("%s: %s", reason_tag, title_used), 90), { level = "info" })
        p:set_text(status_lbl, trim_text(string.format("Used %s | Auto-eats: %d", title_used, eats_count), 120))
        if hp_before and type(hp_before.current) == "number" then
            local bcur = hp_before.current
            bsx.after(1500, function()
                local act2 = game.player and game.player() or nil
                local hp_after = (act2 and game.stats and game.stats.read) and game.stats.read(act2, 0) or nil
                if hp_after and type(hp_after.current) == "number" then
                    local gained = math.floor((hp_after.current - bcur) / 1000.0 + 0.5)
                    if gained > 0 then
                        config.set("FoodHeals", "r_" .. tostring(row_used), gained)
                        cfg_dirty = true
                    end
                end
                refresh_bag(true)
            end)
        else
            bsx.after(400, function() refresh_bag(true) end)
        end
        return true, nil
    end
    failed_rows[live.row] = os.clock()
    local msg = tostring(err or "cooldown or unusable item")
    bsx.log(string.format("auto_potion_lifesaver: use_item failed row=%s b=%s i=%s: %s",
        tostring(live.row), tostring(live.bucket), tostring(live.index), msg))
    return false, msg
end

local function find_eat_candidate()
    local bag = game.inventory and game.inventory.list and game.inventory.list(512) or nil
    if not bag then return nil end
    if selected_row > 0 and not is_row_in_backoff(selected_row) then
        local chosen = find_live_slot_for_row(bag, selected_row)
        if chosen then return chosen end
    end
    if fallback_next then
        for i = 1, #bag do
            local it = bag[i]
            local row = tonumber(it.row) or 0
            local cnt = tonumber(it.count) or 0
            if row > 0 and cnt > 0 and not is_row_in_backoff(row) then
                local disp = game.item_display_name and game.item_display_name(row) or ""
                local internal = game.item_name and game.item_name(row) or ""
                local info = game.item_info and game.item_info(row) or nil
                local cat_row = info and info.category_row or 0
                local item_type = info and info.item_type or 0
                local cd_ms = info and info.cooldown_ms or 0
                local cat_info = (cat_row > 0 and game.categories and game.categories.info) and game.categories.info(cat_row) or nil
                local cat_name = (cat_info and type(cat_info.name) == "string") and cat_info.name or ""
                local _, is_food_like = classify_item(disp, internal, cat_name, item_type, cd_ms)
                if is_food_like then
                    return make_live_entry(it, disp, internal)
                end
            end
        end
    end
    return nil
end

local function draw_low_hp_border(on)
    bsx.draw.clear()
    if not (on and show_border) then return end
    local sys = bsx.system.info()
    bsx.draw.rect(2, 2, sys.viewport_w - 4, sys.viewport_h - 4, "#D7263DAA", false, 8)
end

p:checkbox("Enable Auto-Eat", enabled, function(v) enabled = (v == true); save_settings() end)
p:same_line()
p:checkbox("Fallback to Next Food", fallback_next, function(v) fallback_next = (v == true); save_settings() end)
p:checkbox("Food & Consumables Only", food_only, function(v) food_only = (v == true); save_settings(); refresh_bag(false) end)
p:same_line()
p:checkbox("Low-HP Crimson Border", show_border, function(v) show_border = (v == true); save_settings(); if not show_border then draw_low_hp_border(false) end end)
p:slider("Eat below HP %", 10, 95, hp_pct_trigger, function(v) hp_pct_trigger = math.floor(v + 0.5); save_settings() end)
p:slider("Eat Cooldown (s)", 1.0, 30.0, cooldown_sec, function(v) cooldown_sec = math.floor(v * 10 + 0.5) / 10; save_settings() end)

bag_listbox = p:listbox("Bag Food & Consumables", { { label = "(press Refresh Bag in world)", category = "Info" } }, { height = 220, searchable = true }, function(idx)
    if idx and bag_items[idx] then
        bag_idx = idx
        selected_row = bag_items[idx].row
        save_settings()
        update_selected_label()
    end
end)

p:button("Refresh Bag", function() refresh_bag(false) end)
p:same_line()
p:button("Eat Selected Now", function()
    if not world_up then
        local ps = game.player_state and game.player_state() or nil
        if ps and ps.world_ready then
            world_up = true
        else
            return bsx.ui.toast("Enter world first", { level = "warn" })
        end
    end
    local bag = game.inventory and game.inventory.list and game.inventory.list(512) or nil
    local want_row = (bag_items[bag_idx] and bag_items[bag_idx].row) or selected_row
    local entry = find_live_slot_for_row(bag, want_row)
    if not entry then return bsx.ui.toast("Selected food not found in live bag", { level = "warn" }) end
    local ok, err = try_use_entry(entry, "Eating")
    if not ok then
        local msg = trim_text("Use item failed: " .. tostring(err or "cooldown or unusable item"), 110)
        p:set_text(status_lbl, msg)
        bsx.ui.toast(msg, { level = "warn" })
    end
end)
p:same_line()
p:button("Reset Stats", function()
    eats_count = 0
    last_use = -999.0
    failed_rows = {}
    p:set_text(status_lbl, string.format("Bag scan: %d item(s) | Auto-eats: 0", #bag_items))
end)

local function on_world_entered()
    world_up = true
    failed_rows = {}
    refresh_bag(false)
end

local function on_world_left()
    world_up = false
    failed_rows = {}
    draw_low_hp_border(false)
end

bsx.on("world_ready", on_world_entered)
bsx.on("save_load", on_world_left)
pcall(bsx.on, "load_request", on_world_left)
bsx.on("title_screen", on_world_left)

bsx.every(250, function()
    if not world_up then
        local ps = game.player_state and game.player_state() or nil
        if ps and ps.world_ready then
            on_world_entered()
        else
            return
        end
    end
    local actor = game.player and game.player() or nil
    if not actor then return end
    local hp = game.stats and game.stats.read and game.stats.read(actor, 0) or nil
    if not hp or (hp.max or 0) <= 0 then draw_low_hp_border(false); return end
    local pct = (hp.current / hp.max) * 100.0
    local low = pct > 0 and pct <= hp_pct_trigger
    draw_low_hp_border(low)
    if enabled and low and (os.clock() - last_use) >= cooldown_sec then
        local cand = find_eat_candidate()
        if cand then
            try_use_entry(cand, string.format("Auto-eat (%.0f%% HP)", pct))
        end
    end
end)
