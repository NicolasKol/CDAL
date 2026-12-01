-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Global clock slow-motion preview, not Bullet-time's native transition.
-- Native approval is required. No game or mod has been tested in game.
local speed = config.float("ClockSlowPreview", "Speed", 0.3)
if not (speed >= 0.1 and speed < 1) then
    error("clock_slow_preview: off: Speed must be at least 0.1 and less than 1", 0)
end

local owns = false
local pending = "ready: Ctrl+Alt+F2; clock rate starts at normal"

local function fail(reason)
    if owns then
        local ok, why = cdal.clock_rate(1)
        if ok then owns = false else reason = reason .. "; reset failed: " .. tostring(why) end
    end
    -- The host removes the hotkey and timers, and retries any owned reset.
    error("clock_slow_preview: off: " .. reason, 0)
end

local registered, why = pcall(bsx.hotkey, "ctrl+alt+f2", function()
    local rate = owns and 1 or speed
    local ok, clock_why = cdal.clock_rate(rate)
    if not ok then return fail("clock rate: " .. tostring(clock_why)) end
    owns = rate ~= 1
    pending = owns and ("game-executable clock rate x" .. tostring(rate))
        or "normal rate; clock ownership released"
end)
if not registered then fail("hotkey unavailable: " .. tostring(why)) end

-- Keep only the most recent status; the clock hooks never call Lua or log.
local function report()
    local scheduled, timer_why = pcall(bsx.after, 10000, report)
    if not scheduled then return fail("report timer unavailable: " .. tostring(timer_why)) end
    if pending then bsx.log("clock_slow_preview: " .. pending); pending = nil end
end
local scheduled, timer_why = pcall(bsx.after, 10000, report)
if not scheduled then fail("report timer unavailable: " .. tostring(timer_why)) end
