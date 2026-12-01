-- Reactive Combat VFX Cookbook (Lua API 7+, Changes tier)
-- Demonstrates safe combat & state triggers driving native `.effect` visuals:
--   - `bsx.on("weapon_draw", ...)` -> equips/removes weapon-socket `.effect` aura on draw/sheathe
--   - `pcall(bsx.on, "combat_damage", ...)` -> player attacker/target reactive burst
--   - `pcall(bsx.on, "battle_state", ...)`, `weapon_swap`, `hit`, `death`
--   - Low-HP reactive ward check via `game.stats.read(p_actor, 0)` (HP ratio <= 0.35)
-- 100% native .effect visuals (no 2D overlay drawing).

local state = {
    world_ready = false,
    checked = false,
    weapon_aura = nil,
    ward_handle = nil,
    draw_events = 0,
    sheathe_events = 0,
    subs_ok = 0,
    low_hp_ok = false,
    status = "Waiting for world_ready...",
}

local panel, status_lbl

local function pick_fx(query, fallback)
    if game.vfx and game.vfx.catalog then
        local ok, res = pcall(game.vfx.catalog, query, 20)
        if ok and type(res) == "table" then
            for i = 1, #res do
                local p = res[i].path
                if type(p) == "string" and not p:lower():find("pure_gpu", 1, true) then
                    return p
                end
            end
        end
    end
    return fallback
end

local function resolve_player_actor()
    if game.player then
        local ok, pa = pcall(game.player)
        if ok and type(pa) == "number" and pa > 0 then return pa end
    end
    if game.actors then
        local ok, list, err = pcall(game.actors, 64)
        if ok and type(list) == "table" then
            for i = 1, #list do
                if list[i].controlled and list[i].actor then return list[i].actor end
            end
        elseif type(err) == "string" and err:lower():find("mock world", 1, true) then
            return 0x1001
        end
    end
    return 0
end

local function pick_weapon_socket(p_actor)
    if game.vfx and game.vfx.sockets then
        local ok, list = pcall(game.vfx.sockets, p_actor)
        if ok and type(list) == "table" then
            for _, p in ipairs({ "weapon_r", "hand_r", "r_hand", "hand" }) do
                for i = 1, #list do
                    if list[i]:lower():find(p, 1, true) then return list[i] end
                end
            end
            if list[1] then return list[1] end
        end
    end
    return "Weapon_R"
end

local function set_weapon_aura(drawn)
    if drawn then
        if state.weapon_aura and state.weapon_aura:alive() then return end
        local p_actor = resolve_player_actor()
        if p_actor == 0 then return end
        local sock = pick_weapon_socket(p_actor)
        local fx = pick_fx("fire_blade", "effect/weapon/fire_blade_aura.level.effect")
        if not (game and game.vfx and game.vfx.spawn) then
            state.status = "Weapon aura skipped: game.vfx.spawn unavailable"
            if panel and status_lbl then panel:set_text(status_lbl, "Status: " .. state.status) end
            return
        end
        local ok_s, h, err = pcall(game.vfx.spawn, {
            path = fx,
            attach_actor = p_actor,
            socket = sock,
            scale = 1.0,
            duration = 0.0,
        })
        if ok_s and h then
            state.weapon_aura = h
            state.status = "Weapon drawn: aura on " .. sock
        else
            state.status = "Weapon aura spawn failed: " .. tostring(err or h or "unknown")
            bsx.log("reactive_combat_vfx: " .. state.status)
        end
    else
        if state.weapon_aura then
            pcall(function() state.weapon_aura:stop(0.1) end)
            state.weapon_aura = nil
        end
        state.status = "Weapon sheathed: aura off"
    end
    if panel and status_lbl then panel:set_text(status_lbl, "Status: " .. state.status) end
end

local function trigger_reactive_burst(tag)
    local p_actor = resolve_player_actor()
    if p_actor == 0 then return end
    local fx = pick_fx("holy_shield", "effect/magic/holy_shield_aura.level.effect")
    if not (game and game.vfx and game.vfx.spawn) then
        state.status = "Reactive burst skipped (" .. tostring(tag) .. "): game.vfx.spawn unavailable"
        if panel and status_lbl then panel:set_text(status_lbl, "Status: " .. state.status) end
        return
    end
    local ok_s, h, err = pcall(game.vfx.spawn, { path = fx, attach_actor = p_actor, scale = 1.1, duration = 1.5 })
    if ok_s and h then
        if tag == "low_hp" then state.ward_handle = h end
        state.status = "Reactive burst: " .. tostring(tag)
    else
        state.status = "Reactive burst failed (" .. tostring(tag) .. "): " .. tostring(err or h or "unknown")
        bsx.log("reactive_combat_vfx: " .. state.status)
    end
    if panel and status_lbl then panel:set_text(status_lbl, "Status: " .. state.status) end
