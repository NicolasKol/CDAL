-- FastLoad Companion: Custom Loading Music, Instant Hold, Menu Slow-Mo & Quick-Freeze Trim (Changes tier, Lua API 7+)
local AUDIO_FILE = "loading.wav"

local cfg = {
    fast_hold = config.bool("Companion", "FastHold", true),
    hold_sec = math.max(0.0, math.min(0.5, config.float("Companion", "HoldSeconds", 0.05))),
    menu_scale_on = config.bool("Companion", "CustomMenuScale", false),
    menu_scale = math.max(0.0, math.min(1.0, config.float("Companion", "MenuTimeScale", 0.25))),
    load_music = config.bool("Audio", "LoadingMusic", false),
    music_vol = math.max(0.0, math.min(1.0, config.float("Audio", "Volume", 0.45))),
    freeze_banner = config.bool("QuickFreeze", "ShowBanner", true),
    trim_on_freeze = config.bool("QuickFreeze", "AutoTrim", true)
}

local function save_cfg()
    config.set("Companion", "FastHold", cfg.fast_hold)
    config.set("Companion", "HoldSeconds", cfg.hold_sec)
    config.set("Companion", "CustomMenuScale", cfg.menu_scale_on)
    config.set("Companion", "MenuTimeScale", cfg.menu_scale)
    config.set("Audio", "LoadingMusic", cfg.load_music)
    config.set("Audio", "Volume", cfg.music_vol)
    config.set("QuickFreeze", "ShowBanner", cfg.freeze_banner)
    config.set("QuickFreeze", "AutoTrim", cfg.trim_on_freeze)
    config.save()
end

local frozen = false
local had_banner = false
local loading_voice = nil

