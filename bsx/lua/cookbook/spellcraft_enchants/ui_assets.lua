-- Panel 2 (VFX Browser, Extra Triggers, Diagnostics) for Weapon Enchants & VFX Studio.
local M = {}

function M.build(ctx, P, C, U, theme_dark)
    local trim_text = P.trim_text
    local FILTER_CATEGORIES = P.FILTER_CATEGORIES

    local p_assets = bsx.ui.panel("Weapon VFX: Assets & Diag")
    p_assets:set_theme(theme_dark)
    p_assets:begin_tab_bar("asset_tabs")

    p_assets:tab("VFX Browser")
    local vfx_sel_lbl = p_assets:text("VFX: (loading...)")
    p_assets:input_text("Filter .effect", "", function(q) U.refresh_vfx_browser(q) end, { live = true })
    p_assets:combo("Category", FILTER_CATEGORIES, 1, function(i) ctx.vfx_filter_cat = i; U.refresh_vfx_browser(ctx.vfx_query) end)
    p_assets:same_line()
    p_assets:checkbox("Hide Smoke/Dust", true, function(v) ctx.vfx_hide_noise = (v == true); U.refresh_vfx_browser(ctx.vfx_query) end)
    local vfx_listbox = p_assets:listbox("Game .effect Catalog", {}, { height = 200, searchable = false }, function(_, lbl)
        if type(lbl) == "string" and #lbl > 0 then
            ctx.selected_vfx_path = lbl
            p_assets:set_text(vfx_sel_lbl, trim_text("VFX: " .. lbl, 120))
        end
    end)
    p_assets:button("Preview Ahead (3.5s)", function() ctx.preview_vfx(ctx.selected_vfx_path, "front") end)
    p_assets:same_line()
    p_assets:button("Attach Socket (4s)", function() ctx.preview_vfx(ctx.selected_vfx_path, "weapon", nil, ctx.selected_enchant()) end)
    p_assets:button("-> Weapon Aura", function() ctx.selected_enchant().effect = ctx.selected_vfx_path; ctx.save_stores(); U.sync_enchant_editor_ui() end)
    p_assets:same_line()
    p_assets:button("-> Weapon Hit", function() ctx.selected_enchant().hit_effect = ctx.selected_vfx_path; ctx.save_stores(); U.sync_enchant_editor_ui() end)
    p_assets:same_line()
    p_assets:button("-> Weapon Kill", function() ctx.selected_enchant().kill_effect = ctx.selected_vfx_path; ctx.save_stores(); U.sync_enchant_editor_ui() end)
    p_assets:end_tab()

    p_assets:tab("Extra Triggers")
    local only_low_hp = p_assets:checkbox("Only Below Low-HP", false, function(v) ctx.selected_enchant().only_low_hp = (v == true); ctx.save_stores() end)
    local low_hp = p_assets:slider("Low-HP Threshold", 0.10, 0.90, 0.45, function(v) ctx.selected_enchant().low_hp_pct = v; ctx.save_stores() end)
    local only_surge = p_assets:checkbox("Only After Guard/Evade", false, function(v) ctx.selected_enchant().only_guard_surge = (v == true); ctx.save_stores() end)
    local surge = p_assets:slider("Guard/Evade Surge (s)", 1.0, 20.0, 6.0, function(v) ctx.selected_enchant().surge_dur = v; ctx.save_stores() end)
    local req_hk = p_assets:checkbox("Require Hotkey Toggle", false, function(v) ctx.selected_enchant().require_hotkey = (v == true); ctx.save_stores() end)
    local hk_in
    local weap_hk_cap = p_assets:hotkey("Toggle Hotkey", "", function(ch)
        ctx.selected_enchant().hotkey = ch or ""; p_assets:set_value(hk_in, ch or "")
        ctx.save_stores(); ctx.rebuild_hotkeys()
    end)
    hk_in = p_assets:input_text("Hotkey Text", "", function(t)
        ctx.selected_enchant().hotkey = t; p_assets:set_value(weap_hk_cap, t); ctx.save_stores(); ctx.rebuild_hotkeys()
    end)
    p_assets:button("Toggle Active Now", function()
        local e = ctx.selected_enchant()
        e.manual_active = not e.manual_active
        ctx.save_stores(); U.sync_enchant_editor_ui()
    end)
    local replay = p_assets:checkbox("Auto-Replay Loop", true, function(v) ctx.selected_enchant().auto_replay = (v == true); ctx.save_stores() end)
    p_assets:end_tab()

    p_assets:tab("Diagnostics")
    local cap_lbl = p_assets:text("VFX API: waiting...")
    local socks_lbl = p_assets:text("Sockets: waiting...")
    local active_lbl = p_assets:text("Active VFX: 0")
    local diag_lbl = p_assets:text("Diag: Ready")
    p_assets:button("Stop All VFX", function() ctx.stop_all() end)
    p_assets:button("Reset Weapon Enchants", function()
        for id in pairs(ctx.enchant_runtime) do ctx.stop_enchant_vfx(id, 0.05) end
        ctx.enchants = P.default_enchants()
        ctx.sel_ench_idx = 1
        ctx.save_stores(); U.sync_enchant_editor_ui(); ctx.rebuild_hotkeys()
        bsx.ui.toast("Reset Weapon Enchants to defaults", { level = "ok" })
    end)
    p_assets:end_tab()
    p_assets:end_tab_bar()

    return {
        p_assets = p_assets,
        vfx_sel_lbl = vfx_sel_lbl,
        vfx_listbox = vfx_listbox,
        cap_lbl = cap_lbl,
        socks_lbl = socks_lbl,
        active_lbl = active_lbl,
        diag_lbl = diag_lbl,
        only_low_hp = only_low_hp,
        low_hp = low_hp,
        only_surge = only_surge,
        surge = surge,
        req_hk = req_hk,
        weap_hk_cap = weap_hk_cap,
        hk_in = hk_in,
        replay = replay,
    }
end

return M