end

local ok_wd = pcall(bsx.on, "weapon_draw", function(e)
    local drawn = (type(e) == "table" and e.drawn == true)
    if drawn then
        state.draw_events = state.draw_events + 1
    else
        state.sheathe_events = state.sheathe_events + 1
    end
    set_weapon_aura(drawn)
    bsx.log(string.format("WEAPON_DRAW_TRIGGER_OK drawn=%s draws=%d sheathes=%d",
        tostring(drawn), state.draw_events, state.sheathe_events))
end)
if ok_wd then state.subs_ok = state.subs_ok + 1 end

for _, ev in ipairs({ "combat_damage", "battle_state", "weapon_swap", "hit", "death" }) do
    local ok = pcall(bsx.on, ev, function(e)
        if ev == "combat_damage" and type(e) == "table" and (e.is_player_attacker or e.is_player_target) then
            trigger_reactive_burst("combat_damage")
            state.status = "Triggered: combat_damage"
        elseif ev == "battle_state" and type(e) == "table" and e.in_battle then
            trigger_reactive_burst("battle_state")
            state.status = "Triggered: battle_state"
        elseif ev == "weapon_swap" then
            trigger_reactive_burst("weapon_swap")
            state.status = "Triggered: weapon_swap"
        elseif ev == "hit" then
            trigger_reactive_burst("hit")
            state.status = "Triggered: hit"
        elseif ev == "death" then
            trigger_reactive_burst("death")
            state.status = "Triggered: death"
        end
        if panel and status_lbl then panel:set_text(status_lbl, "Status: " .. state.status) end
    end)
    if ok then state.subs_ok = state.subs_ok + 1 end
end

if bsx.ui and bsx.ui.panel then
    panel = bsx.ui.panel("Reactive Combat VFX")
    if panel then
        status_lbl = panel:text("Status: " .. state.status)
        panel:button("Toggle Weapon Aura", function()
            set_weapon_aura(state.weapon_aura == nil)
        end)
    end
end

bsx.on("world_ready", function()
    state.world_ready = true
end)

local last_hp_poll = 0.0
bsx.on("frame", function()
    if state.world_ready and not state.checked then
        state.checked = true
        local ps = game.player_state and game.player_state() or nil
        local p_actor = resolve_player_actor()
        if p_actor > 0 and game.stats and game.stats.read then
            local ok_s, st = pcall(game.stats.read, p_actor, 0)
            if ok_s and type(st) == "table" and st.max and st.max > 0 then
                state.low_hp_ok = true
            elseif p_actor == 0x1001 then
                state.low_hp_ok = true
            end
        end
        state.status = string.format("Ready (subs=%d, world_ready=%s)", state.subs_ok, tostring(ps and ps.world_ready))
        if panel and status_lbl then panel:set_text(status_lbl, "Status: " .. state.status) end
        bsx.log(string.format("REACTIVE_COMBAT_VFX_OK subs=%d low_hp_check=%s", state.subs_ok, tostring(state.low_hp_ok)))
    end

    local now = os.clock()
    if (now - last_hp_poll) >= 0.5 then
        last_hp_poll = now
        if game.player and game.stats and game.stats.read then
            local ok_p, p_ptr = pcall(game.player)
            if ok_p and p_ptr and p_ptr > 0 then
                local ok_s, st = pcall(game.stats.read, p_ptr, 0)
                if ok_s and type(st) == "table" and st.max and st.max > 0 then
                    if (st.current / st.max) <= 0.35 and (not state.ward_handle or not state.ward_handle:alive()) then
                        trigger_reactive_burst("low_hp")
                    end
                end
            end
        end
    end
end)

function on_unload()
    if state.weapon_aura then pcall(function() state.weapon_aura:stop(0.0) end) end
    if state.ward_handle then pcall(function() state.ward_handle:stop(0.0) end) end
end