-- Generate a soft mono 16-bit PCM chord chime into data/loading.wav when requested
local function write_sample_chime_wav()
    if not (bsx.fs and bsx.fs.write) then return false, "filesystem unavailable" end
    local sr = 22050
    local secs = 1.35 -- keep total RIFF <= 65536 bytes for sandbox table.concat limit
    local n = math.floor(sr * secs)
    local function u32(v)
        return string.char(v % 256, math.floor(v / 256) % 256, math.floor(v / 65536) % 256, math.floor(v / 16777216) % 256)
    end
    local function u16(v)
        return string.char(v % 256, math.floor(v / 256) % 256)
    end
    local data_sz = n * 2
    local parts = {
        "RIFF", u32(36 + data_sz), "WAVE",
        "fmt ", u32(16), u16(1), u16(1), u32(sr), u32(sr * 2), u16(2), u16(16),
        "data", u32(data_sz)
    }
    local f1, f2, f3 = 261.63, 329.63, 392.00 -- C major soft pad
    local pi2 = math.pi * 2.0
    local unpack_fn = unpack or (table and table.unpack)
    local chunk = {}
    local c = 0
    for i = 0, n - 1 do
        local t = i / sr
        local env = math.min(1.0, t / 0.12) * math.max(0.0, 1.0 - (t / secs))
        local sig = (math.sin(pi2 * f1 * t) + 0.7 * math.sin(pi2 * f2 * t) + 0.5 * math.sin(pi2 * f3 * t)) / 2.2
        local s = math.floor(math.max(-1.0, math.min(1.0, sig * env * 0.40)) * 32767)
        if s < 0 then s = s + 65536 end
        chunk[c + 1] = s % 256
        chunk[c + 2] = math.floor(s / 256) % 256
        c = c + 2
        if c >= 512 then
            parts[#parts + 1] = string.char(unpack_fn(chunk, 1, c))
            c = 0
        end
    end
    if c > 0 then
        parts[#parts + 1] = string.char(unpack_fn(chunk, 1, c))
    end
    return pcall(bsx.fs.write, AUDIO_FILE, table.concat(parts))
end

local function apply_gameplay_tweaks()
    if game.gameplay and game.gameplay.set_interact_hold then
        pcall(game.gameplay.set_interact_hold, cfg.fast_hold and cfg.hold_sec or nil)
    end
    if game.gameplay and game.gameplay.set_menu_time_scale then
        pcall(game.gameplay.set_menu_time_scale, cfg.menu_scale_on and cfg.menu_scale or nil)
    end
end

local function stop_music()
    if loading_voice then
        pcall(function() loading_voice:stop() end)
        loading_voice = nil
    end
    if bsx.audio and bsx.audio.stop_all then
        pcall(bsx.audio.stop_all)
    end
end

local function toggle_quick_freeze(status_label, panel_ref)
    if not (game.world and game.world.set_game_speed) then
        bsx.ui.toast("Quick-Freeze requires ServerCommands=1 & Changes approval", { level = "warn" })
        return
    end
    frozen = not frozen
    local ok, res, reason = pcall(game.world.set_game_speed, frozen and 0.05 or nil)
    if not ok or res == nil then
        frozen = false
        bsx.ui.toast("Quick-Freeze blocked: " .. tostring(reason or res), { level = "warn" })
        return
    end
    if frozen and cfg.trim_on_freeze and bsx.memory and bsx.memory.trim then
        local ok_t, tr = pcall(bsx.memory.trim)
        if ok_t and tr then
            bsx.ui.toast(string.format("Quick-Freeze ON (0.05x) + Trimming RAM (%.0f MB)", tr.before_mb or 0), { level = "ok" })
        else
            bsx.ui.toast("Quick-Freeze ON (0.05x speed)", { level = "ok" })
        end
    else
        bsx.ui.toast(frozen and "Quick-Freeze ON (0.05x speed)" or "Quick-Freeze OFF (1.0x native)", { level = "info" })
    end
    if panel_ref and status_label then
        panel_ref:set_text(status_label, frozen and "State: FROZEN (0.05x speed) | Ctrl+Shift+P to resume" or "State: Normal Speed")
    end
end

local ok_p, panel = pcall(bsx.ui.panel, "FastLoad Companion QoL")
if not ok_p then panel = nil end
if panel and panel.set_theme then
    pcall(panel.set_theme, panel, {
        accent = "#F59E0B",
        header = "#291D0D",
        child_bg = "#141210",
        border = "#785312"
    })
end

local w_status = panel and panel:text("State: Normal Speed (Changes tier)") or nil
if panel then
    panel:separator()
    panel:section("Hold-to-Interact & Menu Speed", true)
    panel:checkbox("Instant / Fast Hold-to-Interact", cfg.fast_hold, function(v)
        cfg.fast_hold = v; save_cfg(); apply_gameplay_tweaks()
    end)
    panel:slider("Hold Duration (s)", 0.0, 0.5, cfg.hold_sec, function(v)
        cfg.hold_sec = v; save_cfg(); apply_gameplay_tweaks()
    end)
    panel:checkbox("Custom Menu Slow-Mo Scale", cfg.menu_scale_on, function(v)
        cfg.menu_scale_on = v; save_cfg(); apply_gameplay_tweaks()
    end)
    panel:slider("Menu Time Scale (0=Pause)", 0.0, 1.0, cfg.menu_scale, function(v)
        cfg.menu_scale = v; save_cfg(); apply_gameplay_tweaks()
    end)
    panel:end_section()

    panel:section("Quick-Freeze & Loading Music", true)
    panel:checkbox("Show On-Screen Banner When Frozen", cfg.freeze_banner, function(v) cfg.freeze_banner = v; save_cfg() end)
    panel:same_line()
    panel:checkbox("Auto-Trim RAM On Freeze", cfg.trim_on_freeze, function(v) cfg.trim_on_freeze = v; save_cfg() end)
    panel:button("Toggle Quick-Freeze + Trim (Ctrl+Shift+P)", function() toggle_quick_freeze(w_status, panel) end)
    panel:separator()
    panel:checkbox("Play data/loading.wav While Loading", cfg.load_music, function(v)
        cfg.load_music = v; save_cfg()
        if not v then stop_music() end
    end)
    panel:slider("Loading Music Volume", 0.0, 1.0, cfg.music_vol, function(v) cfg.music_vol = v; save_cfg() end)
    panel:button("Create Sample loading.wav", function()
        local ok, err = write_sample_chime_wav()
        bsx.ui.toast(ok and "Created data/loading.wav" or ("Failed: " .. tostring(err)), { level = ok and "ok" or "warn" })
    end)
    panel:same_line()
    panel:button("Test / Stop Audio", function()
        if loading_voice then
            stop_music()
        elseif bsx.fs and bsx.fs.exists(AUDIO_FILE) and bsx.audio and bsx.audio.play then
            local v, err = bsx.audio.play(AUDIO_FILE, { volume = cfg.music_vol, loop = false })
            loading_voice = v
            if not v then bsx.ui.toast("Audio error: " .. tostring(err), { level = "warn" }) end
        else
            bsx.ui.toast("Drop data/loading.wav or click Create Sample first", { level = "info" })
        end
    end)
    panel:end_section()
end

bsx.hotkey("ctrl+shift+p", function()
    toggle_quick_freeze(w_status, panel)
end)

bsx.on("world_ready", function()
    stop_music()
    apply_gameplay_tweaks()
    if frozen and game.world and game.world.set_game_speed then
        frozen = false
        pcall(game.world.set_game_speed, nil)
    end
end)

bsx.on("load_request", function()
    if cfg.load_music and bsx.fs and bsx.fs.exists(AUDIO_FILE) and bsx.audio and bsx.audio.play then
        stop_music()
        local v = bsx.audio.play(AUDIO_FILE, { volume = cfg.music_vol, loop = true })
        loading_voice = v
    end
end)

bsx.on("title_screen", function()
    stop_music()
    frozen = false
end)

bsx.on("frame", function()
    if not (bsx.draw and bsx.draw.clear) then return end
    if frozen and cfg.freeze_banner then
        bsx.draw.clear()
        local si = bsx.system and bsx.system.info and bsx.system.info() or nil
        local vw = (si and si.viewport_w and si.viewport_w > 0) and si.viewport_w or 1920
        local mem = bsx.memory and bsx.memory.info and bsx.memory.info() or nil
        local ram_str = mem and string.format(" | RAM %.0f MB", mem.working_set_mb or 0) or ""
        local bx = math.floor(vw * 0.5 - 170)
        bsx.draw.rect(bx, 18, 340, 32, "#11131AE0", true)
        bsx.draw.rect(bx, 18, 340, 32, "#F59E0BFF", false, 1.5)
        bsx.draw.text(bx + 14, 25, "PAUSED (0.05x) - Ctrl+Shift+P" .. ram_str, "#FDE68AFF", 1.0, "bold", "shadow")
        had_banner = true
    elseif had_banner then
        bsx.draw.clear()
        had_banner = false
    end
end)

function on_unload()
    stop_music()
    if game.gameplay and game.gameplay.set_interact_hold then pcall(game.gameplay.set_interact_hold, nil) end
    if game.gameplay and game.gameplay.set_menu_time_scale then pcall(game.gameplay.set_menu_time_scale, nil) end
    if game.world and game.world.set_game_speed then pcall(game.world.set_game_speed, nil) end
end
