-- Smart Memory Trim (Safe-tier, Lua API 7+, zero game addresses)
-- Trims cold pages asynchronously off the FRAME thread at low-impact moments:
-- load completion (world_ready), title screen entry, Alt-Tab idle, or out-of-combat high RAM.

local SECTION = "SmartMemoryTrim"

local enabled = config.bool(SECTION, "Enabled", false)
local trim_world_ready = config.bool(SECTION, "TrimOnWorldReady", false)
local trim_title = config.bool(SECTION, "TrimOnTitleScreen", false)
local trim_alt_tab = config.bool(SECTION, "TrimOnAltTab", false)
local alt_tab_delay = math.max(5, math.min(120, config.int(SECTION, "AltTabDelaySec", 15)))
local auto_threshold = config.bool(SECTION, "AutoThresholdTrim", false)
local threshold_mb = math.max(4096, math.min(32768, config.int(SECTION, "ThresholdMB", 16384)))
local auto_cooldown = math.max(60, math.min(1800, config.int(SECTION, "AutoCooldownSec", 300)))
local show_toast = config.bool(SECTION, "ShowToast", true)

local last_auto_trim_clock = -9999.0
local unfocused_since = nil
local alt_tab_trimmed = false
local title_trimmed = false
local total_freed_mb = 0.0
local trim_count = 0
local last_seen_seq = 0
local last_summary = "No trims run yet"
local pending_trim = nil

local panel = bsx.ui and bsx.ui.panel("Smart Memory Trim") or nil
local ws_txt_id, ws_bar_id, sys_txt_id, last_txt_id, cd_txt_id

local function persist_cfg(key, value)
    config.set(SECTION, key, value)
    pcall(config.save)
end

local function notify(msg, level)
    if show_toast and bsx.ui and bsx.ui.toast then
        bsx.ui.toast(tostring(msg):sub(1, 150), { level = level or "info", duration_ms = 2400 })
    end
end

local function in_combat_or_cutscene()
    if type(game) ~= "table" or type(game.player_state) ~= "function" then
        return false
    end
    local ok, st = pcall(game.player_state)
    return ok and type(st) == "table" and (st.in_battle == true or st.in_cutscene == true)
end

local function refresh_ui(info)
    if not panel or not bsx.memory then return end
    info = info or bsx.memory.info()
    if not info then return end

    if not pending_trim and (info.last_trim_seq or 0) > last_seen_seq then
        last_seen_seq = info.last_trim_seq
    end

    local ws = info.working_set_mb or 0
    local peak = info.peak_working_set_mb or 0
    local priv = info.private_mb or 0
    local sys_tot = info.system_total_mb or 0
    local sys_avail = info.system_avail_mb or 0
    local sys_pct = info.system_load_pct or 0
    local rem = info.cooldown_remaining_sec or 0
    local focus_str = info.window_focused and "focused" or "unfocused"

    if ws_txt_id then
        panel:set_text(ws_txt_id, string.format("Working Set: %.0f MB  |  Peak: %.0f MB  |  Private: %.0f MB", ws, peak, priv):sub(1, 120))
    end
    if ws_bar_id then
        local frac = (sys_tot > 0) and math.max(0.0, math.min(1.0, ws / sys_tot)) or 0.0
        panel:set_value(ws_bar_id, frac)
        panel:set_text(ws_bar_id, string.format("%.0f / %.0f MB (Threshold %d MB)", ws, sys_tot, threshold_mb):sub(1, 120))
    end
    if sys_txt_id then
        panel:set_text(sys_txt_id, string.format("System RAM: %d%% used (%.0f MB free)  |  Window: %s", sys_pct, sys_avail, focus_str):sub(1, 120))
    end
    if last_txt_id then
        panel:set_text(last_txt_id, string.format("Last: %s  |  Total: %.0f MB (%d runs)", last_summary, total_freed_mb, trim_count):sub(1, 120))
    end
    if cd_txt_id then
        if info.trim_in_progress then
            panel:set_text(cd_txt_id, "Host cooldown: trimming in background...")
        elseif rem > 0.05 then
            panel:set_text(cd_txt_id, string.format("Host cooldown: %.1fs remaining", rem))
        else
            panel:set_text(cd_txt_id, "Host cooldown: ready")
        end
    end
end

local function poll_pending_trim()
    if not pending_trim or not bsx.memory then return end
    local info = bsx.memory.info()
    if info and (info.last_trim_seq or 0) > pending_trim.seen_seq and not info.trim_in_progress then
        last_seen_seq = info.last_trim_seq
        local b = info.last_trim_before_mb or pending_trim.before_mb or 0
        local a = info.last_trim_after_mb or b
        local freed = info.last_trim_freed_mb or math.max(0, b - a)
        trim_count = trim_count + 1
        total_freed_mb = total_freed_mb + freed
        last_auto_trim_clock = os.clock()
        last_summary = string.format("[%s] %.0f -> %.0f MB (-%.0f MB)", pending_trim.cause, b, a, freed)
        bsx.log(last_summary)
        if pending_trim.manual or pending_trim.cause ~= "title_screen" then
            notify(string.format("RAM trimmed (%s): -%.0f MB (now %.0f MB)", pending_trim.cause, freed, a), "ok")
        end
        pending_trim = nil
        refresh_ui(info)
        return
    end

    pending_trim.polls = pending_trim.polls + 1
    if pending_trim.polls < 40 then
        bsx.after(200, poll_pending_trim)
    else
        last_summary = string.format("[%s] background trim timed out", pending_trim.cause)
        pending_trim = nil
        refresh_ui(info)
    end
