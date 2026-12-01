-- Performance HUD (Safe-tier, Lua API 7+, zero game addresses)
-- Resolution-aware FPS / 1% low / frame time / RAM corner overlay + clipboard benchmark export.

local SECTION = "PerfHud"
local CORNERS = { "TopLeft", "TopRight", "BottomLeft", "BottomRight" }

local visible = config.bool(SECTION, "Visible", true)
local corner_name = config.string(SECTION, "Corner", "TopRight")
local show_ram = config.bool(SECTION, "ShowRam", true)
local show_low = config.bool(SECTION, "Show1PctLow", true)
local show_ms = config.bool(SECTION, "ShowFrameTime", true)
local opacity = math.max(0.2, math.min(1.0, config.float(SECTION, "Opacity", 0.82)))

local corner_idx = 2
for i, name in ipairs(CORNERS) do
    if name == corner_name then corner_idx = i; break end
end

local panel = bsx.ui and bsx.ui.panel("Performance HUD") or nil
local fps_lbl_id, sys_lbl_id, ram_lbl_id
local last_sys, last_mem = nil, nil

local function persist(key, val)
    config.set(SECTION, key, val)
    pcall(config.save)
end

local function toast(msg, level)
    if bsx.ui and bsx.ui.toast then
        bsx.ui.toast(tostring(msg):sub(1, 150), { level = level or "info", duration_ms = 2200 })
    end
end

local function rgba_hex(rgb_hex, alpha01)
    local a = math.max(0, math.min(255, math.floor(alpha01 * 255 + 0.5)))
    return string.format("#%s%02X", rgb_hex, a)
end

