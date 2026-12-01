-- World Inspector: safe-tier Lua API 4 read-only overlay panel with actor names, target picker, co-save, and bus.

local function clamp(value, low, high)
    if type(value) ~= "number" or value ~= value then return low end
    if value < low then return low end
    if value > high then return high end
    return value
end

local function clamp_text(text)
    local s = tostring(text or ""):gsub("%z", " ")
    if #s <= 127 then return s end
    return string.sub(s, 1, 124) .. "..."
end

local function pack_combo_items(list, fallback)
    local out = {}
    local bytes = 0
    for i = 1, #list do
        local s = tostring(list[i] or ""):gsub("%z", " ")
        if #s > 28 then s = string.sub(s, 1, 25) .. "..." end
        if #s > 0 and (bytes + #s + 1) <= 250 then
            out[#out + 1] = s
            bytes = bytes + #s + 1
        end
        if #out >= 8 then break end
    end
    if #out == 0 then
        out[1] = fallback or "(none)"
    end
    return out
end

local refresh_seconds = clamp(config.float("Inspector", "RefreshSeconds", 1.5), 0.25, 10.0)
local max_actors = math.floor(clamp(config.int("Inspector", "MaxActors", 32), 4, 64))
local auto_refresh = config.bool("Inspector", "AutoRefresh", true)
local alive_only = config.bool("Inspector", "AliveOnly", true)
local hide_objects = config.bool("Inspector", "HideObjects", true)
local mini_hud = config.bool("Inspector", "MiniHud", false)

local SORT_LABELS = { "Distance", "Name", "Row", "Kind" }
local PAGE_SIZE = 8
local sort_mode = 1
local filter_text = "all"
local world_ready = false
local logged_panel = false
local logged_ready = false

local all_target_candidates = {}
local target_page = 1
local target_candidates = {}
local target_labels = { "(no target actor)" }
local selected_target_key = nil
local selected_target_idx = 1
local last_locked = nil
local last_lock_seq = 0
local hud_panel = nil
local hud_pos_id = nil
local hud_target_id = nil

local last_summary = {
    world_ready = false,
    actor_count = 0,
    total_actors = 0,
    sort = SORT_LABELS[sort_mode],
    filter = filter_text,
    zone = "waiting",
    time = "--:--",
    weather = "unknown",
}

local panel = bsx.ui.panel("World Inspector")
local status_id = panel:text("Waiting for world...")

local player_id = panel:text("Player: waiting for world")
local hp_bar_id = panel:progress(0.0, "HP: -- / --")
local env_id = panel:text("Zone/Time/Weather: --")
panel:separator()
local actors_bar_id = panel:progress(0.0, "Actors: 0")
local locked_target_id = panel:text("Lock-On: none")
local sort_combo_id
local filter_input_id
local alive_cb_id
local hide_obj_cb_id
local auto_cb_id
local target_combo_id
local selected_info_id
local top_actors_id

local function save_pref(key, value)
    bsx.save.set(key, value)
end

local function load_prefs()
    local saved_sort = bsx.save.get("wi.sort")
    if type(saved_sort) == "number" and saved_sort >= 1 and saved_sort <= #SORT_LABELS then
        sort_mode = math.floor(saved_sort)
        panel:set_value(sort_combo_id, sort_mode)
    end
    local saved_filter = bsx.save.get("wi.filter")
    if type(saved_filter) == "string" and #saved_filter > 0 and #saved_filter <= 32 then
        filter_text = saved_filter
        panel:set_value(filter_input_id, filter_text)
    end
    local saved_auto = bsx.save.get("wi.auto")
    if type(saved_auto) == "number" then
        auto_refresh = saved_auto ~= 0
        panel:set_value(auto_cb_id, auto_refresh)
    end
    local saved_alive = bsx.save.get("wi.alive")
    if type(saved_alive) == "number" then
        alive_only = saved_alive ~= 0
        panel:set_value(alive_cb_id, alive_only)
    end
    local saved_hide = bsx.save.get("wi.hide_obj")
    if type(saved_hide) == "number" then
        hide_objects = saved_hide ~= 0
        panel:set_value(hide_obj_cb_id, hide_objects)
    end
end

local function is_gimmick_object(actor)
    if actor.controlled then return false end
    local cname = tostring(actor.character_name or "")
    if string.find(cname, "^Object_Gimmick") ~= nil then return true end
    return actor.faction == 65535 and actor.character_row == 6503
end

local function actor_display_name(a)
    if type(a.display_name) == "string" and #a.display_name > 0 then
        return a.display_name
    end
    if type(a.character_name) == "string" and #a.character_name > 0 then
        return a.character_name
    end
    if a.character_row ~= nil then
        return "row=" .. tostring(a.character_row)
    end
    return tostring(a.kind or "actor")
end

local function matches_filter(actor)
    if alive_only and actor.dead == true then
        return false
    end
    if hide_objects and is_gimmick_object(actor) then
        return false
    end
    local q = string.lower(filter_text):gsub("^%s+", ""):gsub("%s+$", "")
    if q == "" or q == "all" or q == "*" then return true end
    local kind = string.lower(tostring(actor.kind or "other"))
    local dname = string.lower(tostring(actor.display_name or ""))
    local cname = string.lower(tostring(actor.character_name or ""))
    local row = tostring(actor.character_row or "")
    return string.find(dname, q, 1, true) ~= nil
        or string.find(cname, q, 1, true) ~= nil
        or string.find(kind, q, 1, true) ~= nil
        or row == q
end

local function sort_actors(list)
    local copy = {}
    for i = 1, #list do
        if matches_filter(list[i]) then
            copy[#copy + 1] = list[i]
        end
    end
    table.sort(copy, function(a, b)
        if sort_mode == 2 then
            local na, nb = string.lower(actor_display_name(a)), string.lower(actor_display_name(b))
            if na ~= nb then return na < nb end
        elseif sort_mode == 3 then
            local ra, rb = a.character_row or 0, b.character_row or 0
            if ra ~= rb then return ra < rb end
        elseif sort_mode == 4 then
            local ka, kb = tostring(a.kind or ""), tostring(b.kind or "")
            if ka ~= kb then return ka < kb end
        end
        return (a.distance or math.huge) < (b.distance or math.huge)
    end)
    return copy
end

local function update_selected_info()
    local target = target_candidates[selected_target_idx]
    local total = #all_target_candidates
    local total_pages = math.max(1, math.ceil(total / PAGE_SIZE))
    if not target then
        panel:set_text(selected_info_id, clamp_text(string.format("Page %d/%d (%d targets): none",
            target_page, total_pages, total)))
        return
    end
    local hp_text = "--"
    if target.actor then
        local st = game.stats.read(target.actor, 0)
        if st and st.max then
            hp_text = string.format("%d/%d", st.current or 0, st.max)
        end
    end
    local alive_str = target.dead == true and "dead" or "alive"
    local fac = target.faction ~= nil and (" fac=" .. tostring(target.faction)) or ""
    panel:set_text(selected_info_id, clamp_text(string.format("[P%d/%d] %s | r=%s | %.1fm | HP %s | %s%s",
        target_page,
        total_pages,
        actor_display_name(target),
        tostring(target.character_row or "?"),
        target.distance or 0.0,
        hp_text,
        alive_str,
        fac)))
end

local function apply_target_page(page_num, keep_selected_key)
    local total = #all_target_candidates
    local total_pages = math.max(1, math.ceil(total / PAGE_SIZE))
    if keep_selected_key then
        for i = 1, total do
            if all_target_candidates[i].key == keep_selected_key then
                target_page = math.floor((i - 1) / PAGE_SIZE) + 1
                break
            end
        end
    else
        target_page = math.max(1, math.min(total_pages, math.floor(page_num or 1)))
    end
    target_page = math.max(1, math.min(total_pages, target_page))
    local start_i = (target_page - 1) * PAGE_SIZE + 1
    local end_i = math.min(total, start_i + PAGE_SIZE - 1)
    local slice = {}
    local raw_labels = {}
    for i = start_i, end_i do
        local a = all_target_candidates[i]
        slice[#slice + 1] = a
        local nm = actor_display_name(a)
        if #nm > 16 then nm = string.sub(nm, 1, 13) .. "..." end
        raw_labels[#raw_labels + 1] = string.format("#%d %s (%.0fm)", i, nm, a.distance or 0.0)
    end
    local packed = pack_combo_items(raw_labels, "(no target actor)")
    target_candidates = {}
    for i = 1, math.min(#slice, #packed) do
        target_candidates[i] = slice[i]
    end
    target_labels = packed
    local new_idx = 1
    if selected_target_key then
        for i = 1, #target_candidates do
            if target_candidates[i].key == selected_target_key then
                new_idx = i
                break
            end
        end
    end
    selected_target_idx = math.max(1, math.min(new_idx, #target_labels))
    if target_candidates[selected_target_idx] then
        selected_target_key = target_candidates[selected_target_idx].key
    elseif #target_candidates == 0 then
        selected_target_key = nil
    end
    panel:set_items(target_combo_id, target_labels, selected_target_idx)
    update_selected_info()
end

local function refresh(log_actors)
    local pstate, why_ps = game.player_state()
    local pos = game.player_position()
    local tm = game.time()
    local w = game.weather()
    local actors, why_a = game.actors(max_actors)

    local zone_label = "open"
    if pstate then
        if pstate.in_town then
            zone_label = "town"
        elseif pstate.in_safe_zone then
            zone_label = "safe"
        elseif pstate.in_battle then
            zone_label = "combat"
        end
    elseif why_ps then
        zone_label = why_ps
    end

    local time_label = tm and string.format("D%d %02d:%02d", tm.day or 0, tm.hour or 0, tm.minute or 0) or "--:--"
    local weather_label = "unknown"
    if w then
        local base = string.format("r=%.2f s=%.2f", w.rain_base or 0, w.snow_base or 0)
        if w.override_count and w.override_count > 0 then
            weather_label = string.format("%s ovr=%d p=%.2f c=%.2f", base, w.override_count, w.precipitation or 0, w.cloudiness or 0)
        else
            weather_label = base
        end
    end

    if pos then
        local yaw = pos.yaw_deg and string.format(" yaw=%.0f", pos.yaw_deg) or ""
        local pname = (pstate and (pstate.display_name or pstate.character_name)) or ("row=" .. tostring(pstate and pstate.character_row or "?"))
        panel:set_text(player_id, clamp_text(string.format("%s | (%.1f, %.1f, %.1f)%s",
            tostring(pname), pos.x, pos.y, pos.z, yaw)))
    else
        panel:set_text(player_id, clamp_text("Player: waiting (" .. tostring(why_ps or "no pos") .. ")"))
    end
    panel:set_text(env_id, clamp_text(string.format("Zone=%s | %s | %s", zone_label, time_label, weather_label)))

    local lock_line = "Lock-On: none"
    local lt = game.world and game.world.target and game.world.target() or nil
    if lt and lt.actor_key and lt.actor_key ~= 0 then
        last_locked = lt
        local nm = lt.actor and actor_display_name(lt.actor) or string.format("key=%u", lt.actor_key)
        local hp_s = ""
        if lt.actor and lt.actor.actor then
            local lst = game.stats.read(lt.actor.actor, 0)
            if lst and lst.max then
                hp_s = string.format(" HP %d/%d", lst.current or 0, lst.max)
            end
        end
        lock_line = clamp_text(string.format("Lock-On: %s%s (#%u)", nm, hp_s, lt.actor_key))
    else
        last_locked = nil
    end
    panel:set_text(locked_target_id, lock_line)
    if hud_panel and hud_panel:active() then
        local pos_s = pos and string.format("(%.0f, %.0f, %.0f) | %s", pos.x, pos.y, pos.z, zone_label) or ("Zone: " .. zone_label)
        hud_panel:set_text(hud_pos_id, clamp_text(pos_s))
        hud_panel:set_text(hud_target_id, lock_line)
    end

    local player_actor = game.player()
    if actors then
        for i = 1, #actors do
            if actors[i].controlled then
                player_actor = actors[i].actor
                break
            end
        end
    end
    if player_actor then
        local st = game.stats.read(player_actor, 0)
        if st then
            local frac = (st.max and st.max > 0) and (st.current / st.max) or 0.0
            panel:set_value(hp_bar_id, clamp(frac, 0.0, 1.0))
            panel:set_text(hp_bar_id, clamp_text(string.format("HP: %d / %d", st.current, st.max)))
        else
            panel:set_value(hp_bar_id, 0.0)
            panel:set_text(hp_bar_id, "HP: unavailable")
        end
    end

    if not actors then
        all_target_candidates = {}
        target_page = 1
        target_candidates = {}
        target_labels = { "(no target actor)" }
        selected_target_idx = 1
        panel:set_items(target_combo_id, target_labels, 1)
        panel:set_text(status_id, clamp_text("Snapshots waiting: " .. tostring(why_a)))
        panel:set_value(actors_bar_id, 0.0)
        panel:set_text(actors_bar_id, "Actors: unavailable")
        panel:set_text(selected_info_id, "Selected: waiting for SnapshotProvider=1")
        panel:set_text(top_actors_id, "Top: waiting for SnapshotProvider=1")
        last_summary = {
            world_ready = world_ready,
            actor_count = 0,
            total_actors = 0,
            sort = SORT_LABELS[sort_mode],
            filter = filter_text,
            zone = zone_label,
            time = time_label,
            weather = weather_label,
        }
        return
    end

    local total = actors.total or #actors
    local sorted = sort_actors(actors)
    all_target_candidates = {}
    for i = 1, #sorted do
        local a = sorted[i]
        if not a.controlled and type(a.x) == "number" and type(a.y) == "number" and type(a.z) == "number" then
            all_target_candidates[#all_target_candidates + 1] = a
        end
    end
    if lt and lt.actor_key and lt.actor_key ~= 0 and lt.sequence ~= last_lock_seq then
        last_lock_seq = lt.sequence or 0
        for i = 1, #all_target_candidates do
            if all_target_candidates[i].key == lt.actor_key then
                selected_target_key = lt.actor_key
                break
            end
        end
    end
    apply_target_page(target_page, selected_target_key)

    panel:set_text(status_id, clamp_text(string.format("Live: %d shown (%d total) | dev=%s",
        #sorted, total, tostring(bsx.dev_mode))))
    panel:set_value(actors_bar_id, clamp(#actors / math.max(1, max_actors), 0.0, 1.0))
    panel:set_text(actors_bar_id, clamp_text(string.format("Actors: %d captured / %d total", #actors, total)))

    local parts = {}
    local limit = math.min(3, #sorted)
    for i = 1, limit do
        local a = sorted[i]
        local nm = actor_display_name(a)
        if #nm > 18 then nm = string.sub(nm, 1, 15) .. "..." end
        parts[#parts + 1] = string.format("#%d %s %.0fm", i, nm, a.distance or 0.0)
    end
    panel:set_text(top_actors_id, clamp_text(#parts > 0 and table.concat(parts, " | ") or "No actors match filter"))

    last_summary = {
        world_ready = world_ready,
        actor_count = #sorted,
        total_actors = total,
        sort = SORT_LABELS[sort_mode],
        filter = filter_text,
        zone = zone_label,
        time = time_label,
        weather = weather_label,
    }

    if world_ready and not logged_ready then
        logged_ready = true
        bsx.log(string.format("WORLD_INSPECTOR_READY actors=%d total=%d zone=%s time=%s weather=%s",
            #actors, total, zone_label, time_label, weather_label))
    end

    if log_actors then
        local all_lines = {}
        for i = 1, math.min(10, #sorted) do
            local a = sorted[i]
            all_lines[#all_lines + 1] = string.format("#%d %s (r=%s d=%.1f)",
                i, actor_display_name(a), tostring(a.character_row or "?"), a.distance or 0.0)
        end
        bsx.log(string.format("world_inspector: shown=%d total=%d sort=%s filter=%s [%s]",
            #sorted, total, SORT_LABELS[sort_mode], filter_text, table.concat(all_lines, "; ")))
    end
end

local function apply_mini_hud(enabled)
    mini_hud = enabled == true
    if mini_hud then
        if (not hud_panel or not hud_panel:active()) and bsx.ui and bsx.ui.hud then
            hud_panel = bsx.ui.hud("World HUD", { alpha = 0.65, x = 24, y = 128 })
            hud_pos_id = hud_panel:text("Pos: waiting")
            hud_target_id = hud_panel:text("Lock-On: none")
        end
        if world_ready then refresh(false) end
        panel:set_text(status_id, "Mini HUD: ON")
    else
        if hud_panel then
            pcall(function() hud_panel:remove() end)
            hud_panel = nil
            hud_pos_id = nil
            hud_target_id = nil
        end
        panel:set_text(status_id, "Mini HUD: OFF")
    end
end

local function send_actor_stat(delta, label)
    local t = target_candidates[selected_target_idx]
    local key = t and t.key or (last_locked and last_locked.actor_key) or nil
    local name = t and actor_display_name(t) or (last_locked and last_locked.actor and actor_display_name(last_locked.actor)) or tostring(key or "?")
    if not key or key == 0 then
        panel:set_text(status_id, "No target actor selected or locked")
        return bsx.log("world_inspector: " .. label .. " skipped (no actor)")
    end
    local ok, res = bsx.bus.call("world_controller.actor_stat", {
        key = key,
        stat_id = 0,
        delta = delta,
    })
    if ok and type(res) == "table" and res.ok then
        local msg = string.format("%s %s (%+d)", label, name, delta)
        panel:set_text(status_id, clamp_text(msg))
        bsx.log("world_inspector: " .. msg)
        bsx.after(120, function() refresh(false) end)
    else
        local reason = (type(res) == "table" and res.reason) or res or "world_controller required"
        local msg = string.format("%s blocked: %s", label, tostring(reason))
        panel:set_text(status_id, clamp_text(msg))
        bsx.log("world_inspector: " .. msg)
    end
end

panel:checkbox("Mini HUD", mini_hud, function(checked)
    apply_mini_hud(checked)
end)

sort_combo_id = panel:combo("Sort by", SORT_LABELS, sort_mode, function(idx)
    sort_mode = idx
    save_pref("wi.sort", sort_mode)
    refresh(false)
end)

filter_input_id = panel:input_text("Filter name/row", filter_text, function(text)
    filter_text = text ~= "" and text or "all"
    save_pref("wi.filter", filter_text)
    refresh(false)
end)

alive_cb_id = panel:checkbox("Alive only", alive_only, function(checked)
    alive_only = checked
    save_pref("wi.alive", checked and 1 or 0)
    refresh(false)
end)
panel:same_line()
hide_obj_cb_id = panel:checkbox("Hide Objects", hide_objects, function(checked)
    hide_objects = checked
    save_pref("wi.hide_obj", checked and 1 or 0)
    refresh(false)
end)
panel:same_line()
auto_cb_id = panel:checkbox("Auto refresh", auto_refresh, function(checked)
    auto_refresh = checked
    save_pref("wi.auto", checked and 1 or 0)
end)

target_combo_id = panel:combo("Target Actor", target_labels, 1, function(idx)
    selected_target_idx = idx
    local target = target_candidates[idx]
    selected_target_key = target and target.key or nil
    update_selected_info()
end)

selected_info_id = panel:text("Selected: waiting")

panel:button("< Prev", function()
    selected_target_key = nil
    local total_pages = math.max(1, math.ceil(#all_target_candidates / PAGE_SIZE))
    apply_target_page(target_page <= 1 and total_pages or (target_page - 1), false)
end)
panel:same_line()
panel:button("Next >", function()
    selected_target_key = nil
    local total_pages = math.max(1, math.ceil(#all_target_candidates / PAGE_SIZE))
    apply_target_page(target_page >= total_pages and 1 or (target_page + 1), false)
end)
panel:same_line()
panel:button("TP to Selected", function()
    local target = target_candidates[selected_target_idx]
    if not target then
        panel:set_text(status_id, "No target actor selected")
        return bsx.log("world_inspector: TP to Selected skipped (no target)")
    end
    local label = string.format("%s r=%s", actor_display_name(target), tostring(target.character_row or "?"))
    bsx.bus.emit("world_controller.teleport_request", {
        x = target.x,
        y = target.y + 1.5,
        z = target.z,
        yaw_deg = target.yaw_deg,
        label = label,
    })
    local has_ctrl, st = bsx.bus.call("world_controller.state")
    if not has_ctrl then
        local msg = "World Controller not active; enable it to teleport"
        panel:set_text(status_id, clamp_text(msg))
        if bsx.ui and bsx.ui.toast then bsx.ui.toast(msg, { level = "warn", duration_ms = 2600 }) end
    elseif type(st) == "table" and st.allow_bus_teleports == false then
        local msg = "Allow Bus Teleports is OFF in World Controller"
        panel:set_text(status_id, clamp_text(msg))
        if bsx.ui and bsx.ui.toast then bsx.ui.toast(msg, { level = "warn", duration_ms = 2600 }) end
    else
        panel:set_text(status_id, clamp_text("Requested teleport to " .. label))
    end
    bsx.log(string.format("world_inspector: requested teleport to %s (%.1f, %.1f, %.1f)",
        label, target.x, target.y + 1.5, target.z))
end)
panel:button("Heal +5k", function() send_actor_stat(5000, "Heal") end)
panel:same_line()
panel:button("Dmg -5k", function() send_actor_stat(-5000, "Damage") end)
panel:same_line()
panel:button("Kill Target", function() send_actor_stat(-999999, "Kill") end)
panel:button("Refresh", function()
    refresh(false)
    bsx.bus.emit("world_inspector.snapshot", last_summary)
end)
panel:same_line()
panel:button("Log Actors", function()
    refresh(true)
    bsx.bus.emit("world_inspector.snapshot", last_summary)
end)
top_actors_id = panel:text("Top: waiting")

bsx.bus.on("world_controller.teleport_result", function(res)
    if type(res) ~= "table" then return end
    if res.ok then
        panel:set_text(status_id, clamp_text("Teleported to " .. tostring(res.label or "target")))
    else
        local msg = tostring(res.reason or "Teleport failed")
        panel:set_text(status_id, clamp_text(msg))
        if bsx.ui and bsx.ui.toast then bsx.ui.toast(clamp_text(msg), { level = "warn", duration_ms = 2600 }) end
    end
end)

bsx.bus.provide("world_inspector.summary", function()
    return last_summary
end)

local function on_world_entered()
    if world_ready then return end
    world_ready = true
    load_prefs()
    if mini_hud then apply_mini_hud(true) end
    refresh(false)
    bsx.bus.emit("world_inspector.snapshot", last_summary)
end

local function sync_world_ready()
    if world_ready then return end
    local ps = game.player_state()
    if ps and ps.world_ready then
        on_world_entered()
    end
end

bsx.on("world_ready", on_world_entered)
bsx.on("save_load", function()
    world_ready = false
    logged_ready = false
    all_target_candidates = {}
    target_page = 1
    target_candidates = {}
    selected_target_key = nil
end)
pcall(bsx.on, "title_screen", function()
    world_ready = false
    logged_ready = false
    all_target_candidates = {}
    target_page = 1
    target_candidates = {}
    selected_target_key = nil
end)

local last_poll = 0
bsx.on("frame", function()
    if not logged_panel then
        logged_panel = true
        bsx.log("world_inspector: panel active dev=" .. tostring(bsx.dev_mode))
    end
    sync_world_ready()
    if world_ready and not logged_ready then
        refresh(false)
    end
    if not auto_refresh or not world_ready then return end
    local now = os.clock()
    if now - last_poll >= refresh_seconds then
        last_poll = now
        refresh(false)
    end
end)