end

local function do_trim(cause, manual)
    if not bsx.memory then return false end
    if pending_trim ~= nil then
        if manual then notify("Memory trim already running...", "warn") end
        return false
    end

    local pre = bsx.memory.info()
    if pre then
        last_seen_seq = math.max(last_seen_seq, pre.last_trim_seq or 0)
    end

    local res, err = bsx.memory.trim()
    if not res then
        if manual then
            notify("Memory trim skipped: " .. tostring(err or "cooldown"), "warn")
        end
        if trim_count == 0 then
            last_summary = string.format("%s skipped (%s)", cause, tostring(err or "unavailable"))
        end
        refresh_ui()
        return false
    end

    pending_trim = {
        cause = cause,
        manual = manual == true,
        seen_seq = last_seen_seq,
        polls = 0,
        before_mb = res.before_mb or 0,
    }
    last_summary = string.format("[%s] trimming from %.0f MB...", cause, res.before_mb or 0)
    refresh_ui()
    bsx.after(200, poll_pending_trim)
    return true
end

if panel then
    ws_txt_id = panel:text("Working Set: reading...")
    ws_bar_id = panel:progress(0, "Reading memory...")
    sys_txt_id = panel:text("System RAM: reading...")
    last_txt_id = panel:text("Last: none")
    cd_txt_id = panel:text("Host cooldown: ready")
    panel:button("Trim RAM Now (Ctrl+F8)", function()
        do_trim("manual", true)
    end)
    panel:separator()

    panel:checkbox("Enable auto memory trimming", enabled, function(v)
        enabled = v
        persist_cfg("Enabled", v)
    end)
    panel:checkbox("Trim after load / fast travel (world_ready)", trim_world_ready, function(v)
        trim_world_ready = v
        persist_cfg("TrimOnWorldReady", v)
    end)
    panel:checkbox("Trim once on title screen", trim_title, function(v)
        trim_title = v
        persist_cfg("TrimOnTitleScreen", v)
    end)
    panel:checkbox("Trim when Alt-Tabbed / unfocused", trim_alt_tab, function(v)
        trim_alt_tab = v
        persist_cfg("TrimOnAltTab", v)
    end)
    panel:slider("Alt-Tab idle delay (sec)", 5, 120, alt_tab_delay, function(v)
        alt_tab_delay = math.floor(v + 0.5)
        persist_cfg("AltTabDelaySec", alt_tab_delay)
    end)
    panel:checkbox("Auto-trim above high RAM threshold (out of combat)", auto_threshold, function(v)
        auto_threshold = v
        persist_cfg("AutoThresholdTrim", v)
    end)
    panel:slider("High RAM threshold (MB)", 4096, 32768, threshold_mb, function(v)
        threshold_mb = math.floor(v + 0.5)
        persist_cfg("ThresholdMB", threshold_mb)
        refresh_ui()
    end)
    panel:slider("Min auto-trim interval (sec)", 60, 1800, auto_cooldown, function(v)
        auto_cooldown = math.floor(v + 0.5)
        persist_cfg("AutoCooldownSec", auto_cooldown)
    end)
    panel:checkbox("Show toast notifications", show_toast, function(v)
        show_toast = v
        persist_cfg("ShowToast", v)
    end)
end

bsx.on("world_ready", function()
    title_trimmed = false
    if not (enabled and trim_world_ready) then return end
    bsx.after(300, function()
        if enabled and trim_world_ready then
            do_trim("world_ready", false)
        end
    end)
end)

bsx.on("title_screen", function()
    if enabled and trim_title and not title_trimmed then
        if do_trim("title_screen", false) then
            title_trimmed = true
        end
    end
end)

local ok_hk, hk_err = pcall(bsx.hotkey, "ctrl+f8", function()
    do_trim("hotkey", true)
end)
if not ok_hk then
    bsx.log("Smart Memory Trim hotkey Ctrl+F8 unavailable: " .. tostring(hk_err))
end

local function poll_loop()
    if not bsx.memory then return end
    local info = bsx.memory.info()
    if not info then return end

    local now = os.clock()
    if info.window_focused then
        unfocused_since = nil
        alt_tab_trimmed = false
    elseif enabled and trim_alt_tab and not alt_tab_trimmed then
        unfocused_since = unfocused_since or now
        if (now - unfocused_since) >= alt_tab_delay then
            if do_trim("alt_tab", false) then
                alt_tab_trimmed = true
            end
        end
    end

    if enabled and auto_threshold and info.working_set_mb >= threshold_mb then
        if not info.trim_in_progress and (info.cooldown_remaining_sec or 0) <= 0 and (now - last_auto_trim_clock) >= auto_cooldown then
            if not in_combat_or_cutscene() then
                do_trim("threshold", false)
            end
        end
    end

    refresh_ui(info)
end

refresh_ui()
bsx.every(2000, poll_loop)
bsx.log("Smart Memory Trim loaded (Safe tier, async worker, Ctrl+F8 manual trim)")