local function format_fps_line(sys)
    local parts = { string.format("FPS %.1f", sys.fps or 0) }
    if show_low then
        parts[#parts + 1] = string.format("1%% low %.1f", sys.fps_1pct_low or 0)
    end
    if show_ms then
        parts[#parts + 1] = string.format("%.1f ms", sys.frame_ms or 0)
    end
    return table.concat(parts, "  |  ")
end

local function render_hud(sys, mem_info)
    if not bsx.draw then return end
    if not visible or not sys then
        pcall(bsx.draw.clear)
        return
    end

    local vw = math.max(640, sys.viewport_w or 1920)
    local vh = math.max(480, sys.viewport_h or 1080)
    local line1 = format_fps_line(sys)
    local line2 = nil
    if show_ram and mem_info then
        line2 = string.format("RAM %.0f MB (Peak %.0f)  |  Sys %d%%",
            mem_info.working_set_mb or 0, mem_info.peak_working_set_mb or 0, mem_info.system_load_pct or 0)
    end

    local box_w = math.max(255, (#line1 * 8) + 28)
    if line2 then box_w = math.max(box_w, (#line2 * 8) + 28) end
    local box_h = line2 and 54 or 32
    local pad = 18

    local c = CORNERS[corner_idx] or "TopRight"
    local x = (c == "TopRight" or c == "BottomRight") and (vw - box_w - pad) or pad
    local y = (c == "BottomLeft" or c == "BottomRight") and (vh - box_h - pad) or pad

    local fps = sys.fps or 0
    local fps_col = (fps >= 55 or fps <= 0.1) and "#6CC08AFF" or (fps >= 30 and "#D9A92BFF" or "#F07A6AFF")

    pcall(bsx.draw.clear)
    pcall(bsx.draw.rect, x, y, box_w, box_h, rgba_hex("0D1015", opacity), true)
    pcall(bsx.draw.rect, x, y, 3, box_h, "#D7263DFF", true)
    pcall(bsx.draw.rect, x, y, box_w, box_h, "#2F3540AA", false, 1.0)
    pcall(bsx.draw.text, x + 12, y + 7, line1:sub(1, 120), fps_col, 1.0)
    if line2 then
        pcall(bsx.draw.text, x + 12, y + 29, line2:sub(1, 120), "#E8EAEDEE", 0.95)
    end
end

local function update_all()
    if not bsx.system then return end
    last_sys = bsx.system.info()
    last_mem = bsx.memory and bsx.memory.info() or nil
    render_hud(last_sys, last_mem)

    if panel and last_sys then
        if fps_lbl_id then
            panel:set_text(fps_lbl_id, format_fps_line(last_sys):sub(1, 120))
        end
        if sys_lbl_id then
            panel:set_text(sys_lbl_id, string.format("Viewport: %dx%d @ %d Hz  |  Frames: %d",
                last_sys.viewport_w or 0, last_sys.viewport_h or 0, last_sys.monitor_hz or 0,
                last_sys.frame_count or 0):sub(1, 120))
        end
        if ram_lbl_id and last_mem then
            panel:set_text(ram_lbl_id, string.format("RAM: %.0f MB  |  Peak: %.0f MB  |  Private: %.0f MB",
                last_mem.working_set_mb or 0, last_mem.peak_working_set_mb or 0,
                last_mem.private_mb or 0):sub(1, 120))
        end
    end
end

local function copy_benchmark_snapshot()
    local s = last_sys or (bsx.system and bsx.system.info())
    local m = last_mem or (bsx.memory and bsx.memory.info())
    if not s or not bsx.system then return end
    local text = string.format(
        "Crimson Desert Perf Snapshot | %dx%d @ %dHz | FPS %.1f (1%% low %.1f, %.1f ms) | RAM %.0f MB (Peak %.0f MB, Private %.0f MB, Sys %d%%) | Uptime %.0fs",
        s.viewport_w or 0, s.viewport_h or 0, s.monitor_hz or 0,
        s.fps or 0, s.fps_1pct_low or 0, s.frame_ms or 0,
        m and (m.working_set_mb or 0) or 0, m and (m.peak_working_set_mb or 0) or 0,
        m and (m.private_mb or 0) or 0, m and (m.system_load_pct or 0) or 0,
        s.uptime_sec or 0)
    local ok, err = bsx.system.copy_text(text)
    if ok then
        toast("Benchmark snapshot copied to clipboard!", "ok")
    else
        toast("Copy failed: " .. tostring(err or "clipboard busy"), "warn")
    end
end

if panel then
    fps_lbl_id = panel:text("FPS: waiting for samples...")
    sys_lbl_id = panel:text("Viewport: reading...")
    ram_lbl_id = panel:text("RAM: reading...")
    panel:button("Copy Benchmark Snapshot", copy_benchmark_snapshot)
    panel:same_line()
    panel:button("Trim RAM Now", function()
        if not bsx.memory then return end
        local res, err = bsx.memory.trim()
        toast(res and "Background RAM trim queued!" or tostring(err or "cooldown"), res and "ok" or "warn")
    end)
    panel:separator()

    panel:checkbox("Show Corner HUD (Ctrl+F9)", visible, function(v)
        visible = v
        persist("Visible", v)
        render_hud(last_sys, last_mem)
    end)
    panel:combo("Corner Anchor", CORNERS, corner_idx, function(idx, label)
        corner_idx = idx
        persist("Corner", label)
        render_hud(last_sys, last_mem)
    end)
    panel:checkbox("Show RAM & Peak row", show_ram, function(v)
        show_ram = v
        persist("ShowRam", v)
        render_hud(last_sys, last_mem)
    end)
    panel:checkbox("Show 1% Low FPS", show_low, function(v)
        show_low = v
        persist("Show1PctLow", v)
        render_hud(last_sys, last_mem)
    end)
    panel:checkbox("Show Frame Time (ms)", show_ms, function(v)
        show_ms = v
        persist("ShowFrameTime", v)
        render_hud(last_sys, last_mem)
    end)
    panel:slider("HUD Opacity", 0.2, 1.0, opacity, function(v)
        opacity = v
        persist("Opacity", v)
        render_hud(last_sys, last_mem)
    end)
end

local ok_hk, hk_err = pcall(bsx.hotkey, "ctrl+f9", function()
    visible = not visible
    persist("Visible", visible)
    render_hud(last_sys, last_mem)
    toast(visible and "Performance HUD shown" or "Performance HUD hidden", "info")
end)
if not ok_hk then
    bsx.log("Performance HUD hotkey Ctrl+F9 unavailable: " .. tostring(hk_err))
end

bsx.every(500, update_all)
update_all()
bsx.log("Performance HUD loaded (Safe tier, Ctrl+F9 toggle)")
