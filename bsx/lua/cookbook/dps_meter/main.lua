-- Combat Meter, Floating Combat Text (FCT) & Custom 3D Enemy Nameplates (Safe tier, Lua API 8+)
local T = require("themes")

local clamp, fmt_num, trim_text, tidy_name = T.clamp, T.fmt_num, T.trim_text, T.tidy_name
local parse_hex, to_hex, scale_alpha, lerp_hex, rgba_tbl = T.parse_hex, T.to_hex, T.scale_alpha, T.lerp_hex, T.rgba_tbl
local is_non_combat_prop, is_passive_wildlife, is_internal_buff = T.is_non_combat_prop, T.is_passive_wildlife, T.is_internal_buff

local FCT_STYLES, FONT_LABELS, FONT_NAMES = T.FCT_STYLES, T.FONT_LABELS, T.FONT_NAMES
local OUTLINE_LABELS, OUTLINE_NAMES = T.OUTLINE_LABELS, T.OUTLINE_NAMES
local FILTER_LABELS, BAR_STYLE_LABELS = T.FILTER_LABELS, T.BAR_STYLE_LABELS
local NAME_POS_LABELS, ALIGN_LABELS = T.NAME_POS_LABELS, T.ALIGN_LABELS
local HP_FMT_LABELS, HP_POS_LABELS = T.HP_FMT_LABELS, T.HP_POS_LABELS
local DEBUFF_POS_LABELS, DEBUFF_STYLE_LABELS = T.DEBUFF_POS_LABELS, T.DEBUFF_STYLE_LABELS
local PRESET_LABELS, PRESETS = T.PRESET_LABELS, T.PRESETS

local cfg = T.load_cfg(config)
local cfg_dirty = false
local function flush_cfg(force)
    if not force and not cfg_dirty then return end
    cfg_dirty = false
    pcall(T.save_cfg, config, cfg)
end
local function save_cfg(immediate)
    if immediate then
        flush_cfg(true)
    else
        cfg_dirty = true
    end
end
if bsx.every then bsx.every(350, function() flush_cfg(false) end) end
function on_unload()
    flush_cfg(false)
end

-- Runtime Combat & Nameplate State
local dmg_out, fight_dmg_out, dmg_in, hits_out, heavy_out, kills, peak_hit = 0, 0, 0, 0, 0, 0, 0
local in_fight, fight_start, last_activity = false, 0.0, 0.0
local dps_ring, floaters, recent_hits = {}, {}, {}
local char_name_cache, buff_name_cache, aggro_cache, fac_ag_cache, plate_state = {}, {}, {}, {}, {}
local active_cands, last_actor_names, latest_near_names, near_names = {}, {}, {}, {}
local excl_entries, excl_lower = T.parse_exclusions(cfg.np_exclude_names)
local excl_draft, excl_sel, near_sel = "", 1, 1
local last_poll_t, last_frame_t = -10.0, os.clock()
local combo_total, combo_ts = 0, 0.0

local diag = {
    world = false, total_actors = 0, near = 0, cands = 0, shown = 0,
    stats_ok = 0, stats_fail = 0, last_err = "none", near_dbg = "--", cam = "--", tgt_key = 0, pfac = -1,
    map_open = false, menu_open = false, cutscene = false, suppressed = false, menu_scale = 1.0,
}

-- Panels (3 total, well within BSX.Lua.UI/5 4-panel & 128-widget limits)
local hud = bsx.ui.panel("Combat Meter", { hud = true, open = cfg.hud_pinned })
hud:set_theme({ accent = "#E03131", header = "#1C1E26", child_bg = "#0E1016CC", border = "#3A3E4C" })
local hud_l1 = hud:text("IDLE | DPS: 0 | 5s: 0 | 0.0s")
local hud_l2 = hud:text("Dmg: 0 | Peak: 0 | Hits: 0 | Kills: 0")

local panel = bsx.ui.panel("Combat Text & Nameplates")
panel:set_theme({ accent = "#E03131", header = "#1C1E26", child_bg = "#12141B", border = "#323644" })
local panel_summary = panel:text("IDLE | DPS: 0 | Peak: 0 | Kills: 0")

local cpanel = bsx.ui.panel("Nameplate Colors & Themes")
cpanel:set_theme({ accent = "#E03131", header = "#1C1E26", child_bg = "#12141B", border = "#323644" })

