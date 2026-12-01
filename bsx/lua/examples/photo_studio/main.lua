-- Photo Studio: Lua API 4 screenshot studio with Free Cam, roll tilt, DOF override,
-- raycast/camera teleports, time/weather presets, and persistent camera bookmarks.

local function clamp(v, lo, hi)
    if type(v) ~= "number" or v ~= v then return lo end
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

local function clamp_text(text)
    local s = tostring(text or ""):gsub("%z", " ")
    if #s <= 127 then return s end
    return string.sub(s, 1, 124) .. "..."
end

local function toast_msg(msg, level)
    if bsx.ui and bsx.ui.toast then
        bsx.ui.toast(clamp_text(msg), { level = level or "info", duration_ms = 2600 })
    end
end

local function json_encode_flat(tbl)
    local keys = {}
    for k in pairs(tbl) do
        if type(k) == "string" then keys[#keys + 1] = k end
    end
    table.sort(keys)
    local lines = { "{" }
    for i = 1, #keys do
        local k = keys[i]
        local v = tbl[k]
        local vs
        if type(v) == "boolean" then
            vs = v and "true" or "false"
        elseif type(v) == "number" then
            vs = string.format("%.6f", v)
        else
            vs = '"' .. tostring(v or ""):gsub('\\', '\\\\'):gsub('"', '\\"') .. '"'
        end
        local comma = (i < #keys) and "," or ""
        lines[#lines + 1] = '  "' .. k .. '": ' .. vs .. comma
    end
    lines[#lines + 1] = "}"
    return table.concat(lines, "\n") .. "\n"
end

local function json_decode_flat(text)
    if type(text) ~= "string" then return nil end
    local out = {}
    local pos = 1
    local len = #text
    while pos <= len do
        local nl = string.find(text, "\n", pos, true)
        local line = nl and string.sub(text, pos, nl - 1) or string.sub(text, pos)
        pos = nl and (nl + 1) or (len + 1)
        local q1 = string.find(line, '"', 1, true)
        if q1 then
            local q2 = string.find(line, '"', q1 + 1, true)
            if q2 then
                local col = string.find(line, ":", q2 + 1, true)
                if col then
                    local key = string.sub(line, q1 + 1, q2 - 1)
                    local val_str = string.sub(line, col + 1)
                    -- trim whitespace and trailing comma with zero-quantifier plain finds
                    while #val_str > 0 and (string.sub(val_str, 1, 1) == " " or string.sub(val_str, 1, 1) == "\t") do
                        val_str = string.sub(val_str, 2)
                    end
                    while #val_str > 0 do
                        local last = string.sub(val_str, -1)
                        if last == " " or last == "\t" or last == "\r" or last == "," then
                            val_str = string.sub(val_str, 1, -2)
                        else
                            break
                        end
                    end
                    if val_str == "true" then
                        out[key] = true
                    elseif val_str == "false" then
                        out[key] = false
                    elseif string.sub(val_str, 1, 1) == '"' and string.sub(val_str, -1) == '"' and #val_str >= 2 then
                        out[key] = string.sub(val_str, 2, -2)
                    else
                        local num = tonumber(val_str)
                        if num ~= nil then out[key] = num end
                    end
                end
            end
        end
    end
    return out
end

local freecam_hotkey = config.string("PhotoStudio", "FreeCamHotkey", "f8")
local freecam_speed = clamp(config.float("PhotoStudio", "FreeCamSpeed", 20.0), 1.0, 200.0)
local fov_deg = clamp(config.float("PhotoStudio", "FovDeg", 65.0), 30.0, 140.0)
local roll_deg = clamp(config.float("PhotoStudio", "RollDeg", 0.0), -180.0, 180.0)
local slowmo_speed = clamp(config.float("PhotoStudio", "SlowMoSpeed", 0.05), 0.05, 1.0)
local dof_override = false
local dof_enabled = config.bool("PhotoStudio", "DofEnabled", false)
local dof_focus = clamp(config.float("PhotoStudio", "DofFocus", 5.0), 0.5, 250.0)
local dof_focal = clamp(config.float("PhotoStudio", "DofFocal", 35.0), 10.0, 200.0)
local dof_aperture = clamp(config.float("PhotoStudio", "DofAperture", 2.8), 1.0, 22.0)
local dof_bokeh = clamp(config.float("PhotoStudio", "DofBokeh", 4.0), 0.0, 16.0)

local freecam_active = false
local fov_active = false
local world_ready = false
local logged_ready = false

local TIME_LABELS = { "Dawn (06:00)", "Noon (12:00)", "Golden Hour (17:30)", "Dusk (19:30)", "Midnight (00:00)" }
local TIME_HM = { { 6, 0 }, { 12, 0 }, { 17, 30 }, { 19, 30 }, { 0, 0 } }
local WEATHER_LABELS = { "Clear", "Partly Cloudy", "Overcast", "Dense Fog", "Light Rain", "Storm", "Snow" }
local WEATHER_PRESETS = {
    { rain = 0.0,  snow = 0.0, precipitation = 0.0,  humidity = 0.20, cloudiness = 0.05, wind_direction = 90,  wind_speed = 2,  fog = 0.0,  cloud_density = 0.04, cloud_alpha = 0.06, sun_brightness = 1.0 },
    { rain = 0.0,  snow = 0.0, precipitation = 0.0,  humidity = 0.40, cloudiness = 0.45, wind_direction = 100, wind_speed = 5,  fog = 0.06, cloud_density = 0.42, cloud_alpha = 0.68, sun_brightness = 0.90 },
    { rain = 0.0,  snow = 0.0, precipitation = 0.05, humidity = 0.72, cloudiness = 0.95, wind_direction = 120, wind_speed = 7,  fog = 0.28, cloud_density = 0.80, cloud_alpha = 0.94, sun_brightness = 0.56 },
    { rain = 0.0,  snow = 0.0, precipitation = 0.0,  humidity = 0.96, cloudiness = 0.65, wind_direction = 90,  wind_speed = 3,  fog = 0.92, cloud_density = 0.60, cloud_alpha = 0.80, sun_brightness = 0.58 },
    { rain = 0.45, snow = 0.0, precipitation = 0.45, humidity = 0.82, cloudiness = 0.82, wind_direction = 150, wind_speed = 10, fog = 0.35, cloud_density = 0.72, cloud_alpha = 0.88, sun_brightness = 0.50 },
    { rain = 1.0,  snow = 0.0, precipitation = 1.0,  humidity = 0.95, cloudiness = 1.0,  wind_direction = 225, wind_speed = 24, fog = 0.52, cloud_density = 0.92, cloud_alpha = 1.0,  sun_brightness = 0.36 },
    { rain = 0.0,  snow = 0.9, precipitation = 0.9,  humidity = 0.85, cloudiness = 0.92, wind_direction = 0,   wind_speed = 11, fog = 0.40, cloud_density = 0.80, cloud_alpha = 0.92, sun_brightness = 0.55 },
}
local BM_LABELS = { "Slot 1", "Slot 2", "Slot 3" }

local time_idx = 2
local weather_idx = 1
local bm_idx = 1
local bookmarks = { {}, {}, {} }

local panel = bsx.ui.panel("Photo Studio")
local dof_panel = bsx.ui.panel("Photo Studio: DOF & Lighting")

local status_id = panel:text("Photo Studio: waiting for world_ready...")
local pose_id = panel:text("Cam: -- | Player: --")
local dof_status_id = dof_panel:text("DOF: native (waiting for world_ready...)")

local freecam_cb_id, freecam_hk_id, speed_slider_id, fov_slider_id, roll_slider_id
local bm_info_id, bm_combo_id
local dof_ov_cb_id, dof_en_cb_id, dof_focus_id, dof_focal_id, dof_aperture_id, dof_bokeh_id
local freecam_hotkey_handle = nil

local function set_status(msg)
    panel:set_text(status_id, clamp_text(msg))
end

local function update_bookmark_info()
    local b = bookmarks[bm_idx]
    if b and b.set then
        panel:set_text(bm_info_id, clamp_text(string.format(
            "Slot %d: (%.1f, %.1f, %.1f) fov=%.0f roll=%.0f",
            bm_idx, b.x or 0, b.y or 0, b.z or 0, b.fov or 65, b.roll or 0)))
    else
        panel:set_text(bm_info_id, "Slot " .. tostring(bm_idx) .. ": empty")
    end
end

local function load_bookmarks_disk()
    if not (bsx.fs and bsx.fs.read) then return update_bookmark_info() end
    local rok, raw = pcall(bsx.fs.read, "bookmarks.json")
    local flat = (rok and type(raw) == "string") and json_decode_flat(raw) or nil
    if not flat then return update_bookmark_info() end
    for i = 1, 3 do
        local pfx = "b" .. tostring(i) .. "_"
        if flat[pfx .. "set"] == true then
            bookmarks[i] = {
                set = true,
                x = tonumber(flat[pfx .. "x"]) or 0,
                y = tonumber(flat[pfx .. "y"]) or 0,
                z = tonumber(flat[pfx .. "z"]) or 0,
                fov = tonumber(flat[pfx .. "fov"]) or 65,
                roll = tonumber(flat[pfx .. "roll"]) or 0,
                dof_ov = flat[pfx .. "dof_ov"] == true,
                dof_en = flat[pfx .. "dof_en"] == true,
                dof_focus = tonumber(flat[pfx .. "dof_focus"]) or 5.0,
                dof_focal = tonumber(flat[pfx .. "dof_focal"]) or 35.0,
                dof_aperture = tonumber(flat[pfx .. "dof_aperture"]) or 2.8,
                dof_bokeh = tonumber(flat[pfx .. "dof_bokeh"]) or 4.0,
            }
        end
    end
    update_bookmark_info()
end

local function save_bookmarks_disk()
    if not (bsx.fs and bsx.fs.write) then return false, "bsx.fs.write unavailable" end
    local flat = {}
    for i = 1, 3 do
        local b = bookmarks[i]
        local pfx = "b" .. tostring(i) .. "_"
        flat[pfx .. "set"] = b.set == true
        if b.set then
            flat[pfx .. "x"] = b.x or 0
            flat[pfx .. "y"] = b.y or 0
            flat[pfx .. "z"] = b.z or 0
            flat[pfx .. "fov"] = b.fov or 65
            flat[pfx .. "roll"] = b.roll or 0
            flat[pfx .. "dof_ov"] = b.dof_ov == true
            flat[pfx .. "dof_en"] = b.dof_en == true
            flat[pfx .. "dof_focus"] = b.dof_focus or 5.0
            flat[pfx .. "dof_focal"] = b.dof_focal or 35.0
            flat[pfx .. "dof_aperture"] = b.dof_aperture or 2.8
            flat[pfx .. "dof_bokeh"] = b.dof_bokeh or 4.0
        end
    end
    return bsx.fs.write("bookmarks.json", json_encode_flat(flat))
end

local function apply_freecam(on, via_hotkey)
    freecam_active = on == true
    panel:set_value(freecam_cb_id, freecam_active)
    if not world_ready then
        set_status(freecam_active and "Free Cam staged (waiting world)" or "Free Cam off")
        return
    end
    local ok, why = game.camera.set_free_cam(freecam_active)
    if ok then
        local msg = freecam_active and "Free Cam ON (Arrows+PgUp/PgDn or WASD+E/Q, Shift fast, Alt fine; player frozen)" or "Free Cam OFF"
        set_status(msg)
        if via_hotkey then toast_msg(msg, "info") end
        bsx.log("photo_studio: " .. msg)
    else
        freecam_active = false
        panel:set_value(freecam_cb_id, false)
        set_status("Free Cam blocked: " .. tostring(why))
        toast_msg("Free Cam blocked: " .. tostring(why), "warn")
    end
end

local function rebind_freecam_hotkey(key)
    if freecam_hotkey_handle then bsx.off(freecam_hotkey_handle); freecam_hotkey_handle = nil end
    if type(key) ~= "string" or key == "" then return end
    local ok, res = pcall(bsx.hotkey, key, function()
        apply_freecam(not freecam_active, true)
    end)
    if ok and res then freecam_hotkey_handle = res end
end

local function apply_dof_override()
    if not world_ready then
        dof_panel:set_text(dof_status_id, dof_override and "DOF staged (waiting world)" or "DOF: native")
        return
    end
    if not dof_override then
        local ok, why = game.camera.set_dof(nil)
        if ok then
            dof_panel:set_text(dof_status_id, "DOF: restored native")
        else
            dof_panel:set_text(dof_status_id, clamp_text("DOF reset failed: " .. tostring(why)))
        end
        return
    end
    local ok, why = game.camera.set_dof({
        enabled = dof_enabled,
        focus_distance = dof_focus,
        focal_length = dof_focal,
        aperture = dof_aperture,
        bokeh_size = dof_bokeh,
    })
    if ok then
        dof_panel:set_text(dof_status_id, clamp_text(string.format(
            "DOF %s f/%.1f focus=%.1fm focal=%.0fmm",
            dof_enabled and "ON" or "OFF", dof_aperture, dof_focus, dof_focal)))
    else
        dof_panel:set_text(dof_status_id, clamp_text("DOF failed: " .. tostring(why)))
    end
end

local function apply_game_speed(spd, label)
    if not world_ready then return set_status("Waiting for world_ready...") end
    local ok, why
    if spd == nil then
        ok, why = game.world.set_game_speed(nil)
    else
        ok, why = game.world.set_game_speed(clamp(spd, 0.05, 5.0))
    end
    if ok then
        set_status("Speed: " .. label)
        toast_msg("Speed: " .. label, "info")
    else
        set_status("Speed failed: " .. tostring(why))
    end
end

panel:section("Free Cam & Framing", true)
freecam_cb_id = panel:checkbox("Free Cam", freecam_active, function(on)
    apply_freecam(on, false)
end)
panel:same_line()
freecam_hk_id = panel:hotkey("Hotkey", freecam_hotkey, function(new_key)
    freecam_hotkey = new_key
    rebind_freecam_hotkey(new_key)
    set_status("Free Cam hotkey: " .. tostring(new_key))
end)
speed_slider_id = panel:slider("Cam Speed", 1.0, 200.0, freecam_speed, function(val)
    freecam_speed = math.floor(clamp(val, 1.0, 200.0) * 10 + 0.5) / 10
    if world_ready then
        local ok, why = game.camera.set_free_cam_speed(freecam_speed)
        if not ok then set_status("Cam speed failed: " .. tostring(why)) end
    end
end)
fov_slider_id = panel:slider("FOV (deg)", 30.0, 140.0, fov_deg, function(val)
    fov_active = true
    fov_deg = math.floor(clamp(val, 30.0, 140.0) + 0.5)
    if world_ready then
        local ok, why = game.camera.set_fov(fov_deg)
        if not ok then set_status("FOV failed: " .. tostring(why)) end
    end
end)
roll_slider_id = panel:slider("Roll (deg)", -180.0, 180.0, roll_deg, function(val)
    roll_deg = math.floor(clamp(val, -180.0, 180.0) * 10 + 0.5) / 10
    if world_ready then
        local ok, why = game.camera.set_roll(roll_deg)
        if not ok then set_status("Roll failed: " .. tostring(why)) end
    end
end)
panel:button("Freeze 0.05x", function() apply_game_speed(slowmo_speed, string.format("%.2fx", slowmo_speed)) end)
panel:same_line()
panel:button("Slow 0.25x", function() apply_game_speed(0.25, "0.25x") end)
panel:same_line()
panel:button("Speed 1.0x", function() apply_game_speed(nil, "1.0x native") end)
panel:button("TP Player to Cam", function()
    if not world_ready then return set_status("Waiting for world_ready...") end
    local pose, pwhy = game.camera.pose()
    if not pose then return set_status("Pose unavailable: " .. tostring(pwhy)) end
    local ok, why = game.world.teleport(pose.x, pose.y, pose.z)
    if ok then
        set_status(string.format("Teleported player to Cam (%.1f, %.1f, %.1f)", pose.x, pose.y, pose.z))
        toast_msg("Teleported player to camera", "info")
    else
        set_status("TP failed: " .. tostring(why))
    end
end)
panel:same_line()
panel:button("TP to Crosshair", function()
    if not world_ready then return set_status("Waiting for world_ready...") end
    local hit, rwhy = game.world.raycast(400.0)
    if not hit then return set_status("Raycast failed: " .. tostring(rwhy)) end
    if not hit.hit then return set_status("No terrain hit along crosshair (max 400m)") end
    local ok, why = game.world.teleport(hit.x, hit.y, hit.z, nil, true)
    if ok then
        set_status(string.format("TP Crosshair %.1fm -> (%.1f, %.1f, %.1f)", hit.distance or 0, hit.x, hit.y, hit.z))
        toast_msg(string.format("TP Crosshair %.0fm", hit.distance or 0), "info")
    else
        set_status("TP failed: " .. tostring(why))
    end
end)
panel:same_line()
panel:button("Reset View", function()
    freecam_active = false
    fov_active = false
    roll_deg = 0.0
    fov_deg = 65.0
    panel:set_value(freecam_cb_id, false)
    panel:set_value(roll_slider_id, 0.0)
    panel:set_value(fov_slider_id, 65.0)
    if world_ready then
        game.camera.set_free_cam(false)
        game.camera.set_roll(0.0)
        game.camera.set_fov(nil)
        game.world.set_game_speed(nil)
    end
    set_status("View restored to native")
    toast_msg("View restored", "info")
end)
panel:end_section()

panel:section("Camera Bookmarks", true)
bm_info_id = panel:text("Slot 1: empty")
bm_combo_id = panel:combo("Bookmark", BM_LABELS, bm_idx, function(idx)
    bm_idx = idx
    update_bookmark_info()
end)
panel:button("Save Shot", function()
    if not world_ready then return set_status("Waiting for world_ready...") end
    local pose, why = game.camera.pose()
    if not pose then return set_status("Pose unavailable: " .. tostring(why)) end
    bookmarks[bm_idx] = {
        set = true,
        x = pose.x,
        y = pose.y,
        z = pose.z,
        fov = fov_active and fov_deg or (pose.fov > 1 and pose.fov or fov_deg),
        roll = roll_deg,
        dof_ov = dof_override,
        dof_en = dof_enabled,
        dof_focus = dof_focus,
        dof_focal = dof_focal,
        dof_aperture = dof_aperture,
        dof_bokeh = dof_bokeh,
    }
    update_bookmark_info()
    local ok, sw = save_bookmarks_disk()
    if ok then
        set_status("Saved camera shot to Slot " .. tostring(bm_idx))
        toast_msg("Saved Shot #" .. tostring(bm_idx), "info")
    else
        set_status("Saved in memory (disk error: " .. tostring(sw) .. ")")
    end
end)
panel:same_line()
panel:button("Load Shot", function()
    if not world_ready then return set_status("Waiting for world_ready...") end
    local b = bookmarks[bm_idx]
    if not (b and b.set) then return set_status("Slot " .. tostring(bm_idx) .. " is empty") end
    if not freecam_active then apply_freecam(true, false) end
    local ok, why = game.camera.set_free_cam_pos(b.x, b.y, b.z)
    if not ok then return set_status("Load shot failed: " .. tostring(why)) end
    fov_active = true
    fov_deg = clamp(b.fov or 65.0, 30.0, 140.0)
    roll_deg = clamp(b.roll or 0.0, -180.0, 180.0)
    panel:set_value(fov_slider_id, fov_deg)
    panel:set_value(roll_slider_id, roll_deg)
    game.camera.set_fov(fov_deg)
    game.camera.set_roll(roll_deg)
    dof_override = b.dof_ov == true
    dof_enabled = b.dof_en == true
    dof_focus = clamp(b.dof_focus or 5.0, 0.5, 250.0)
    dof_focal = clamp(b.dof_focal or 35.0, 10.0, 200.0)
    dof_aperture = clamp(b.dof_aperture or 2.8, 1.0, 22.0)
    dof_bokeh = clamp(b.dof_bokeh or 4.0, 0.0, 16.0)
    dof_panel:set_value(dof_ov_cb_id, dof_override)
    dof_panel:set_value(dof_en_cb_id, dof_enabled)
    dof_panel:set_value(dof_focus_id, dof_focus)
    dof_panel:set_value(dof_focal_id, dof_focal)
    dof_panel:set_value(dof_aperture_id, dof_aperture)
    dof_panel:set_value(dof_bokeh_id, dof_bokeh)
    apply_dof_override()
    set_status("Loaded camera shot #" .. tostring(bm_idx))
    toast_msg("Loaded Shot #" .. tostring(bm_idx), "info")
end)
panel:same_line()
panel:button("Save Defaults INI", function()
    if not (config.set and config.save) then return set_status("config.save unavailable") end
    config.set("PhotoStudio", "FreeCamHotkey", freecam_hotkey)
    config.set("PhotoStudio", "FreeCamSpeed", freecam_speed)
    config.set("PhotoStudio", "FovDeg", fov_deg)
    config.set("PhotoStudio", "RollDeg", roll_deg)
    config.set("PhotoStudio", "DofEnabled", dof_enabled)
    config.set("PhotoStudio", "DofFocus", dof_focus)
    config.set("PhotoStudio", "DofFocal", dof_focal)
    config.set("PhotoStudio", "DofAperture", dof_aperture)
    config.set("PhotoStudio", "DofBokeh", dof_bokeh)
    local ok, why = config.save()
    if ok then
        set_status("Saved defaults to settings.ini")
        toast_msg("Photo Studio defaults saved", "info")
    else
        set_status("INI save failed: " .. tostring(why))
    end
end)
panel:end_section()

dof_panel:section("Depth of Field", true)
dof_ov_cb_id = dof_panel:checkbox("Override DOF", dof_override, function(on)
    dof_override = on == true
    apply_dof_override()
end)
dof_panel:same_line()
dof_en_cb_id = dof_panel:checkbox("Enable Blur", dof_enabled, function(on)
    dof_enabled = on == true
    dof_override = true
    dof_panel:set_value(dof_ov_cb_id, true)
    apply_dof_override()
end)
dof_focus_id = dof_panel:slider("Focus Dist", 0.5, 250.0, dof_focus, function(val)
    dof_focus = math.floor(clamp(val, 0.5, 250.0) * 10 + 0.5) / 10
    if dof_override then apply_dof_override() end
end)
dof_focal_id = dof_panel:slider("Focal Len", 10.0, 200.0, dof_focal, function(val)
    dof_focal = math.floor(clamp(val, 10.0, 200.0) + 0.5)
    if dof_override then apply_dof_override() end
end)
dof_aperture_id = dof_panel:slider("Aperture f/", 1.0, 22.0, dof_aperture, function(val)
    dof_aperture = math.floor(clamp(val, 1.0, 22.0) * 10 + 0.5) / 10
    if dof_override then apply_dof_override() end
end)
dof_bokeh_id = dof_panel:slider("Bokeh Size", 0.0, 16.0, dof_bokeh, function(val)
    dof_bokeh = math.floor(clamp(val, 0.0, 16.0) * 10 + 0.5) / 10
    if dof_override then apply_dof_override() end
end)
dof_panel:button("Portrait", function()
    dof_override = true
    dof_enabled = true
    dof_focus, dof_focal, dof_aperture, dof_bokeh = 3.0, 85.0, 1.8, 8.0
    dof_panel:set_value(dof_ov_cb_id, true)
    dof_panel:set_value(dof_en_cb_id, true)
    dof_panel:set_value(dof_focus_id, dof_focus)
    dof_panel:set_value(dof_focal_id, dof_focal)
    dof_panel:set_value(dof_aperture_id, dof_aperture)
    dof_panel:set_value(dof_bokeh_id, dof_bokeh)
    apply_dof_override()
end)
dof_panel:same_line()
dof_panel:button("Landscape", function()
    dof_override = true
    dof_enabled = true
    dof_focus, dof_focal, dof_aperture, dof_bokeh = 60.0, 24.0, 11.0, 1.5
    dof_panel:set_value(dof_ov_cb_id, true)
    dof_panel:set_value(dof_en_cb_id, true)
    dof_panel:set_value(dof_focus_id, dof_focus)
    dof_panel:set_value(dof_focal_id, dof_focal)
    dof_panel:set_value(dof_aperture_id, dof_aperture)
    dof_panel:set_value(dof_bokeh_id, dof_bokeh)
    apply_dof_override()
end)
dof_panel:same_line()
dof_panel:button("Native DOF", function()
    dof_override = false
    dof_panel:set_value(dof_ov_cb_id, false)
    apply_dof_override()
end)
dof_panel:end_section()

dof_panel:section("Time & Weather", true)
dof_panel:combo("Time Preset", TIME_LABELS, time_idx, function(idx) time_idx = idx end)
dof_panel:combo("Weather Preset", WEATHER_LABELS, weather_idx, function(idx) weather_idx = idx end)
dof_panel:button("Apply Env", function()
    if not world_ready then return dof_panel:set_text(dof_status_id, "Waiting for world_ready...") end
    local hm = TIME_HM[time_idx] or { 12, 0 }
    local ok_t, why_t = game.world.set_time(hm[1], hm[2], 0, true)
    local ok_w, why_w = game.world.set_weather(WEATHER_PRESETS[weather_idx] or WEATHER_PRESETS[1])
    if ok_t and ok_w then
        local msg = "Applied " .. TIME_LABELS[time_idx] .. " + " .. WEATHER_LABELS[weather_idx]
        dof_panel:set_text(dof_status_id, clamp_text(msg))
        toast_msg(msg, "info")
    else
        dof_panel:set_text(dof_status_id, clamp_text("Env partial: " .. tostring(why_t or why_w)))
    end
end)
dof_panel:same_line()
dof_panel:button("Reset Env", function()
    if not world_ready then return dof_panel:set_text(dof_status_id, "Waiting for world_ready...") end
    local ok, why = game.world.reset_weather()
    dof_panel:set_text(dof_status_id, ok and "Weather override cleared" or clamp_text("Reset failed: " .. tostring(why)))
end)
dof_panel:end_section()

local function reset_state()
    world_ready = false
    logged_ready = false
    freecam_active = false
    fov_active = false
    dof_override = false
    roll_deg = 0.0
    panel:set_value(freecam_cb_id, false)
    panel:set_value(roll_slider_id, 0.0)
    dof_panel:set_value(dof_ov_cb_id, false)
    set_status("Photo Studio: waiting for world_ready...")
    dof_panel:set_text(dof_status_id, "DOF: native (waiting for world_ready...)")
end

local function on_world_entered()
    if world_ready then return end
    world_ready = true
    rebind_freecam_hotkey(freecam_hotkey)
    load_bookmarks_disk()
    if freecam_speed ~= 20.0 then game.camera.set_free_cam_speed(freecam_speed) end
    if roll_deg ~= 0.0 then game.camera.set_roll(roll_deg) end
    if not logged_ready then
        logged_ready = true
        set_status("Photo Studio ready (" .. tostring(freecam_hotkey) .. " = Free Cam)")
        dof_panel:set_text(dof_status_id, "DOF: ready")
        bsx.log("PHOTO_STUDIO_READY")
    end
end

bsx.on("world_ready", on_world_entered)
bsx.on("save_load", reset_state)
pcall(bsx.on, "title_screen", reset_state)

local poll_tick = 0
bsx.on("frame", function()
    if not world_ready then
        local ps = game.player_state()
        if ps and ps.world_ready then on_world_entered() end
        return
    end
    poll_tick = poll_tick + 1
    if poll_tick >= 15 then
        poll_tick = 0
        local pose = game.camera.pose()
        local pos = game.player_position()
        if pose then
            local pstr = pos and string.format("(%.1f,%.1f,%.1f)", pos.x, pos.y, pos.z) or "--"
            panel:set_text(pose_id, clamp_text(string.format(
                "Cam:(%.1f,%.1f,%.1f) fov=%.0f | Player:%s",
                pose.x, pose.y, pose.z, pose.fov, pstr)))
        end
    end
end)
