-- 2-Panel BSX UI Studio for spellcraft_enchants (Weapon Enchants + Assets & Diag).
local M = {}

function M.build(ctx, P, C)
    local U = {}
    local clamp, trim_text, copy_shallow, index_of = P.clamp, P.trim_text, P.copy_shallow, P.index_of
    local ELEMENTS, FILTER_CATEGORIES, GIZMO_MODES = P.ELEMENTS, P.FILTER_CATEGORIES, P.GIZMO_MODES

    local THEME_DARK = { accent = "#3B82F6", header = "#1E2532", child_bg = "#12151C", border = "#334155" }

    local p_weap, p_assets
    local weap_hdr_lbl, weap_prof_combo, weap_hk_cap, weap_widgets = nil, nil, nil, {}
    local vfx_sel_lbl, vfx_listbox = nil, nil
    local cap_lbl, socks_lbl, active_lbl, diag_lbl

    local enchant_summary_tag = P.enchant_summary_tag

    function U.sync_enchant_editor_ui()
        local e = ctx.selected_enchant()
        local no_scan = not ctx.boot_complete
        local pose = (ctx.active_edit_pose and ctx.active_edit_pose(e)) or "drawn"
        local pdata = P.get_pose(e, pose)
        local items = {}
        for i, item in ipairs(ctx.enchants) do
            items[i] = { label = trim_text(item.name, 100), category = enchant_summary_tag(item) }
        end
        if weap_prof_combo then p_weap:set_items(weap_prof_combo, items, ctx.sel_ench_idx) end
        if weap_hdr_lbl then
            local rt = ctx.enchant_runtime[e.id]
            local wfx = C.resolve_vfx(e.effect, e.element, "weapon", no_scan)
            local short_w = (#wfx > 0) and (wfx:match("([^/]+)$") or wfx) or "(none)"
            local sock_s
            if e.show_sheathed and e.sheathed_separate ~= false then
                local ds = (type(e.socket) == "string" and #e.socket > 0) and e.socket or "(auto)"
                local ss = (type(e.sheathed_socket) == "string" and #e.sheathed_socket > 0) and e.sheathed_socket or "(auto)"
                sock_s = string.format("Drawn=%s | Sheath=%s", ds, ss)
            else
                sock_s = "Sock=" .. ((type(pdata.socket) == "string" and #pdata.socket > 0) and pdata.socket or "(auto)")
            end
            local st_txt = not e.enabled and "OFF" or ((rt and rt.active) and "ACTIVE" or "STANDBY")
            p_weap:set_text(weap_hdr_lbl, trim_text(string.format("%s [%s] | %s | VFX=%s",
                e.name, st_txt, sock_s, short_w), 120))
        end
        local w = weap_widgets
        if w.enabled then p_weap:set_value(w.enabled, e.enabled == true) end
        if w.show_drawn then p_weap:set_value(w.show_drawn, e.show_drawn ~= false) end
        if w.show_sheathed then p_weap:set_value(w.show_sheathed, e.show_sheathed == true) end
        if w.only_combat then p_weap:set_value(w.only_combat, e.only_in_combat == true) end
        if w.proc_on then p_weap:set_value(w.proc_on, e.proc_on_hit == true) end

        if w.name then p_weap:set_value(w.name, e.name or "") end
        if w.effect then p_weap:set_value(w.effect, e.effect or "") end
        if w.el then p_weap:set_value(w.el, index_of(ELEMENTS, e.element)) end
        if w.use_col then p_weap:set_value(w.use_col, e.use_color_override == true) end
        if w.color then p_weap:set_value(w.color, e.color or "#FF6B1AFF") end
        if w.emissive then p_weap:set_value(w.emissive, e.emissive_color or "#FF8833FF") end
        if w.glow then p_weap:set_value(w.glow, e.glow_intensity or 1.5) end
        if w.opacity then p_weap:set_value(w.opacity, e.opacity or 1.0) end
        if w.p_scale then p_weap:set_value(w.p_scale, e.particle_scale or 1.0) end
        if w.spawn_cnt then p_weap:set_value(w.spawn_cnt, e.spawn_count or 0) end
        if w.speed then p_weap:set_value(w.speed, e.speed or 1.0) end

        if w.gizmo_on then p_weap:set_value(w.gizmo_on, ctx.gizmo_enabled == true) end
        if w.gizmo_mode then p_weap:set_value(w.gizmo_mode, ctx.gizmo_mode or 1) end
        if w.gizmo_snap then p_weap:set_value(w.gizmo_snap, ctx.gizmo_snap == true) end
        if w.slowmo_edit then p_weap:set_value(w.slowmo_edit, ctx.slowmo_edit == true) end
        if w.sheathed_sep then p_weap:set_value(w.sheathed_sep, e.sheathed_separate == true) end
        if w.sock_view then p_weap:set_value(w.sock_view, ctx.socket_view or 1) end
        if w.sock_sort then p_weap:set_value(w.sock_sort, ctx.socket_sort or 1) end
        if w.edit_pose then p_weap:set_value(w.edit_pose, ctx.edit_pose_mode or 1) end
        if w.sock_in then p_weap:set_value(w.sock_in, pdata.socket or "") end
        if w.scale then p_weap:set_value(w.scale, pdata.scale or 0.75) end
        if w.ox then p_weap:set_value(w.ox, pdata.offset_x or 0.0) end
        if w.oy then p_weap:set_value(w.oy, pdata.offset_y or 0.0) end
        if w.oz then p_weap:set_value(w.oz, pdata.offset_z or 0.0) end
        if w.rx then p_weap:set_value(w.rx, pdata.rx or 0.0) end
        if w.ry then p_weap:set_value(w.ry, pdata.ry or 0.0) end
        if w.rz then p_weap:set_value(w.rz, pdata.rz or 0.0) end
        if w.blade_axis then p_weap:set_value(w.blade_axis, index_of(P.BLADE_AXES, pdata.blade_axis or "auto")) end
        if w.blade_len then p_weap:set_value(w.blade_len, pdata.blade_len or 0.90) end
        if w.pose_tip_lbl then
            p_weap:set_text(w.pose_tip_lbl, P.format_pose_tip(ctx, e, pose))
        end
        if w.sock_combo and ctx.live_sockets and #ctx.live_sockets > 0 then
            if ctx.rebuild_socket_list then
                ctx.rebuild_socket_list()
            elseif ctx.sorted_sockets and #ctx.sorted_sockets > 0 then
                local sel = 1
                for i = 1, #ctx.sorted_sockets do
                    if ctx.sorted_sockets[i].raw == pdata.socket then sel = i; break end
                end
                ctx.socket_idx = sel
                U.set_sockets(ctx.sorted_sockets, sel)
            end
        end

        if p_assets then
            if w.only_low_hp then p_assets:set_value(w.only_low_hp, e.only_low_hp == true) end
            if w.low_hp then p_assets:set_value(w.low_hp, e.low_hp_pct or 0.45) end
            if w.only_surge then p_assets:set_value(w.only_surge, e.only_guard_surge == true) end
            if w.surge then p_assets:set_value(w.surge, e.surge_dur or 6.0) end
            if w.req_hk then p_assets:set_value(w.req_hk, e.require_hotkey == true) end
            if w.hk_in then p_assets:set_value(w.hk_in, e.hotkey or "") end
            if weap_hk_cap then p_assets:set_value(weap_hk_cap, e.hotkey or "") end
            if w.replay then p_assets:set_value(w.replay, e.auto_replay ~= false) end
        end

        if w.req_act then p_weap:set_value(w.req_act, e.require_active ~= false) end
        if w.chance then p_weap:set_value(w.chance, e.proc_chance or 100) end
        if w.cd then p_weap:set_value(w.cd, e.proc_cd or 0.65) end
        if w.flat then p_weap:set_value(w.flat, e.proc_flat_dmg or 0) end
        if w.pct then p_weap:set_value(w.pct, e.proc_pct_dmg or 0.0) end
        if w.spl_dmg then p_weap:set_value(w.spl_dmg, e.splash_dmg or 0) end
        if w.spl_rad then p_weap:set_value(w.spl_rad, e.splash_radius or 3.5) end
        if w.kb then p_weap:set_value(w.kb, e.knockback or 0.0) end
        if w.groggy then p_weap:set_value(w.groggy, e.groggy or 0) end
        if w.heal then p_weap:set_value(w.heal, e.heal_self or 0) end
        if w.hitstop then p_weap:set_value(w.hitstop, e.hitstop_ms or 0) end
        if w.hit_fx then p_weap:set_value(w.hit_fx, e.hit_effect or "") end
        if w.kill_fx then p_weap:set_value(w.kill_fx, e.kill_effect or "") end
        if w.kill_dmg then p_weap:set_value(w.kill_dmg, e.kill_splash_dmg or 0) end
    end

    function U.refresh_vfx_browser(q, update_weapon_picker)
        ctx.vfx_query = tostring(q or "")
        C.ensure_vfx_catalog(false)
        local qlo = ctx.vfx_query:lower()
        local want_weap = (update_weapon_picker == true) or (not ctx._weap_picker_populated)
        local out, weap_out = {}, {}
        local e = want_weap and ctx.selected_enchant() or nil
        local cur_fx = e and e.effect or ""
        local weap_sel = 0
        for i = 1, #ctx.vfx_catalog_all do
            local entry = ctx.vfx_catalog_all[i]
            local disp = entry.disp or trim_text(entry.path, 120)
            if want_weap and not entry.is_noise and #weap_out < 800 then
                weap_out[#weap_out + 1] = { label = disp, category = entry.element .. " | " .. entry.kind }
                if cur_fx == entry.path then weap_sel = #weap_out end
            end
            local ok = true
            if ctx.vfx_hide_noise and entry.is_noise then ok = false end
            if ok and #qlo > 0 and not entry.low:find(qlo, 1, true) then ok = false end
            if ok and ctx.vfx_filter_cat == 2 and entry.kind ~= "level" then ok = false end
            if ok and ctx.vfx_filter_cat == 3 and entry.kind ~= "action" then ok = false end
            if ok and ctx.vfx_filter_cat >= 4 and entry.element ~= FILTER_CATEGORIES[ctx.vfx_filter_cat] then ok = false end
            if ok and #out < 800 then
                out[#out + 1] = { label = disp, category = entry.kind .. " | " .. entry.element }
            end
        end
        ctx.vfx_browser_items = out
        local sel = 1
        for i = 1, #out do if out[i].label == ctx.selected_vfx_path then sel = i; break end end
        if vfx_listbox then p_assets:set_items(vfx_listbox, out, (#out > 0) and sel or 0) end
        if vfx_sel_lbl then p_assets:set_text(vfx_sel_lbl, trim_text("VFX (" .. #out .. "): " .. ctx.selected_vfx_path, 120)) end
        if want_weap and weap_widgets.fx_picker then
            p_weap:set_items(weap_widgets.fx_picker, weap_out, (#weap_out > 0) and (weap_sel > 0 and weap_sel or 1) or 0)
            if #weap_out > 0 then ctx._weap_picker_populated = true end
        end
    end

    function U.set_sockets(items, sel)
        if not weap_widgets.sock_combo then return end
        local list = {}
        for i = 1, #items do
            local v = items[i]
            if type(v) == "table" then list[i] = { label = trim_text(v.label or "", 110), category = tostring(v.category or "socket") }
            else list[i] = { label = trim_text(v, 110), category = "socket" } end
        end
        p_weap:set_items(weap_widgets.sock_combo, list, sel)
    end

    function U.update_diag(active_ench_cnt, act_count, pk, pfac, vav)
        if cap_lbl and vav then
            p_assets:set_text(cap_lbl, trim_text(string.format("VFX: spawn=%s params=%s socks=%s cat=%d fails=%d | PK=%d Fac=%d",
                vav.can_spawn and "Y" or "N", vav.can_params and "Y" or "N",
                vav.can_sockets and "Y" or "N", #ctx.vfx_catalog_all, vav.failed_spawns or 0, pk, pfac or -1), 120))
        end
        if socks_lbl then
            p_assets:set_text(socks_lbl, trim_text("Sockets: " .. tostring(#ctx.live_sockets) .. " (" .. (ctx.live_sockets[1] or "none") .. ")", 120))
        end
        if active_lbl then
            p_assets:set_text(active_lbl, trim_text(string.format("Active Enchants=%d | Native VFX=%d", active_ench_cnt, act_count), 120))
        end
        if diag_lbl then
            p_assets:set_text(diag_lbl, trim_text("Diag: " .. ctx.last_diag_str, 120))
        end
    end

    -- PANEL 1: Weapon Enchants (checkbox triggers, any .effect picker, color/glow/intensity, 3D gizmo)
    p_weap = bsx.ui.panel("Weapon Enchants")
    p_weap:set_theme(THEME_DARK)
    weap_hdr_lbl = p_weap:text("Weapon Layer")
    p_weap:checkbox("Enabled", ctx.cfg.enabled, function(v) ctx.cfg.enabled = (v == true); ctx.save_cfg() end)
    p_weap:same_line()
    p_weap:checkbox("Deal Dmg", ctx.cfg.deal_damage, function(v) ctx.cfg.deal_damage = (v == true); ctx.save_cfg() end)
    p_weap:same_line()
    p_weap:checkbox("Jolt", ctx.cfg.cam_jolt, function(v) ctx.cfg.cam_jolt = (v == true); ctx.save_cfg() end)
    p_weap:same_line()
    p_weap:button("Save Profiles", function() ctx.save_cfg(true); ctx.save_stores(true); bsx.ui.toast("Saved Weapon Enchants", { level = "ok" }) end)
    weap_prof_combo = p_weap:listbox("Weapon Layers", { { label = "(loading)", category = "" } }, { height = 96, searchable = false }, function(i)
        if i then ctx.sel_ench_idx = i; U.sync_enchant_editor_ui() end
    end)
    weap_widgets.enabled = p_weap:checkbox("Layer Enabled", false, function(v)
        local e = ctx.selected_enchant()
        e.enabled = (v == true)
        ctx.save_stores(); U.sync_enchant_editor_ui()
    end)
    p_weap:same_line()
    p_weap:button("+ New Custom", function()
        local nw = P.make_blank_enchant(nil, "Custom Layer " .. tostring(#ctx.enchants + 1))
        nw.element = "custom"
        nw.enabled = true
        nw.show_drawn = true
        nw.show_sheathed = true
        ctx.enchants[#ctx.enchants + 1] = nw
        ctx.sel_ench_idx = #ctx.enchants; ctx.save_stores(); U.sync_enchant_editor_ui(); ctx.rebuild_hotkeys()
    end)
    p_weap:same_line()
    p_weap:button("Clone", function()
        local cp = copy_shallow(ctx.selected_enchant())
        cp.id = "ench_" .. tostring(math.floor(os.clock() * 1000)) .. "_" .. tostring(#ctx.enchants + 1)
        cp.name = cp.name .. " Copy"; cp.hotkey = ""
        ctx.enchants[#ctx.enchants + 1] = cp; ctx.sel_ench_idx = #ctx.enchants
        ctx.save_stores(); U.sync_enchant_editor_ui(); ctx.rebuild_hotkeys()
    end)
    p_weap:same_line()
    p_weap:button("Delete", function()
        if #ctx.enchants <= 1 then return end
        ctx.stop_enchant_vfx(ctx.selected_enchant().id, 0.1)
        table.remove(ctx.enchants, ctx.sel_ench_idx)
        ctx.sel_ench_idx = math.floor(clamp(ctx.sel_ench_idx, 1, #ctx.enchants))
        ctx.save_stores(); U.sync_enchant_editor_ui(); ctx.rebuild_hotkeys()
    end)
    p_weap:same_line()
    p_weap:button("Preview (4s)", function()
        local e = ctx.selected_enchant()
        ctx.preview_vfx(C.resolve_vfx(e.effect, e.element, "weapon"), "weapon", nil, e)
    end)

    weap_widgets.show_drawn = p_weap:checkbox("When Drawn", true, function(v)
        ctx.selected_enchant().show_drawn = (v == true); ctx.save_stores(); U.sync_enchant_editor_ui()
    end)
    p_weap:same_line()
    weap_widgets.show_sheathed = p_weap:checkbox("When Sheathed", false, function(v)
        ctx.selected_enchant().show_sheathed = (v == true); ctx.save_stores(); U.sync_enchant_editor_ui()
    end)
    p_weap:same_line()
    weap_widgets.only_combat = p_weap:checkbox("Only In Combat", false, function(v)
        ctx.selected_enchant().only_in_combat = (v == true); ctx.save_stores(); U.sync_enchant_editor_ui()
    end)
    p_weap:same_line()
    weap_widgets.proc_on = p_weap:checkbox("Trigger On Hit", true, function(v)
        ctx.selected_enchant().proc_on_hit = (v == true); ctx.save_stores(); U.sync_enchant_editor_ui()
    end)

    p_weap:begin_tab_bar("weap_tabs")

    p_weap:tab("Effect & Look")
    weap_widgets.name = p_weap:input_text("Layer Name", "", function(t) if #t > 0 then ctx.selected_enchant().name = t; ctx.save_stores(); U.sync_enchant_editor_ui() end end)
    weap_widgets.fx_picker = p_weap:listbox("Pick Any .effect", { { label = "(enter world to load)", category = "" } }, { height = 132, searchable = true }, function(_, lbl)
        if type(lbl) == "string" and #lbl > 0 and lbl:sub(1, 1) ~= "(" then
            local e = ctx.selected_enchant()
            e.effect = lbl
            ctx.selected_vfx_path = lbl
            ctx.save_stores(); U.sync_enchant_editor_ui()
        end
    end)
    weap_widgets.effect = p_weap:input_text("Custom .effect Path", "", function(t) ctx.selected_enchant().effect = t; ctx.save_stores(); U.sync_enchant_editor_ui() end)
    p_weap:same_line()
    p_weap:button("Use Auto", function() ctx.selected_enchant().effect = ""; ctx.save_stores(); U.sync_enchant_editor_ui() end)
    weap_widgets.el = p_weap:combo("Element Tag", ELEMENTS, 1, function(i) ctx.selected_enchant().element = ELEMENTS[i]; ctx.save_stores(); U.sync_enchant_editor_ui() end)
    weap_widgets.use_col = p_weap:checkbox("Custom Color / Glow", false, function(v)
        ctx.selected_enchant().use_color_override = (v == true); ctx.save_stores(); U.sync_enchant_editor_ui()
    end)
    p_weap:same_line()
    weap_widgets.color = p_weap:color("Tint Color", "#FF6B1AFF", function(_, hex)
        local e = ctx.selected_enchant(); e.color = hex; e.use_color_override = true
        if weap_widgets.use_col then p_weap:set_value(weap_widgets.use_col, true) end
        ctx.save_stores()
    end)
    p_weap:same_line()
    weap_widgets.emissive = p_weap:color("Glow Color", "#FF8833FF", function(_, hex)
        local e = ctx.selected_enchant(); e.emissive_color = hex; e.use_color_override = true
        if weap_widgets.use_col then p_weap:set_value(weap_widgets.use_col, true) end
        ctx.save_stores()
    end)
    weap_widgets.glow = p_weap:slider("Glow Intensity", 0.0, 12.0, 1.5, function(v)
        local e = ctx.selected_enchant(); e.glow_intensity = v; e.use_color_override = true
        if weap_widgets.use_col then p_weap:set_value(weap_widgets.use_col, true) end
        ctx.save_stores()
    end)
    weap_widgets.opacity = p_weap:slider("Opacity", 0.05, 3.0, 1.0, function(v)
        local e = ctx.selected_enchant(); e.opacity = v; e.use_color_override = true
        if weap_widgets.use_col then p_weap:set_value(weap_widgets.use_col, true) end
        ctx.save_stores()
    end)
    weap_widgets.p_scale = p_weap:slider("Particle Size", 0.1, 4.0, 1.0, function(v)
        local e = ctx.selected_enchant(); e.particle_scale = v; e.use_color_override = true
        if weap_widgets.use_col then p_weap:set_value(weap_widgets.use_col, true) end
        ctx.save_stores()
    end)
    weap_widgets.spawn_cnt = p_weap:slider("Burst / Density (0=Auto)", 0, 100, 0, function(v)
        local e = ctx.selected_enchant(); e.spawn_count = math.floor(v + 0.5); e.use_color_override = true
        if weap_widgets.use_col then p_weap:set_value(weap_widgets.use_col, true) end
        ctx.save_stores()
    end)
    weap_widgets.speed = p_weap:slider("Playback Speed", 0.1, 4.0, 1.0, function(v) ctx.selected_enchant().speed = v; ctx.save_stores() end)
    p_weap:button("Reset Look", function()
        local e = ctx.selected_enchant()
        e.use_color_override, e.glow_intensity, e.opacity, e.particle_scale, e.spawn_count, e.speed = false, 1.5, 1.0, 1.0, 0, 1.0
        ctx.save_stores(); U.sync_enchant_editor_ui()
    end)
    p_weap:end_tab()

    p_weap:tab("Position & 3D Gizmo")
    weap_widgets.gizmo_on = p_weap:checkbox("3D Gizmo", false, function(v)
        ctx.gizmo_enabled = (v == true)
        if not ctx.gizmo_enabled and ctx.clear_gizmo then ctx.clear_gizmo() end
    end)
    p_weap:same_line()
    weap_widgets.gizmo_snap = p_weap:checkbox("Snap", false, function(v) ctx.gizmo_snap = (v == true) end)
    p_weap:same_line()
    weap_widgets.sheathed_sep = p_weap:checkbox("Separate Sheathed Slot", false, function(v)
        local e = ctx.selected_enchant()
        local on = (v == true)
        if not on and e.sheathed_separate ~= false and ctx.active_edit_pose(e) == "sheathed" then
            P.copy_sheathed_to_drawn(e)
        elseif on and (type(e.sheathed_socket) ~= "string" or #e.sheathed_socket == 0) then
            P.copy_drawn_to_sheathed(e)
        end
        e.sheathed_separate = on
        ctx.save_stores(); U.sync_enchant_editor_ui()
    end)
    weap_widgets.slowmo_edit = p_weap:checkbox("Slow-Mo Edit (0.1x while open)", false, function(v)
        ctx.slowmo_edit = (v == true)
    end)
    weap_widgets.gizmo_mode = p_weap:combo("Gizmo Mode", GIZMO_MODES, 1, function(i) ctx.gizmo_mode = i or 1 end)
    weap_widgets.edit_pose = p_weap:combo("Editing Pose", P.EDIT_POSES, 1, function(i)
        ctx.edit_pose_mode = i or 1
        U.sync_enchant_editor_ui()
    end)
    weap_widgets.pose_tip_lbl = p_weap:text("Editing: Drawn Slot | Drag 3D Gizmo on selected socket (Shift = fine).")
    local function pick_quick_sock(raw)
        local e = ctx.selected_enchant()
        P.set_pose_field(e, ctx.active_edit_pose(e), "socket", raw)
        p_weap:set_value(weap_widgets.sock_in, raw)
        ctx.save_stores(); U.sync_enchant_editor_ui()
    end
    p_weap:button("@MainWeapon", function() pick_quick_sock("part:@MainWeapon") end)
    p_weap:same_line()
    p_weap:button("@SubWeapon", function() pick_quick_sock("part:@SubWeapon") end)
    p_weap:same_line()
    p_weap:button("@Ranged", function() pick_quick_sock("part:@RangedWeapon") end)
    p_weap:same_line()
    p_weap:button("Refresh", function()
        if ctx.refresh_sockets_now then ctx.refresh_sockets_now() end
    end)
    weap_widgets.sock_view = p_weap:combo("Socket View", P.SOCKET_VIEWS, 1, function(i)
        ctx.socket_view = i or 1
        if ctx.rebuild_socket_list then ctx.rebuild_socket_list() end
    end)
    weap_widgets.sock_sort = p_weap:combo("Socket Sort", P.SOCKET_SORTS, 1, function(i)
        ctx.socket_sort = i or 1
        if ctx.rebuild_socket_list then ctx.rebuild_socket_list() end
    end)
    weap_widgets.sock_combo = p_weap:listbox("Skeleton & Weapon Sockets", { { label = "(enter world)", category = "" } }, { height = 260, searchable = true }, function(i, lbl)
        if not i then return end
        ctx.socket_idx = i
        local s_entry = ctx.sorted_sockets and ctx.sorted_sockets[i] or nil
        local pick = (s_entry and s_entry.raw) or ctx.live_sockets[i] or (type(lbl) == "string" and lbl or nil)
        if pick and #pick > 0 and pick:sub(1, 1) ~= "(" then
            local e = ctx.selected_enchant()
            local pose = ctx.active_edit_pose(e)
            P.set_pose_field(e, pose, "socket", pick)
            p_weap:set_value(weap_widgets.sock_in, pick)
            ctx.save_stores(); U.sync_enchant_editor_ui()
        end
    end)
    weap_widgets.sock_in = p_weap:input_text("Socket Override", "", function(t)
        local e = ctx.selected_enchant()
        P.set_pose_field(e, ctx.active_edit_pose(e), "socket", t)
        ctx.save_stores(); U.sync_enchant_editor_ui()
    end)
    weap_widgets.scale = p_weap:slider("Overall Scale", 0.05, 5.0, 0.75, function(v)
        local e = ctx.selected_enchant(); P.set_pose_field(e, ctx.active_edit_pose(e), "scale", v); ctx.save_stores()
    end)
    weap_widgets.ox = p_weap:slider("Offset X (m)", -2.0, 2.0, 0.0, function(v)
        local e = ctx.selected_enchant(); P.set_pose_field(e, ctx.active_edit_pose(e), "offset_x", v); ctx.save_stores()
    end)
    weap_widgets.oy = p_weap:slider("Offset Y (m)", -2.0, 2.0, 0.0, function(v)
        local e = ctx.selected_enchant(); P.set_pose_field(e, ctx.active_edit_pose(e), "offset_y", v); ctx.save_stores()
    end)
    weap_widgets.oz = p_weap:slider("Offset Z (m)", -2.0, 2.0, 0.0, function(v)
        local e = ctx.selected_enchant(); P.set_pose_field(e, ctx.active_edit_pose(e), "offset_z", v); ctx.save_stores()
    end)
    weap_widgets.rx = p_weap:slider("Rotate Pitch X (deg)", -180.0, 180.0, 0.0, function(v)
        local e = ctx.selected_enchant(); P.set_pose_field(e, ctx.active_edit_pose(e), "rx", v); ctx.save_stores()
    end)
    weap_widgets.ry = p_weap:slider("Rotate Yaw Y (deg)", -180.0, 180.0, 0.0, function(v)
        local e = ctx.selected_enchant(); P.set_pose_field(e, ctx.active_edit_pose(e), "ry", v); ctx.save_stores()
    end)
    weap_widgets.rz = p_weap:slider("Rotate Roll Z (deg)", -180.0, 180.0, 0.0, function(v)
        local e = ctx.selected_enchant(); P.set_pose_field(e, ctx.active_edit_pose(e), "rz", v); ctx.save_stores()
    end)
    weap_widgets.blade_axis = p_weap:combo("Blade Axis", P.BLADE_AXIS_LABELS, 1, function(i)
        local e = ctx.selected_enchant()
        P.set_pose_field(e, ctx.active_edit_pose(e), "blade_axis", P.BLADE_AXES[i or 1] or "auto")
        ctx.save_stores(); U.sync_enchant_editor_ui()
    end)
    weap_widgets.blade_len = p_weap:slider("Blade Length (m)", 0.20, 2.50, 0.90, function(v)
        local e = ctx.selected_enchant()
        P.set_pose_field(e, ctx.active_edit_pose(e), "blade_len", v)
        ctx.save_stores()
    end)
    p_weap:button("Blade Base", function()
        local e = ctx.selected_enchant()
        ctx.apply_blade_preset(e, ctx.active_edit_pose(e), 0.0, 0.75)
    end)
    p_weap:same_line()
    p_weap:button("Mid Blade", function()
        local e = ctx.selected_enchant()
        ctx.apply_blade_preset(e, ctx.active_edit_pose(e), 0.5, 0.70)
    end)
    p_weap:same_line()
    p_weap:button("Tip", function()
        local e = ctx.selected_enchant()
        ctx.apply_blade_preset(e, ctx.active_edit_pose(e), 1.0, 0.65)
    end)
    p_weap:same_line()
    p_weap:button("Zero Xform", function()
        local e = ctx.selected_enchant()
        local pose = ctx.active_edit_pose(e)
        P.set_pose_field(e, pose, "offset_x", 0.0)
        P.set_pose_field(e, pose, "offset_y", 0.0)
        P.set_pose_field(e, pose, "offset_z", 0.0)
        P.set_pose_field(e, pose, "rx", 0.0)
        P.set_pose_field(e, pose, "ry", 0.0)
        P.set_pose_field(e, pose, "rz", 0.0)
        P.set_pose_field(e, pose, "scale", 1.0)
        ctx.save_stores(); U.sync_enchant_editor_ui()
    end)
    p_weap:button("Mark Base", function()
        local e = ctx.selected_enchant()
        ctx.mark_blade_point(e, ctx.active_edit_pose(e), "base")
    end)
    p_weap:same_line()
    p_weap:button("Mark Tip", function()
        local e = ctx.selected_enchant()
        ctx.mark_blade_point(e, ctx.active_edit_pose(e), "tip")
    end)
    p_weap:same_line()
    p_weap:button("Clear Cal", function()
        local e = ctx.selected_enchant()
        ctx.clear_blade_calibration(e, ctx.active_edit_pose(e))
    end)
    p_weap:same_line()
    p_weap:button("Drawn->Sheath", function()
        local e = ctx.selected_enchant()
        P.copy_drawn_to_sheathed(e)
        ctx.save_stores(); U.sync_enchant_editor_ui()
        bsx.ui.toast("Copied Drawn slot to Sheathed slot", { level = "ok" })
    end)
    p_weap:same_line()
    p_weap:button("Sheath->Drawn", function()
        local e = ctx.selected_enchant()
        P.copy_sheathed_to_drawn(e)
        ctx.save_stores(); U.sync_enchant_editor_ui()
        bsx.ui.toast("Copied Sheathed slot to Drawn slot", { level = "ok" })
    end)
    p_weap:end_tab()

    p_weap:tab("On-Hit & Kill")
    weap_widgets.req_act = p_weap:checkbox("Only While Active", true, function(v) ctx.selected_enchant().require_active = (v == true); ctx.save_stores() end)
    weap_widgets.chance = p_weap:slider("Proc Chance (%)", 5, 100, 100, function(v) ctx.selected_enchant().proc_chance = math.floor(v + 0.5); ctx.save_stores() end)
    weap_widgets.cd = p_weap:slider("Internal Cooldown (s)", 0.05, 10.0, 0.65, function(v) ctx.selected_enchant().proc_cd = v; ctx.save_stores() end)
    weap_widgets.flat = p_weap:slider("Flat Bonus Damage", 0, 20000, 15, function(v) ctx.selected_enchant().proc_flat_dmg = math.floor(v + 0.5); ctx.save_stores() end)
    weap_widgets.pct = p_weap:slider("Hit Damage Scaling", 0.0, 2.0, 0.15, function(v) ctx.selected_enchant().proc_pct_dmg = v; ctx.save_stores() end)
    weap_widgets.spl_dmg = p_weap:slider("On-Hit Splash Dmg", 0, 20000, 10, function(v) ctx.selected_enchant().splash_dmg = math.floor(v + 0.5); ctx.save_stores() end)
    weap_widgets.spl_rad = p_weap:slider("Splash Radius (m)", 0.0, 15.0, 3.8, function(v) ctx.selected_enchant().splash_radius = v; ctx.save_stores() end)
    weap_widgets.kb = p_weap:slider("On-Hit Knockback", -10.0, 16.0, 2.5, function(v) ctx.selected_enchant().knockback = v; ctx.save_stores() end)
    weap_widgets.groggy = p_weap:slider("On-Hit Groggy", 0, 400, 45, function(v) ctx.selected_enchant().groggy = math.floor(v + 0.5); ctx.save_stores() end)
    weap_widgets.heal = p_weap:slider("On-Hit Self Heal", 0, 8000, 0, function(v) ctx.selected_enchant().heal_self = math.floor(v + 0.5); ctx.save_stores() end)
    weap_widgets.hitstop = p_weap:slider("On-Hit Hitstop (ms)", 0, 200, 0, function(v) ctx.selected_enchant().hitstop_ms = math.floor(v + 0.5); ctx.save_stores() end)
    p_weap:input_text("Search BuffInfo", "", function(q)
        if game.buffs and game.buffs.find and #q >= 2 then
            local ok, res = pcall(game.buffs.find, q, 25)
            if ok and type(res) == "table" and #res > 0 then
                ctx.buff_candidates = res
                local bitems = { { label = "(None)", category = "" } }
                for i, b in ipairs(res) do
                    bitems[i + 1] = { label = trim_text(b.name or "?", 110), category = "row=" .. tostring(b.row) }
                end
                if weap_widgets.buff_combo then p_weap:set_items(weap_widgets.buff_combo, bitems, 1) end
            end
        end
    end)
    weap_widgets.buff_combo = p_weap:listbox("On-Hit Buff Row", { { label = "(Search BuffInfo above)", category = "" } }, { height = 84, searchable = false }, function(i)
        ctx.selected_enchant().buff_row = (i and i > 1 and ctx.buff_candidates[i - 1]) and ctx.buff_candidates[i - 1].row or 0; ctx.save_stores()
    end)
    weap_widgets.hit_fx = p_weap:input_text("On-Hit .effect", "", function(t) ctx.selected_enchant().hit_effect = t; ctx.save_stores() end)
    p_weap:same_line()
    p_weap:button("Use Selected##wh", function() ctx.selected_enchant().hit_effect = ctx.selected_vfx_path; ctx.save_stores(); U.sync_enchant_editor_ui() end)
    weap_widgets.kill_fx = p_weap:input_text("On-Kill .effect", "", function(t) ctx.selected_enchant().kill_effect = t; ctx.save_stores() end)
    p_weap:same_line()
    p_weap:button("Use Selected##wk", function() ctx.selected_enchant().kill_effect = ctx.selected_vfx_path; ctx.save_stores(); U.sync_enchant_editor_ui() end)
    weap_widgets.kill_dmg = p_weap:slider("On-Kill Splash Dmg", 0, 25000, 25, function(v) ctx.selected_enchant().kill_splash_dmg = math.floor(v + 0.5); ctx.save_stores() end)
    p_weap:end_tab()
    p_weap:end_tab_bar()

    -- PANEL 2: Weapon VFX: Assets & Diag (modularized in ui_assets.lua)
    local assets_ui = require("ui_assets").build(ctx, P, C, U, THEME_DARK)
    p_assets = assets_ui.p_assets
    vfx_sel_lbl = assets_ui.vfx_sel_lbl
    vfx_listbox = assets_ui.vfx_listbox
    cap_lbl = assets_ui.cap_lbl
    socks_lbl = assets_ui.socks_lbl
    active_lbl = assets_ui.active_lbl
    diag_lbl = assets_ui.diag_lbl
    weap_widgets.only_low_hp = assets_ui.only_low_hp
    weap_widgets.low_hp = assets_ui.low_hp
    weap_widgets.only_surge = assets_ui.only_surge
    weap_widgets.surge = assets_ui.surge
    weap_widgets.req_hk = assets_ui.req_hk
    weap_hk_cap = assets_ui.weap_hk_cap
    weap_widgets.hk_in = assets_ui.hk_in
    weap_widgets.replay = assets_ui.replay

    return U
end

return M