local function rolling_5s_dps(now)
    local cutoff = now - 5.0
    local sum, keep = 0, {}
    for i = 1, #dps_ring do
        local e = dps_ring[i]
        if e.t >= cutoff then
            sum = sum + e.a
            keep[#keep + 1] = e
        end
    end
    dps_ring = keep
    return sum / 5.0
end

local function reset_combat()
    dmg_out, fight_dmg_out, dmg_in, hits_out, heavy_out, kills, peak_hit = 0, 0, 0, 0, 0, 0, 0
    in_fight, fight_start, last_activity = false, 0.0, 0.0
    dps_ring, floaters, combo_total, combo_ts = {}, {}, 0, 0.0
    hud:set_text(hud_l1, "IDLE | DPS: 0 | 5s: 0 | 0.0s")
    hud:set_text(hud_l2, "Dmg: 0 | Peak: 0 | Hits: 0 | Kills: 0")
    panel:set_text(panel_summary, "IDLE | DPS: 0 | Peak: 0 | Kills: 0")
end

local function avg_out_hit()
    if hits_out <= 0 then return 100 end
    return math.max(10, dmg_out / hits_out)
end

local function spawn_floater(kind, amt, is_crit, target_key, label_override)
    if not cfg.fct_enabled or cfg.fct_style == 6 or diag.suppressed then return end
    local now = os.clock()
    if cfg.merge_rapid and not label_override then
        for i = #floaters, math.max(1, #floaters - 8), -1 do
            local f = floaters[i]
            if f.kind == kind and f.target_key == target_key and (now - f.t0) <= 0.18 then
                f.amt = f.amt + amt
                f.crit = f.crit or is_crit
                f.text = (kind == "heal" and "+" or (kind == "in" and "-" or "")) .. fmt_num(f.amt) .. (f.crit and "!" or "")
                f.t0 = now
                return
            end
        end
    end
    local wx, wy, wz = nil, nil, nil
    if target_key and target_key > 0 then
        local st = plate_state[target_key]
        if st and st.wx then wx, wy, wz = st.wx, st.wy + cfg.np_head_offset * 0.85, st.wz end
    end
    local idx = (#floaters % 7) - 3
    floaters[#floaters + 1] = {
        kind = kind, amt = amt, crit = is_crit, target_key = target_key or 0,
        text = label_override or ((kind == "heal" and "+" or (kind == "in" and "-" or "")) .. fmt_num(amt) .. (is_crit and "!" or "")),
        t0 = now, jx = idx * 14, ang = (idx * 0.48) - 1.57, wx = wx, wy = wy, wz = wz
    }
    if #floaters > 48 then table.remove(floaters, 1) end
end

-- Widget refs for syncing preset & exclusion changes
local w_bar_style, w_width, w_height, w_border, w_non_tgt, w_outline, w_name_bg
local w_excl_in, w_excl_list, w_near_list
local c_out, c_crit, c_in, c_heal, c_nphp, c_npneu, c_npag, c_nplow, c_nptgt, c_npbrd, c_nptrail, c_npbg, c_npbackdrop, c_npname, c_nptext

local function sync_excl_ui()
    excl_entries, excl_lower = T.parse_exclusions(cfg.np_exclude_names)
    if #excl_entries == 0 then
        excl_sel = 1
        if w_excl_list then panel:set_items(w_excl_list, { "(no excluded names)" }, 1) end
    else
        excl_sel = math.max(1, math.min(excl_sel, #excl_entries))
        if w_excl_list then panel:set_items(w_excl_list, excl_entries, excl_sel) end
    end
end

local function refresh_near_ui()
    local items = {}
    for i = 1, #latest_near_names do
        if not T.matches_exclusion(excl_lower, latest_near_names[i], nil) then
            items[#items + 1] = latest_near_names[i]
        end
    end
    near_names = items
    near_sel = 1
    if w_near_list then
        panel:set_items(w_near_list, (#near_names > 0) and near_names or { "(none nearby)" }, 1)
    end
end

local function apply_excl_add(raw_name)
    local next_raw, added = T.add_exclusion(cfg.np_exclude_names, raw_name)
    if not added then
        bsx.ui.toast("Enter a new non-empty name to exclude", { level = "warn" })
        return false
    end
    cfg.np_exclude_names = next_raw
    sync_excl_ui()
    refresh_near_ui()
    last_poll_t = -10.0
    save_cfg(true)
    bsx.ui.toast("Excluded nameplate: " .. tostring(excl_entries[#excl_entries] or raw_name), { level = "ok" })
    return true
end

local function apply_preset(idx, include_layout)
    local p = PRESETS[idx]
    if not p then return end
    cfg.preset = idx
    cfg.col_out, cfg.col_crit, cfg.col_in, cfg.col_heal = p.out, p.crit, p.inc, p.heal
    cfg.col_nphp, cfg.col_npneu, cfg.col_npag, cfg.col_nplow = p.hp, p.neutral, p.ag, p.low
    cfg.col_nptgt, cfg.col_npbrd, cfg.col_nptrail, cfg.col_npbg = p.tgt, p.brd, p.trail, p.bg
    cfg.col_npbackdrop, cfg.col_npname, cfg.col_nptext = p.backdrop, p.name, p.hptxt

    cpanel:set_value(c_out, rgba_tbl(cfg.col_out)); cpanel:set_value(c_crit, rgba_tbl(cfg.col_crit))
    cpanel:set_value(c_in, rgba_tbl(cfg.col_in)); cpanel:set_value(c_heal, rgba_tbl(cfg.col_heal))
    cpanel:set_value(c_nphp, rgba_tbl(cfg.col_nphp)); cpanel:set_value(c_npneu, rgba_tbl(cfg.col_npneu))
    cpanel:set_value(c_npag, rgba_tbl(cfg.col_npag)); cpanel:set_value(c_nplow, rgba_tbl(cfg.col_nplow))
    cpanel:set_value(c_nptgt, rgba_tbl(cfg.col_nptgt)); cpanel:set_value(c_npbrd, rgba_tbl(cfg.col_npbrd))
    cpanel:set_value(c_nptrail, rgba_tbl(cfg.col_nptrail)); cpanel:set_value(c_npbg, rgba_tbl(cfg.col_npbg))
    cpanel:set_value(c_npbackdrop, rgba_tbl(cfg.col_npbackdrop))
    cpanel:set_value(c_npname, rgba_tbl(cfg.col_npname)); cpanel:set_value(c_nptext, rgba_tbl(cfg.col_nptext))

    if include_layout then
        cfg.np_bar_style = p.bar_style
        cfg.np_border = p.border
        cfg.np_height = p.height
        cfg.np_width = p.width
        cfg.np_outline = p.outline
        cfg.np_name_bg = p.name_bg
        cfg.np_non_target_opacity = p.non_tgt
        if w_bar_style then panel:set_value(w_bar_style, cfg.np_bar_style) end
        if w_width then panel:set_value(w_width, cfg.np_width) end
        if w_height then panel:set_value(w_height, cfg.np_height) end
        if w_border then panel:set_value(w_border, cfg.np_border) end
        if w_non_tgt then panel:set_value(w_non_tgt, cfg.np_non_target_opacity) end
        if w_outline then panel:set_value(w_outline, cfg.np_outline) end
        if w_name_bg then panel:set_value(w_name_bg, cfg.np_name_bg) end
    end
    save_cfg()
end

-- Panel 2: Main Settings & Layout (~96 widgets total)
panel:begin_tab_bar("dps_tabs")

-- Tab 1: Nameplates & Visibility
panel:tab("Nameplates")
panel:checkbox("Enemy Nameplates", cfg.np_enabled, function(v) cfg.np_enabled = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("Live Preview Plates", cfg.np_preview, function(v) cfg.np_preview = (v == true); save_cfg() end)
panel:checkbox("Hide on World Map", cfg.np_hide_map, function(v) cfg.np_hide_map = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("Hide on Pause/Menus", cfg.np_hide_menus, function(v) cfg.np_hide_menus = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("Hide in Cutscenes", cfg.np_hide_cutscenes, function(v) cfg.np_hide_cutscenes = (v == true); save_cfg() end)
panel:combo("Show Bars For", FILTER_LABELS, cfg.np_filter, function(idx) cfg.np_filter = idx; last_poll_t = -10; save_cfg() end)
w_bar_style = panel:combo("Bar Style", BAR_STYLE_LABELS, cfg.np_bar_style, function(idx) cfg.np_bar_style = idx; save_cfg() end)
panel:checkbox("Hide Full-HP Out of Combat", cfg.np_hide_full_hp, function(v) cfg.np_hide_full_hp = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("Target Chevrons", cfg.np_target_badge, function(v) cfg.np_target_badge = (v == true); save_cfg() end)
w_width = panel:slider("Bar Width (px)", 70, 280, cfg.np_width, function(v) cfg.np_width = v; save_cfg() end)
w_height = panel:slider("Bar Height (px)", 4, 30, cfg.np_height, function(v) cfg.np_height = v; save_cfg() end)
w_border = panel:slider("Border Size (0=Frameless)", 0, 4, cfg.np_border, function(v) cfg.np_border = v; save_cfg() end)
panel:slider("Bar Opacity", 0.25, 1.0, cfg.np_opacity, function(v) cfg.np_opacity = v; save_cfg() end)
w_non_tgt = panel:slider("Non-Target Opacity", 0.25, 1.0, cfg.np_non_target_opacity, function(v) cfg.np_non_target_opacity = v; save_cfg() end)
panel:slider("Head Offset (m)", 0.8, 3.8, cfg.np_head_offset, function(v) cfg.np_head_offset = v; save_cfg() end)
panel:slider("Max Distance (m)", 10, 90, cfg.np_max_dist, function(v) cfg.np_max_dist = v; save_cfg() end)
panel:slider("Max Bars", 1, 20, cfg.np_max_bars, function(v) cfg.np_max_bars = math.floor(v + 0.5); save_cfg() end)
panel:checkbox("Distance Scale", cfg.np_dist_scale, function(v) cfg.np_dist_scale = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("Distance Fade", cfg.np_dist_fade, function(v) cfg.np_dist_fade = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("Smoothing", cfg.np_smooth, function(v) cfg.np_smooth = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("Scale HP (/1000)", cfg.np_scale_hp, function(v) cfg.np_scale_hp = (v == true); save_cfg() end)
panel:slider("Preview X (%)", 10, 90, cfg.np_prev_x, function(v) cfg.np_prev_x = v; save_cfg() end)
panel:slider("Preview Y (%)", 10, 85, cfg.np_prev_y, function(v) cfg.np_prev_y = v; save_cfg() end)
panel:end_tab()

-- Tab 2: Typography, Alignment & Debuffs
panel:tab("Layout & Text")
w_outline = panel:combo("Text Outline / Shadow", OUTLINE_LABELS, cfg.np_outline, function(idx) cfg.np_outline = idx; save_cfg() end)
panel:combo("Name Position", NAME_POS_LABELS, cfg.np_name_pos, function(idx) cfg.np_name_pos = idx; save_cfg() end)
panel:combo("Name Alignment", ALIGN_LABELS, cfg.np_name_align, function(idx) cfg.np_name_align = idx; save_cfg() end)
panel:combo("Name Font", FONT_LABELS, cfg.np_name_font, function(idx) cfg.np_name_font = idx; save_cfg() end)
panel:slider("Name Size", 0.65, 2.5, cfg.np_name_scale, function(v) cfg.np_name_scale = v; save_cfg() end)
panel:slider("Name Gap (px)", 1, 24, cfg.np_name_gap, function(v) cfg.np_name_gap = v; save_cfg() end)
w_name_bg = panel:checkbox("Name / Glass Backdrop", cfg.np_name_bg, function(v) cfg.np_name_bg = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("Show Distance Tag (m)", cfg.np_show_dist, function(v) cfg.np_show_dist = (v == true); save_cfg() end)
panel:separator()
panel:combo("HP Text Format", HP_FMT_LABELS, cfg.np_hp_fmt, function(idx) cfg.np_hp_fmt = idx; save_cfg() end)
panel:combo("HP Text Position", HP_POS_LABELS, cfg.np_hp_pos, function(idx) cfg.np_hp_pos = idx; save_cfg() end)
panel:combo("HP Font", FONT_LABELS, cfg.np_hp_font, function(idx) cfg.np_hp_font = idx; save_cfg() end)
panel:slider("HP Size", 0.60, 2.2, cfg.np_hp_scale, function(v) cfg.np_hp_scale = v; save_cfg() end)
panel:separator()
panel:checkbox("Show Buffs / Debuffs", cfg.np_show_debuffs, function(v) cfg.np_show_debuffs = (v == true); save_cfg() end)
panel:combo("Debuff Position", DEBUFF_POS_LABELS, cfg.np_debuff_pos, function(idx) cfg.np_debuff_pos = idx; save_cfg() end)
panel:combo("Debuff Style", DEBUFF_STYLE_LABELS, cfg.np_debuff_style, function(idx) cfg.np_debuff_style = idx; save_cfg() end)
panel:combo("Debuff Font", FONT_LABELS, cfg.np_debuff_font, function(idx) cfg.np_debuff_font = idx; save_cfg() end)
panel:slider("Debuff Size", 0.60, 1.8, cfg.np_debuff_scale, function(v) cfg.np_debuff_scale = v; save_cfg() end)
panel:slider("Debuff Gap (px)", 2, 24, cfg.np_debuff_gap, function(v) cfg.np_debuff_gap = v; save_cfg() end)
panel:slider("Max Debuffs", 1, 6, cfg.np_debuff_max, function(v) cfg.np_debuff_max = math.floor(v + 0.5); save_cfg() end)
panel:end_tab()

-- Tab 3: Combat & FCT
panel:tab("Combat & FCT")
panel:checkbox("Floating Combat Text", cfg.fct_enabled, function(v) cfg.fct_enabled = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("HUD Meter", cfg.hud_pinned, function(v)
    cfg.hud_pinned = (v == true)
    if hud.set_hud then hud:set_hud(cfg.hud_pinned) end
    save_cfg()
end)
panel:same_line()
panel:checkbox("Hide FCT on Map/Menus", cfg.fct_hide_map, function(v) cfg.fct_hide_map = (v == true); save_cfg() end)
panel:button("Test Hit", function()
    spawn_floater("out", 1420, false, diag.tgt_key)
    bsx.ui.toast("Spawned test hit floater", { level = "info" })
end)
panel:same_line()
panel:button("Test Crit", function()
    spawn_floater("out", 6840, true, diag.tgt_key)
    bsx.ui.toast("Spawned test crit floater", { level = "ok" })
end)
panel:same_line()
panel:button("Reset Stats", reset_combat)
panel:separator()
panel:combo("FCT Style", FCT_STYLES, cfg.fct_style, function(idx) cfg.fct_style = idx; save_cfg() end)
panel:combo("FCT Font", FONT_LABELS, cfg.fct_font, function(idx) cfg.fct_font = idx; save_cfg() end)
panel:combo("FCT Outline", OUTLINE_LABELS, cfg.fct_outline, function(idx) cfg.fct_outline = idx; save_cfg() end)
panel:slider("FCT Scale", 0.7, 3.0, cfg.fct_scale, function(v) cfg.fct_scale = v; save_cfg() end)
panel:slider("FCT Duration (s)", 0.5, 4.0, cfg.fct_dur, function(v) cfg.fct_dur = v; save_cfg() end)
panel:slider("Crit Ratio", 1.5, 8.0, cfg.crit_ratio, function(v) cfg.crit_ratio = v; save_cfg() end)
panel:checkbox("Outgoing", cfg.show_out, function(v) cfg.show_out = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("Incoming", cfg.show_in, function(v) cfg.show_in = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("Heals", cfg.show_heal, function(v) cfg.show_heal = (v == true); save_cfg() end)
panel:checkbox("Nearby Skirmishes", cfg.include_nearby, function(v) cfg.include_nearby = (v == true); save_cfg() end)
panel:same_line()
panel:checkbox("Merge Rapid Hits (0.18s)", cfg.merge_rapid, function(v) cfg.merge_rapid = (v == true); save_cfg() end)
panel:end_tab()

-- Tab 4: Nameplate Exclusions
panel:tab("Exclusions")
panel:text("Hide matching nameplates (case-insensitive substring, saved to settings.ini).")
w_excl_in = panel:input_text("Exclude Name", "", function(v) excl_draft = v or "" end, { live = true })
panel:button("Add Name", function()
    if apply_excl_add(excl_draft) then
        excl_draft = ""
        if w_excl_in then panel:set_value(w_excl_in, "") end
    end
end)
panel:same_line()
panel:button("Exclude Current Target", function()
    local tgt = game.world and game.world.target and game.world.target() or nil
    local k = (tgt and tgt.actor_key and tgt.actor_key > 0) and tgt.actor_key or diag.tgt_key
    local name = (k and k > 0) and ((plate_state[k] and plate_state[k].name) or last_actor_names[k]) or nil
    if not name or #name == 0 then
        bsx.ui.toast("No locked/targeted actor name found", { level = "warn" })
        return
    end
    apply_excl_add(name)
end)
w_excl_list = panel:listbox("Excluded Names", (#excl_entries > 0) and excl_entries or { "(no excluded names)" }, { height = 104, searchable = false }, function(idx)
    excl_sel = idx
end)
panel:button("Remove Selected", function()
    if #excl_entries == 0 then return end
    local next_raw, removed = T.remove_exclusion(cfg.np_exclude_names, excl_sel)
    if removed then
        cfg.np_exclude_names = next_raw
        sync_excl_ui()
        refresh_near_ui()
        last_poll_t = -10.0
        save_cfg(true)
        bsx.ui.toast("Removed exclusion: " .. removed, { level = "info" })
    end
end)
panel:same_line()
panel:button("Clear All", function()
    if #excl_entries == 0 then return end
    cfg.np_exclude_names = ""
    sync_excl_ui()
    refresh_near_ui()
    last_poll_t = -10.0
    save_cfg(true)
    bsx.ui.toast("Cleared all nameplate exclusions", { level = "info" })
end)
panel:separator()
w_near_list = panel:listbox("Nearby Actors", { "(enter world / Refresh Nearby)" }, { height = 104, searchable = true }, function(idx)
    near_sel = idx
end)
panel:button("Refresh Nearby", refresh_near_ui)
panel:same_line()
panel:button("Exclude Selected Nearby", function()
    local pick = near_names[near_sel]
    if not pick then
        bsx.ui.toast("Press Refresh Nearby and select an actor first", { level = "warn" })
        return
    end
    apply_excl_add(pick)
end)
panel:end_tab()

-- Tab 5: Diagnostics
panel:tab("Diagnostics")
local diag_l1 = panel:text("Diag: waiting for world...")
local diag_l2 = panel:text("Stats: ok=0 fail=0 | err=none")
local diag_l3 = panel:text("UI: map=N menu=N cut=N scale=1.00 suppressed=N")
local diag_l4 = panel:text("Near: --")
panel:button("Save Settings Now", function() save_cfg(true); bsx.ui.toast("Saved Combat Meter settings", { level = "ok" }) end)
panel:same_line()
panel:button("Reset Clean Modern Default", function()
    apply_preset(1, true)
    bsx.ui.toast("Applied Clean Modern theme + layout", { level = "ok" })
end)
panel:end_tab()

panel:end_tab_bar()

-- Panel 3: Dedicated Colors & Curated Themes (~25 widgets)
cpanel:combo("Color Theme Preset", PRESET_LABELS, cfg.preset, function(idx)
    apply_preset(idx, false)
end)
cpanel:button("Apply Full Theme (Colors + Layout)", function()
    apply_preset(cfg.preset, true)
    bsx.ui.toast("Applied full theme: " .. (PRESET_LABELS[cfg.preset] or ""), { level = "ok" })
end)
cpanel:same_line()
cpanel:checkbox("Live Preview", cfg.np_preview, function(v) cfg.np_preview = (v == true); save_cfg() end)
cpanel:separator()
cpanel:checkbox("Dynamic HP Color Gradient (Full -> Low)", cfg.np_dyn_hp_grad, function(v) cfg.np_dyn_hp_grad = (v == true); save_cfg() end)
cpanel:slider("Low-HP Threshold", 0.10, 0.60, cfg.np_low_hp_thresh, function(v) cfg.np_low_hp_thresh = v; save_cfg() end)
c_nphp = cpanel:color("Hostile HP Fill", rgba_tbl(cfg.col_nphp), function(_, h) cfg.col_nphp = h; save_cfg() end)
c_npneu = cpanel:color("Neutral HP Fill", rgba_tbl(cfg.col_npneu), function(_, h) cfg.col_npneu = h; save_cfg() end)
c_npag = cpanel:color("Aggro / Combat Fill", rgba_tbl(cfg.col_npag), function(_, h) cfg.col_npag = h; save_cfg() end)
c_nplow = cpanel:color("Low-HP Warning Fill", rgba_tbl(cfg.col_nplow), function(_, h) cfg.col_nplow = h; save_cfg() end)
c_nptgt = cpanel:color("Target Highlight / Border", rgba_tbl(cfg.col_nptgt), function(_, h) cfg.col_nptgt = h; save_cfg() end)
c_npbrd = cpanel:color("Normal Border", rgba_tbl(cfg.col_npbrd), function(_, h) cfg.col_npbrd = h; save_cfg() end)
c_nptrail = cpanel:color("Damage Drain Trail", rgba_tbl(cfg.col_nptrail), function(_, h) cfg.col_nptrail = h; save_cfg() end)
c_npbg = cpanel:color("Bar Track Background", rgba_tbl(cfg.col_npbg), function(_, h) cfg.col_npbg = h; save_cfg() end)
c_npbackdrop = cpanel:color("Name / Glass Backdrop", rgba_tbl(cfg.col_npbackdrop), function(_, h) cfg.col_npbackdrop = h; save_cfg() end)
c_npname = cpanel:color("Enemy Name Text", rgba_tbl(cfg.col_npname), function(_, h) cfg.col_npname = h; save_cfg() end)
c_nptext = cpanel:color("HP Text Color", rgba_tbl(cfg.col_nptext), function(_, h) cfg.col_nptext = h; save_cfg() end)
cpanel:separator()
c_out = cpanel:color("FCT Outgoing Hit", rgba_tbl(cfg.col_out), function(_, h) cfg.col_out = h; save_cfg() end)
c_crit = cpanel:color("FCT Critical Hit", rgba_tbl(cfg.col_crit), function(_, h) cfg.col_crit = h; save_cfg() end)
c_in = cpanel:color("FCT Incoming Hit", rgba_tbl(cfg.col_in), function(_, h) cfg.col_in = h; save_cfg() end)
c_heal = cpanel:color("FCT Heal", rgba_tbl(cfg.col_heal), function(_, h) cfg.col_heal = h; save_cfg() end)
cpanel:button("Save Colors", function() save_cfg(true); bsx.ui.toast("Saved color theme", { level = "ok" }) end)

-- Event Listeners
bsx.on("battle_state", function(e)
    local now = os.clock()
    if e and e.in_battle then
        if not in_fight then in_fight, fight_start, fight_dmg_out = true, now, 0 end
        last_activity = now
    else
        in_fight = false
    end
end)

bsx.on("kill", function(e)
    if e and e.is_player_killer and not e.is_player_target then
        kills = kills + 1
    end
end)

bsx.on("world_ready", function()
    plate_state, active_cands, recent_hits, aggro_cache, fac_ag_cache, floaters = {}, {}, {}, {}, {}, {}
    last_actor_names, latest_near_names = {}, {}
    last_poll_t = -10.0
end)

bsx.on("title_screen", function()
    plate_state, active_cands, recent_hits, aggro_cache, fac_ag_cache, floaters = {}, {}, {}, {}, {}, {}
    last_actor_names, latest_near_names = {}, {}
end)

bsx.on("combat_damage", function(e)
    if not e or not e.amount or e.amount <= 0 then return end
    local now = os.clock()
    if e.target_key and e.target_key > 0 then recent_hits[e.target_key] = now end
    if e.is_player_target and e.attacker_key and e.attacker_key > 0 then recent_hits[e.attacker_key] = now end
    if e.is_heal then
        if cfg.show_heal and (e.is_player_target or cfg.include_nearby) then
            spawn_floater("heal", e.amount, false, e.target_key)
        end
        return
    end
    if e.is_player_attacker then
        if not in_fight then in_fight, fight_start, fight_dmg_out = true, now, 0 end
        last_activity = now
        dmg_out = dmg_out + e.amount
        fight_dmg_out = fight_dmg_out + e.amount
        hits_out = hits_out + 1
        if e.amount > peak_hit then peak_hit = e.amount end
        dps_ring[#dps_ring + 1] = { t = now, a = e.amount }
        local is_crit = e.amount >= (avg_out_hit() * cfg.crit_ratio)
        if is_crit then heavy_out = heavy_out + 1 end
        combo_total = ((now - combo_ts) <= 2.4) and (combo_total + e.amount) or e.amount
        combo_ts = now
        if cfg.show_out then spawn_floater("out", e.amount, is_crit, e.target_key) end
    elseif e.is_player_target then
        if not in_fight then in_fight, fight_start = true, now end
        last_activity = now
        dmg_in = dmg_in + e.amount
        if cfg.show_in then spawn_floater("in", e.amount, false, e.target_key) end
    elseif cfg.include_nearby and cfg.show_out then
        spawn_floater("out", e.amount, false, e.target_key)
    end
end)

-- Name & Buff Helpers
local function actor_display_name(a)
    if a.display_name and #a.display_name > 0 then return a.display_name end
    if a.character_row and game.characters and game.characters.info then
        local c = char_name_cache[a.character_row]
        if c == nil then
            local ok, info = pcall(game.characters.info, a.character_row)
            c = (ok and info and ((info.display_name and #info.display_name > 0 and info.display_name) or tidy_name(info.name))) or false
            char_name_cache[a.character_row] = c
        end
        if type(c) == "string" and #c > 0 then return c end
    end
    if a.character_name and #a.character_name > 0 then
        local t = tidy_name(a.character_name)
        if #t > 0 then return t end
    end
    return "Actor #" .. tostring(a.key)
end

local function format_buff_tag(b)
    local raw = (b.name and #b.name > 0) and b.name or nil
    if raw and is_internal_buff(raw) then return nil, nil end
    local lbl = raw and tidy_name(raw) or nil
    if not lbl then
        if b.buff_row and game.buffs and game.buffs.info then
            local c = buff_name_cache["b" .. b.buff_row]
            if c == nil then
                local ok, info = pcall(game.buffs.info, b.buff_row)
                local rn = (ok and info and info.name) or ""
                if #rn > 0 and not is_internal_buff(rn) then
                    local t = tidy_name(rn)
                    c = (#t > 0 and not is_internal_buff(t)) and t or false
                else
                    c = false
                end
                buff_name_cache["b" .. b.buff_row] = c
            end
            if c == false then return nil, nil end
            if type(c) == "string" and #c > 0 then lbl = c end
        elseif b.skill_row and game.skills and game.skills.info then
            local c = buff_name_cache["s" .. b.skill_row]
            if c == nil then
                local ok, info = pcall(game.skills.info, b.skill_row)
                local rn = (ok and info and info.name) or ""
                if #rn > 0 and not is_internal_buff(rn) then
                    local t = tidy_name(rn)
                    c = (#t > 0 and not is_internal_buff(t)) and t or false
                else
                    c = false
                end
                buff_name_cache["s" .. b.skill_row] = c
            end
            if c == false then return nil, nil end
            if type(c) == "string" and #c > 0 then lbl = c end
        end
    end
    if lbl and is_internal_buff(lbl) then return nil, nil end
    lbl = trim_text(lbl or ("Fx#" .. tostring(b.buff_row or b.skill_row or b.sub_index or 0)), 14)
    if b.level and b.level > 1 then lbl = lbl .. " " .. tostring(b.level) end
    return lbl, T.buff_accent(lbl:lower())
end

local function cached_faction_ag(pfac, afac)
    if pfac == nil or afac == nil then return nil end
    if pfac == afac then return 3 end
    local k = tostring(pfac) .. ":" .. tostring(afac)
    local cached = fac_ag_cache[k]
    if cached ~= nil then return (cached ~= false) and cached or nil end
    if game.factions and game.factions.agreement then
        local ok_f, res = pcall(game.factions.agreement, pfac, afac)
        if ok_f and res ~= nil then
            fac_ag_cache[k] = res
            return res
        end
    end
    fac_ag_cache[k] = false
    return nil
end

local function poll_candidates(now, actors, pk, pfac, px, py, pz, tgt_key)
    diag.world = true
    diag.total_actors = actors.total or #actors
    diag.pfac = pfac or -1
    diag.tgt_key = tgt_key

    local pool, near_seen, near_rows = {}, {}, {}
    for i = 1, #actors do
        local a = actors[i]
        if a and not a.controlled and not a.dead and a.key and a.key ~= 0 then
            local d = a.distance
            if d == nil and px and a.x then
                local dx, dy, dz = a.x - px, a.y - py, a.z - pz
                d = math.sqrt(dx * dx + dy * dy + dz * dz)
            end
            d = d or 999
            local max_allowed = (a.key == tgt_key) and (cfg.np_max_dist * 1.5) or cfg.np_max_dist
            if d <= max_allowed then
                local is_tgt = (a.key == tgt_key and tgt_key ~= 0)
                local is_hit = (recent_hits[a.key] ~= nil) and ((now - recent_hits[a.key]) <= 15.0)
                local ag = cached_faction_ag(pfac, a.faction)
                local same_fac = (pfac ~= nil and a.faction ~= nil and a.faction == pfac) or (ag == 3)
                local hostile_fac = (not same_fac) and (ag ~= nil and ag <= 1)
                local disp_name = actor_display_name(a)
                last_actor_names[a.key] = disp_name
                local is_prop = is_non_combat_prop(a, disp_name) and not is_tgt and not is_hit
                local is_excl = T.matches_exclusion(excl_lower, disp_name, a.character_name)
                local is_passive = is_passive_wildlife(a, disp_name)
                if (not is_prop) and (not same_fac) and (#disp_name > 0) and (not near_seen[disp_name]) and (#near_rows < 24) then
                    near_seen[disp_name] = true
                    near_rows[#near_rows + 1] = { name = disp_name, d = d }
                end
                if (not is_excl or cfg.np_filter == 4) and (not is_prop or cfg.np_filter == 4) then
                    pool[#pool + 1] = {
                        a = a, d = d, is_tgt = is_tgt, is_hit = is_hit, ag = ag,
                        same_fac = same_fac, hostile_fac = hostile_fac,
                        disp_name = disp_name, is_prop = is_prop, is_passive = is_passive,
                    }
                end
            end
        end
    end
    table.sort(near_rows, function(u, v) return u.d < v.d end)
    local next_near = {}
    for i = 1, #near_rows do next_near[i] = near_rows[i].name end
    latest_near_names = next_near
    if #near_names == 0 and #latest_near_names > 0 then refresh_near_ui() end
    diag.near = #pool
    table.sort(pool, function(u, v)
        if u.is_tgt ~= v.is_tgt then return u.is_tgt end
        if u.is_hit ~= v.is_hit then return u.is_hit end
        local u_prio = (not u.same_fac and u.a.kind ~= "child" and not u.is_passive)
        local v_prio = (not v.same_fac and v.a.kind ~= "child" and not v.is_passive)
        if u_prio ~= v_prio then return u_prio end
        return u.d < v.d
    end)

    local aggro_budget = 0
    if pk ~= 0 and game.actors and game.actors.has_aggro then
        for i = 1, #pool do
            if aggro_budget >= 16 then break end
            local p = pool[i]
            local a = p.a
            if not p.is_prop and not p.same_fac and a.kind ~= "child" then
                local ok_ag, is_ag = pcall(game.actors.has_aggro, a.key, pk)
                if ok_ag and is_ag ~= nil then aggro_cache[a.key] = (is_ag == true) end
                aggro_budget = aggro_budget + 1
            end
        end
    end

    local next_cands = {}
    local dbg_parts = {}
    local ok_cnt, fail_cnt, err_sample = 0, 0, nil
    for i = 1, #pool do
        local p = pool[i]
        local a, d = p.a, p.d
        local is_tgt, is_hit, ag = p.is_tgt, p.is_hit, p.ag
        local same_fac, hostile_fac = p.same_fac, p.hostile_fac
        local disp_name, is_prop, is_passive = p.disp_name, p.is_prop, p.is_passive
        local is_ag = aggro_cache[a.key] == true
        if is_ag then is_prop = false end

        local can_consider = (cfg.np_filter == 4 and (not is_prop or is_ag or is_hit))
            or ((not is_prop) and (is_ag or is_hit or is_tgt or ((a.kind ~= "child") and (not same_fac))))

        if can_consider then
            local st = plate_state[a.key] or { key = a.key, trail_frac = 1.0, last_dmg_t = 0.0 }
            st.actor, st.dist = a.actor, d
            st.name = disp_name
            st.aggro, st.targeted, st.hit, st.hostile = is_ag, is_tgt, is_hit, hostile_fac
            st.kind, st.fac, st.ag_code = a.kind or "?", a.faction or -1, ag or -1
            if a.x then st.wx, st.wy, st.wz = a.x, a.y, a.z end

            if game.stats and game.stats.read then
                local sr, serr = game.stats.read(a.actor, 0)
                if sr and sr.max and sr.max > 0 then
                    local frac = clamp((sr.current or 0) / sr.max, 0.0, 1.0)
                    if not st.hp_frac or frac > st.hp_frac then
                        st.trail_frac = frac
                    elseif frac < st.hp_frac then
                        st.last_dmg_t = now
                    end
                    st.hp_cur, st.hp_max, st.hp_frac, st.stat_ok = (sr.current or 0), sr.max, frac, true
                    ok_cnt = ok_cnt + 1
                else
                    st.stat_ok = st.hp_max ~= nil and st.hp_max > 0
                    fail_cnt = fail_cnt + 1
                    err_sample = err_sample or tostring(serr or "no max hp")
                end
            end

            local damaged = st.stat_ok and ((st.hp_frac or 1.0) < 0.999)
            local pass = false
            if cfg.np_filter == 1 then
                local passive_blocked = is_passive and not (is_ag or is_hit or damaged or is_tgt)
                pass = (not is_prop) and (not passive_blocked) and (((st.stat_ok and not same_fac and a.kind ~= "child") or is_ag or is_hit or is_tgt))
            elseif cfg.np_filter == 2 then
                local passive_blocked = is_passive and not (is_ag or is_hit or damaged or is_tgt)
                pass = (not is_prop) and (not passive_blocked) and (
                    is_ag or is_hit or (
                        st.stat_ok and not same_fac and a.kind ~= "child"
                        and (hostile_fac or damaged or is_tgt)
                    )
                )
            elseif cfg.np_filter == 3 then
                local passive_blocked = is_passive and not (is_ag or is_hit or damaged or is_tgt)
                pass = (not is_prop) and (not passive_blocked) and (is_ag or is_hit or (st.stat_ok and not same_fac and damaged))
            else
                pass = (not is_prop) or st.stat_ok
            end

            if #dbg_parts < 2 then
                dbg_parts[#dbg_parts + 1] = string.format("%s(ag=%s,a=%s,h=%s,p=%s)",
                    trim_text(disp_name, 12), tostring(ag or "?"), is_ag and "1" or "0",
                    damaged and "D" or "F", pass and "Y" or "N")
            end

            local full_skip = cfg.np_hide_full_hp and st.stat_ok and (st.hp_frac or 1.0) >= 0.999 and not is_tgt and not is_ag and not is_hit
            local show_fallback = (not is_prop) and (is_ag or is_hit or (cfg.np_filter == 4))
            if pass and not full_skip and (st.stat_ok or show_fallback) then
                st.damaged = damaged
                plate_state[a.key] = st
                next_cands[#next_cands + 1] = st
            end
        end
    end
    diag.near_dbg = (#dbg_parts > 0) and table.concat(dbg_parts, " | ") or "none"

    table.sort(next_cands, function(u, v)
        if u.targeted ~= v.targeted then return u.targeted end
        if (u.hit == true) ~= (v.hit == true) then return u.hit == true end
        if (u.damaged == true) ~= (v.damaged == true) then return u.damaged == true end
        if (u.aggro == true) ~= (v.aggro == true) then return u.aggro == true end
        return (u.dist or 999) < (v.dist or 999)
    end)
    while #next_cands > cfg.np_max_bars do table.remove(next_cands) end

    if cfg.np_show_debuffs and game.buffs and game.buffs.active then
        for i = 1, #next_cands do
            local st = next_cands[i]
            local ok_b, blist = pcall(game.buffs.active, st.key)
            if ok_b and type(blist) == "table" then
                local tags = {}
                for bi = 1, #blist do
                    if #tags >= cfg.np_debuff_max then break end
                    local ttxt, tcol = format_buff_tag(blist[bi])
                    if ttxt then
                        tags[#tags + 1] = { text = ttxt, col = tcol }
                    end
                end
                st.buffs = tags
            else
                st.buffs = nil
            end
        end
    else
        for i = 1, #next_cands do next_cands[i].buffs = nil end
    end

    active_cands = next_cands
    diag.cands, diag.stats_ok, diag.stats_fail = #active_cands, ok_cnt, fail_cnt
    if err_sample then diag.last_err = trim_text(err_sample, 28) elseif ok_cnt > 0 then diag.last_err = "ok" end
end

local function draw_nameplate(cx, bar_y, bw, bh, scale_mul, st, opacity_mul)
    local outline = OUTLINE_NAMES[cfg.np_outline] or "shadow"
    local nfont = FONT_NAMES[cfg.np_name_font] or "sans"
    local hfont = FONT_NAMES[cfg.np_hp_font] or "sans"
    local dfont = FONT_NAMES[cfg.np_debuff_font] or "bold"
    local nscale = clamp(cfg.np_name_scale * scale_mul, 0.55, 2.8)
    local hscale = clamp(cfg.np_hp_scale * scale_mul, 0.55, 2.4)
    local dscale = clamp(cfg.np_debuff_scale * scale_mul, 0.55, 2.2)
    local brd = clamp(cfg.np_border * scale_mul, 0.0, 5.0)
    local a_mul = clamp(cfg.np_opacity * (opacity_mul or 1.0), 0.12, 1.0)
    local bx = cx - bw * 0.5
    local style = cfg.np_bar_style
    local is_tgt, is_ag = st.targeted, st.aggro

    local label = tostring(st.name or "Enemy")
    if cfg.np_show_dist and st.dist and st.dist < 900 then
        label = string.format("%s  %dm", label, math.floor(st.dist + 0.5))
    end
    if is_tgt and cfg.np_target_badge then
        label = "» " .. label .. " «"
    end

    -- Pre-measure name for Tactical Glass card backdrop
    local has_name = (cfg.np_name_pos ~= 4 and #label > 0)
    local nm = has_name and bsx.draw.measure_text(label, nscale, nfont) or { w = 0, h = 0 }
    local pad_x = 8 * scale_mul
    if style == 2 and cfg.np_name_bg then
        local top_ext = (cfg.np_name_pos == 1) and (nm.h + cfg.np_name_gap + 4) or 4
        local bot_ext = (cfg.np_name_pos == 2) and (nm.h + cfg.np_name_gap + 4) or 4
        local card_w = math.max(bw + pad_x * 2, nm.w + pad_x * 2)
        bsx.draw.rect(cx - card_w * 0.5, bar_y - top_ext, card_w, bh + top_ext + bot_ext, scale_alpha(cfg.col_npbackdrop, a_mul), true)
        if is_tgt then
            bsx.draw.rect(cx - card_w * 0.5, bar_y - top_ext, card_w, 1.5, scale_alpha(cfg.col_nptgt, a_mul), true)
        end
    end

    -- Bar Background Track
    bsx.draw.rect(bx, bar_y, bw, bh, scale_alpha(cfg.col_npbg, a_mul), true)
    local inset = (brd >= 0.5) and 1.0 or 0.0
    local inner_w = math.max(1.0, bw - inset * 2.0)
    local inner_h = math.max(1.0, bh - inset * 2.0)

    local frac = clamp(st.hp_frac or 1.0, 0.0, 1.0)
    local tf = clamp(st.trail_frac or frac, frac, 1.0)
    if tf > frac + 0.004 then
        bsx.draw.rect(bx + inset, bar_y + inset, inner_w * tf, inner_h, scale_alpha(cfg.col_nptrail, a_mul), true)
    end

    local fill_col = T.resolve_hp_fill_color(cfg, st)
    local fill_w = inner_w * frac
    if fill_w >= 1.0 then
        bsx.draw.rect(bx + inset, bar_y + inset, fill_w, inner_h, scale_alpha(fill_col, a_mul), true)
        if (style == 1 or style == 3 or style == 4 or style == 6) and inner_h >= 6 then
            local sheen_h = (style == 1 or style == 3) and 1.5 or math.max(1, math.floor(inner_h * 0.34))
            local sheen_a = (style == 4) and "#FFFFFF30" or "#FFFFFF20"
            bsx.draw.rect(bx + inset, bar_y + inset, fill_w, sheen_h, scale_alpha(sheen_a, a_mul), true)
        end
        if style == 3 and inner_h >= 8 then
            bsx.draw.rect(bx + inset, bar_y + bh - inset - 2, fill_w, 2, scale_alpha("#00000038", a_mul), true)
        end
    end

    if style == 5 then
        for q = 1, 3 do
            local tx = bx + bw * (q * 0.25)
            bsx.draw.line(tx, bar_y + inset, tx, bar_y + bh - inset, scale_alpha("#000000A8", a_mul), 1.2)
        end
    elseif style == 6 then
        local cap_h = bh + 6
        local cap_col = is_tgt and cfg.col_nptgt or cfg.col_npbrd
        bsx.draw.rect(bx - 3, bar_y - 3, 3, cap_h, scale_alpha(cap_col, a_mul), true)
        bsx.draw.rect(bx + bw, bar_y - 3, 3, cap_h, scale_alpha(cap_col, a_mul), true)
    end

    -- Frame Border (supports 0px frameless for normal bars while still letting target highlight show optionally)
    local frame_col = is_tgt and cfg.col_nptgt or (is_ag and cfg.col_npag or cfg.col_npbrd)
    local thick = is_tgt and math.max(1.5, brd + 0.8) or (is_ag and brd or brd)
    if thick >= 0.4 then
        bsx.draw.rect(bx, bar_y, bw, bh, scale_alpha(frame_col, a_mul), false, thick)
    elseif is_tgt then
        bsx.draw.rect(bx, bar_y, bw, bh, scale_alpha(cfg.col_nptgt, a_mul * 0.9), false, 1.2)
    end

    local hptxt = T.format_hp_text(cfg, st.hp_cur, st.hp_max, st.stat_ok)
    local hm = (#hptxt > 0) and bsx.draw.measure_text(hptxt, hscale, hfont) or nil

    -- Nameplate Title
    local name_top_y = bar_y - brd
    local bot_bottom_y = bar_y + bh + brd
    if has_name then
        local nx
        if cfg.np_name_align == 2 or cfg.np_name_pos == 3 then
            nx = bx + 4
        elseif cfg.np_name_align == 3 then
            nx = bx + bw - nm.w - 4
        else
            nx = cx - nm.w * 0.5
        end
        local ny
        if cfg.np_name_pos == 1 then
            ny = bar_y - brd - cfg.np_name_gap - nm.h
            if hm and cfg.np_hp_pos == 3 then
                local hp_left = bx + bw - hm.w
                if (nx + nm.w + 8) > hp_left then
                    if cfg.np_name_align == 1 and (nm.w + 8 + hm.w) <= bw then
                        nx = bx
                    else
                        ny = (bar_y - brd - hm.h - 2) - nm.h - 3
                    end
                end
            end
            name_top_y = ny - (cfg.np_name_bg and 3 or 0)
        elseif cfg.np_name_pos == 2 then
            ny = bar_y + bh + brd + cfg.np_name_gap
            bot_bottom_y = ny + nm.h + (cfg.np_name_bg and 3 or 0)
        else
            ny = bar_y + (bh - nm.h) * 0.5
        end
        if cfg.np_name_bg and style ~= 2 and cfg.np_name_pos ~= 3 then
            bsx.draw.rect(nx - 6, ny - 2, nm.w + 12, nm.h + 4, scale_alpha(cfg.col_npbackdrop, a_mul), true)
        end
        bsx.draw.text(nx, ny, label, scale_alpha(cfg.col_npname, a_mul), nscale, nfont, outline)
    end

    -- HP Text (5 placement modes + 5 formats)
    if hm then
        local hx, hy
        if cfg.np_hp_pos == 1 then
            hx = cx - hm.w * 0.5
            hy = bar_y + (bh - hm.h) * 0.5
        elseif cfg.np_hp_pos == 2 then
            hx = bx + bw - hm.w - 5
            hy = bar_y + (bh - hm.h) * 0.5
        elseif cfg.np_hp_pos == 3 then
            hx = bx + bw - hm.w
            hy = bar_y - brd - hm.h - 2
            name_top_y = math.min(name_top_y, hy)
        elseif cfg.np_hp_pos == 4 then
            hx = bx + bw + 8
            hy = bar_y + (bh - hm.h) * 0.5
        else
            hx = cx - hm.w * 0.5
            hy = bot_bottom_y + 3
            bot_bottom_y = hy + hm.h
        end
        bsx.draw.text(hx, hy, hptxt, scale_alpha(cfg.col_nptext, a_mul), hscale, hfont, outline)
    end

    T.draw_debuff_strip(cfg, st.buffs, bw, bx, bar_y, bh, name_top_y, bot_bottom_y, outline, dfont, dscale, cfg.np_debuff_gap, a_mul)
end

-- Per-Frame Draw Loop
bsx.on("frame", function()
    local now = os.clock()
    local dt = clamp(now - last_frame_t, 0.001, 0.1)
    last_frame_t = now
    bsx.draw.clear()

    local sys = bsx.system and bsx.system.info and bsx.system.info() or nil
    local vw = (sys and sys.viewport_w and sys.viewport_w > 0) and sys.viewport_w or 1920
    local vh = (sys and sys.viewport_h and sys.viewport_h > 0) and sys.viewport_h or 1080
    local cx, cy = vw * 0.5, vh * 0.5

    local ps = game.player_state and game.player_state() or nil
    local ui = nil
    if game.ui and game.ui.state then
        local ok_u, ures = pcall(game.ui.state)
        if ok_u and type(ures) == "table" then ui = ures end
    end

    local map_open = ((ui and ui.world_map_open) or (ps and ps.world_map_open)) == true
    local menu_open = ((ui and (ui.menu_open or ui.main_menu_open)) or (ps and (ps.menu_open or ps.main_menu_open))) == true
    local in_cutscene = (ps and (ps.in_movie or ps.in_cutscene)) == true
    local world_ready = (ps and ps.world_ready == true) or (ps ~= nil)
    local hide_for_ui = (cfg.np_hide_map and map_open) or (cfg.np_hide_menus and menu_open) or (cfg.np_hide_cutscenes and in_cutscene)
    local suppress_plates = (not world_ready) or hide_for_ui
    local suppress_fct = (not world_ready) or (cfg.fct_hide_map and hide_for_ui)

    local need_poll = cfg.np_enabled and not suppress_plates and ((now - last_poll_t) >= 0.16)
    local actor_limit = 0
    if cfg.np_enabled and not suppress_plates then
        if need_poll then
            actor_limit = 256
        elseif #active_cands > 0 then
            actor_limit = math.min(64, math.max(24, #active_cands * 3))
        end
    end
    local actors = (actor_limit > 0 and game.actors) and game.actors(actor_limit) or nil
    if not world_ready and actors ~= nil then
        world_ready = true
        suppress_plates = hide_for_ui
        suppress_fct = cfg.fct_hide_map and hide_for_ui
    end

    diag.map_open, diag.menu_open, diag.cutscene = map_open, menu_open, in_cutscene
    diag.suppressed = suppress_plates
    diag.menu_scale = (ui and ui.menu_time_scale) or (ps and ps.menu_time_scale) or 1.0

    -- 1) Live World Actors & Smooth Nameplates (suppressed automatically on World Map / Menus / Cutscenes)
    if actors then
        local ppos = game.player_position and game.player_position() or nil
        local px, py, pz = ppos and ppos.x or nil, ppos and ppos.y or nil, ppos and ppos.z or nil
        local pk = 0
        local pfac = ps and ps.faction or nil
        for i = 1, #actors do
            if actors[i].controlled then
                pk = actors[i].key or 0
                pfac = pfac or actors[i].faction
                if not px and actors[i].x then px, py, pz = actors[i].x, actors[i].y, actors[i].z end
                break
            end
        end
        local tgt = game.world and game.world.target and game.world.target() or nil
        local tgt_key = (tgt and tgt.actor_key) or 0

        if not suppress_plates then
            if need_poll then
                last_poll_t = now
                poll_candidates(now, actors, pk, pfac, px, py, pz, tgt_key)
            else
                local by_key = {}
                for i = 1, #actors do
                    local a = actors[i]
                    if a and a.key then by_key[a.key] = a end
                end
                for i = 1, #active_cands do
                    local st = active_cands[i]
                    local live = by_key[st.key]
                    if live and live.x then st.wx, st.wy, st.wz = live.x, live.y, live.z end
                    if live and live.distance then st.dist = live.distance end
                    st.targeted = (st.key == tgt_key and tgt_key ~= 0)
                end
            end
        end

        local shown_cnt, cam_status = 0, suppress_plates and "suppressed(map/menu)" or "ok"
        if cfg.np_enabled and not suppress_plates and game.camera and game.camera.world_to_screen then
            local smooth_k = 1.0 - math.exp(-24.0 * dt)
            for i = 1, #active_cands do
                local st = active_cands[i]
                if st.wx then
                    if not st.swx or not cfg.np_smooth then
                        st.swx, st.swy, st.swz = st.wx, st.wy, st.wz
                    else
                        local jx, jy, jz = st.wx - st.swx, st.wy - st.swy, st.wz - st.swz
                        if (jx * jx + jy * jy + jz * jz) > 6.25 then
                            st.swx, st.swy, st.swz = st.wx, st.wy, st.wz
                        else
                            st.swx = st.swx + jx * smooth_k
                            st.swy = st.swy + jy * smooth_k
                            st.swz = st.swz + jz * smooth_k
                        end
                    end
                    local head_y = st.swy + cfg.np_head_offset
                    local scr, cam_err = game.camera.world_to_screen(st.swx, head_y, st.swz)
                    if scr then
                        if scr.on_screen then
                            local sc = cfg.np_dist_scale and clamp(14.0 / math.max(8.0, st.dist or 14.0), 0.72, 1.25) or 1.0
                            if st.trail_frac > (st.hp_frac or 1.0) and (now - st.last_dmg_t) > 0.35 then
                                st.trail_frac = math.max(st.hp_frac or 1.0, st.trail_frac - dt * 0.45)
                            end
                            local op_mul = st.targeted and 1.0 or cfg.np_non_target_opacity
                            if cfg.np_dist_fade and st.dist and st.dist > cfg.np_max_dist * 0.70 then
                                local ft = (st.dist - cfg.np_max_dist * 0.70) / math.max(1.0, cfg.np_max_dist * 0.30)
                                op_mul = op_mul * clamp(1.0 - ft * 0.65, 0.28, 1.0)
                            end
                            local orig_name = st.name
                            if cfg.np_filter == 4 then
                                st.name = string.format("%s [%s f=%s a=%s]", orig_name, st.kind, tostring(st.fac), tostring(st.ag_code))
                            end
                            draw_nameplate(scr.x, scr.y, cfg.np_width * sc, cfg.np_height * sc, sc, st, op_mul)
                            st.name = orig_name
                            shown_cnt = shown_cnt + 1
                        end
                    elseif cam_err then
                        cam_status = trim_text(cam_err, 22)
                    end
                end
            end
        elseif not (game.camera and game.camera.world_to_screen) then
            cam_status = "no camera api"
        end
        diag.shown = shown_cnt
        diag.cam = string.format("%s %dx%d", cam_status, vw, vh)
    else
        diag.world = world_ready
        diag.cam = suppress_plates and "suppressed(map/menu)" or (cfg.np_enabled and "idle" or "plates off")
    end

    -- 2) Multi-State Live Preview Plates (normal + targeted aggro + low-HP with debuffs)
    if cfg.np_preview then
        local px_s = vw * (cfg.np_prev_x / 100.0)
        local py_s = vh * (cfg.np_prev_y / 100.0)
        local wave = 0.55 + 0.12 * math.sin(now * 1.4)
        local gap = math.max(58, cfg.np_height + 46)
        local p_buffs = cfg.np_show_debuffs and {
            { text = "Burn 2", col = "#E84A1EFF" },
            { text = "Stun", col = "#E8A618FF" },
        } or nil
        draw_nameplate(px_s, py_s - gap, cfg.np_width, cfg.np_height, 1.0, {
            name = "Pyromane Scout", dist = 18, hp_cur = 15400, hp_max = 18000, hp_frac = 0.85,
            trail_frac = 0.85, stat_ok = true, hostile = true, aggro = false, targeted = false
        }, cfg.np_non_target_opacity)
        draw_nameplate(px_s, py_s, cfg.np_width, cfg.np_height, 1.0, {
            name = "Crimson Sentinel", dist = 9, hp_cur = math.floor(18500000 * wave), hp_max = 18500000,
            hp_frac = wave, trail_frac = math.min(1.0, wave + 0.11), stat_ok = true,
            hostile = true, aggro = true, targeted = true, buffs = p_buffs
        }, 1.0)
        draw_nameplate(px_s, py_s + gap, cfg.np_width, cfg.np_height, 1.0, {
            name = "Frost Warden", dist = 14, hp_cur = 4120, hp_max = 20000,
            hp_frac = 0.21, trail_frac = 0.34, stat_ok = true,
            hostile = true, aggro = true, targeted = false
        }, cfg.np_non_target_opacity)
    end

    -- 3) Floating Combat Text
    if cfg.fct_enabled and cfg.fct_style ~= 6 and not suppress_fct then
        local font_name = FONT_NAMES[cfg.fct_font] or "impact"
        local text_style = OUTLINE_NAMES[cfg.fct_outline] or "shadow"
        local alive = {}
        for i = 1, #floaters do
            local f = floaters[i]
            local age = now - f.t0
            if age < cfg.fct_dur then
                alive[#alive + 1] = f
                local p = clamp(age / cfg.fct_dur, 0.0, 1.0)
                local alpha = (p > 0.68) and (1.0 - (p - 0.68) / 0.32) or 1.0
                local base_col = (f.kind == "heal") and cfg.col_heal or ((f.kind == "in") and cfg.col_in or (f.crit and cfg.col_crit or cfg.col_out))
                local pop = (f.crit and age < 0.18) and (1.35 - age * 1.6) or 1.0
                local fscale = clamp(cfg.fct_scale * (f.crit and 1.32 or 1.0) * pop, 0.65, 3.8)
                local sx, sy = cx + f.jx, cy - p * 165

                if cfg.fct_style == 1 and f.wx and game.camera and game.camera.world_to_screen then
                    local scr = game.camera.world_to_screen(f.wx, f.wy + p * 1.4, f.wz)
                    if scr and scr.on_screen then sx, sy = scr.x + f.jx * 0.6, scr.y end
                elseif cfg.fct_style == 3 then
                    sx = (f.kind == "in") and (cx - 210) or ((f.kind == "heal") and (cx - 110) or (cx + 185))
                    sy = cy + 60 - p * 210
                elseif cfg.fct_style == 4 then
                    local rad = 40 + p * 170
                    sx, sy = cx + math.cos(f.ang) * rad, cy + math.sin(f.ang) * rad
                elseif cfg.fct_style == 5 then
                    sx, sy = cx + f.jx * 0.7, cy - 35 - p * 155
                else
                    local arc = math.sin(p * math.pi)
                    if f.kind == "in" then sx, sy = cx - 175 - arc * 58 + f.jx * 0.4, cy - 20 + p * 145
                    elseif f.kind == "heal" then sx, sy = cx - 80 - f.jx * 0.4, cy + 35 - p * 140
                    else sx, sy = cx + 150 + arc * 78 + f.jx * 0.5, cy + 45 - p * 195 end
                end

                local fm = bsx.draw.measure_text(f.text, fscale, font_name)
                bsx.draw.text(sx - fm.w * 0.5, sy, f.text, scale_alpha(base_col, alpha), fscale, font_name, text_style)
            end
        end
        floaters = alive

        if cfg.fct_style == 5 and combo_total > 0 and (now - combo_ts) <= 2.8 then
            local c_age = now - combo_ts
            local ca = (c_age > 2.0) and (1.0 - (c_age - 2.0) / 0.8) or 1.0
            local cscale = clamp(cfg.fct_scale * (c_age < 0.14 and 1.45 or 1.25), 0.8, 3.5)
            bsx.draw.text(cx + 155, cy - 34, "COMBO " .. fmt_num(combo_total), scale_alpha(cfg.col_crit, ca), cscale, font_name, text_style)
        end
    end
end)

bsx.every(250, function()
    local now = os.clock()
    local end_t = in_fight and now or ((last_activity > fight_start) and last_activity or fight_start)
    local elapsed = (fight_start > 0 and end_t > fight_start) and math.max(0.1, end_t - fight_start) or 0.0
    local dps = elapsed > 0 and (fight_dmg_out / elapsed) or 0.0
    local dps5 = in_fight and rolling_5s_dps(now) or 0.0
    local l1 = string.format("%s | DPS: %s | 5s: %s | %.1fs",
        in_fight and "IN COMBAT" or "IDLE", fmt_num(dps), fmt_num(dps5), elapsed)
    local l2 = string.format("Dmg: %s | Peak: %s | Hits: %d | Kills: %d",
        fmt_num(dmg_out), fmt_num(peak_hit), hits_out, kills)
    hud:set_text(hud_l1, trim_text(l1, 125))
    hud:set_text(hud_l2, trim_text(l2, 125))
    panel:set_text(panel_summary, trim_text(l1 .. " | Heavy: " .. tostring(heavy_out) .. " | Taken: " .. fmt_num(dmg_in), 125))

    local dl1 = string.format("Diag: world=%s actors=%d near=%d cands=%d shown=%d filt=%d | %s",
        diag.world and "Y" or "N", diag.total_actors, diag.near, diag.cands, diag.shown, cfg.np_filter, diag.cam)
    local dl2 = string.format("Stats: ok=%d fail=%d | pfac=%d tgt=%d | err=%s",
        diag.stats_ok, diag.stats_fail, diag.pfac, diag.tgt_key, diag.last_err)
    local dl3 = string.format("UI: map=%s menu=%s cut=%s scale=%.2f suppressed=%s",
        diag.map_open and "OPEN" or "N", diag.menu_open and "OPEN" or "N", diag.cutscene and "Y" or "N",
        diag.menu_scale, diag.suppressed and "YES" or "N")
    panel:set_text(diag_l1, trim_text(dl1, 125))
    panel:set_text(diag_l2, trim_text(dl2, 125))
    panel:set_text(diag_l3, trim_text(dl3, 125))
    panel:set_text(diag_l4, trim_text("Near: " .. tostring(diag.near_dbg or "--"), 125))
end)
