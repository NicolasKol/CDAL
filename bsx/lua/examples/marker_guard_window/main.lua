-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Partial Map Marker Teleport protection edit. It does not teleport.
-- Native approval is required. Applies globally while armed.
local function log(message) bsx.log("marker_guard_window: " .. message) end
local seconds = config.float("MarkerGuardWindow", "WindowSeconds", 10)
local report_seconds = config.int("MarkerGuardWindow", "ReportSeconds", 10)
if not (seconds >= 0.5 and seconds <= 30) then return log("off: WindowSeconds must be 0.5 to 30") end
if report_seconds < 10 or report_seconds > 600 then return log("off: ReportSeconds must be 10 to 600") end

-- The rule's tick operand uses the Windows uptime clock. Read the same clock
-- only on FRAME, so the rule expires on time even if FRAME pauses during load.
-- This calls Windows, not a game function; it does not check code bytes with FFI.
local loaded, clock = pcall(function()
    ffi.cdef[[unsigned long long GetTickCount64(void);]]
    return ffi.load("kernel32.dll")
end)
if not loaded then return log("off: Windows clock unavailable: " .. tostring(clock)) end

local rule, why = cdal.rule("StatEntry::ApplyDelta_PostWrite", {
    expect = "48 8B 46 08",
    enabled = false,
    when = { {"[rsi+0x0].u8", "==", 0}, {"tick", "<", "$0.u64"} },
    set = { {"[rsi+0x8].u64", "set", "[rsi+0x18].u64"} },
})
if not rule then return log("off: stat-entry rule: " .. tostring(why)) end

local alive, open, generation = true, false, 0
local pending, last_hits = nil, 0
local function stop(reason)
    if not alive then return end
    alive, open = false, false
    generation = generation + 1
    local removed, remove_error = rule:remove()
    if not removed then reason = reason .. "; removal failed: " .. tostring(remove_error) end
    pending = "off: " .. reason
end

-- All status and hit messages after startup are combined into one report,
-- at most once per ReportSeconds. A failure still removes the rule immediately.
local function report()
    if alive then
        local hits, hit_error = rule:hits()
        if hits == nil then stop("hit count unavailable: " .. tostring(hit_error)) end
        if alive then
            local scheduled, timer_error = pcall(bsx.after, report_seconds * 1000, report)
            if not scheduled then stop("report timer unavailable: " .. tostring(timer_error)) end
        end
        if alive and (open or hits > last_hits) then
            pending = (pending and (pending .. "; ") or "") .. "hits=" .. tostring(hits)
        end
        if alive then last_hits = hits end
    end
    if pending then log(pending); pending = nil end
end

local registered, hotkey_error = pcall(bsx.hotkey, "ctrl+alt+numpad9", function()
    if not alive then return end
    generation = generation + 1
    if open then
        local changed, error_text = rule:enable(false)
        if not changed then return stop("pause failed: " .. tostring(error_text)) end
        open = false
        pending = "window closed"
        return
    end
    local clock_ok, now = pcall(function() return tonumber(clock.GetTickCount64()) end)
    if not clock_ok or type(now) ~= "number" then return stop("Windows clock failed: " .. tostring(now)) end
    local duration = math.floor(seconds * 1000)
    local stored, cell_error = cdal.set_cell(0, now + duration, "u64")
    if not stored then return stop("deadline unavailable: " .. tostring(cell_error)) end
    local mine = generation
    local scheduled, timer_error = pcall(bsx.after, duration, function()
        if not alive or mine ~= generation or not open then return end
        local changed, error_text = rule:enable(false)
        if not changed then return stop("expiry cleanup failed: " .. tostring(error_text)) end
        open = false
        pending = "window expired"
    end)
    if not scheduled then return stop("window timer unavailable: " .. tostring(timer_error)) end
    local changed, enable_error = rule:enable(true)
    if not changed then return stop("enable failed: " .. tostring(enable_error)) end
    open = true
    pending = "window open; all matching actors may be affected"
end)
if not registered then
    stop("hotkey unavailable: " .. tostring(hotkey_error))
    log(pending)
    return
end
local scheduled, timer_error = pcall(bsx.after, report_seconds * 1000, report)
if not scheduled then
    stop("report timer unavailable: " .. tostring(timer_error))
    log(pending)
    return
end
log("ready: ctrl+alt+numpad9 opens a manual global window; no teleport")
