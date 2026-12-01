-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- A global clock preview, not a complete JustSkip or Timescale replacement.
-- Native approval is required. No game or mod has been tested in game.
local speeds = {
    config.float("ClockFastForward", "Speed1", 1.2),
    config.float("ClockFastForward", "Speed2", 2.0),
    config.float("ClockFastForward", "Speed3", 4.0),
}
local hold = config.bool("ClockFastForward", "Hold", false)
local burst = config.float("ClockFastForward", "BurstSpeed", 8.0)
local hold_seconds = config.int("ClockFastForward", "MaxHoldSeconds", 120)
for _, value in ipairs({speeds[1], speeds[2], speeds[3], burst}) do
    if not (value > 1 and value <= 10) then
        error("clock_fast_forward: off: speeds must be greater than 1 and at most 10", 0)
    end
end
if hold_seconds < 1 or hold_seconds > 120 then
    error("clock_fast_forward: off: MaxHoldSeconds must be 1 to 120", 0)
end

local owns, held, mode, generation = false, false, 0, 0
local pending = "ready: Ctrl+Alt+F1; clock rate starts at normal"

-- An uncaught error also asks the host to remove the hotkey and timers. If a
-- reset fails, the host tries again when it closes this script's state.
local function fail(reason)
    if owns then
        local ok, why = cdal.clock_rate(1)
        if ok then owns = false else reason = reason .. "; reset failed: " .. tostring(why) end
    end
    error("clock_fast_forward: off: " .. reason, 0)
end

local function apply(rate)
    local ok, why = cdal.clock_rate(rate)
    if not ok then return fail("clock rate: " .. tostring(why)) end
    owns = rate ~= 1
    pending = rate == 1 and "normal rate; clock ownership released"
        or ("game-executable clock rate x" .. tostring(rate))
end

local function end_hold()
    if not held then return end
    held = false
    generation = generation + 1
    apply(1)
end

-- The hotkey has one non-repeat down. In hold mode the copied key stream
-- supplies its release and focus/overflow resets. Neither callback runs in a hook.
if hold then
    local ok, why = pcall(bsx.on, "key", function(event)
        if held and (event.reset or event.virtual_key == 0 or
            (event.virtual_key == 112 and not event.down) or event.modifiers ~= 3) then
            end_hold()
        end
    end)
    if not ok then fail("key observation unavailable: " .. tostring(why)) end
end

local registered, why = pcall(bsx.hotkey, "ctrl+alt+f1", function()
    if hold then
        if held then return end
        generation = generation + 1
        local this_hold = generation
        -- Schedule before changing the rate. A stale timer cannot end a newer hold.
        local scheduled, timer_why = pcall(bsx.after, hold_seconds * 1000, function()
            if held and generation == this_hold then end_hold() end
        end)
        if not scheduled then return fail("hold timer unavailable: " .. tostring(timer_why)) end
        apply(burst)
        held = true
    else
        local next_mode = (mode + 1) % 4
        apply(next_mode == 0 and 1 or speeds[next_mode])
        mode = next_mode
    end
end)
if not registered then fail("hotkey unavailable: " .. tostring(why)) end

-- Coalesce status changes. At most one script log is emitted every ten seconds.
local function report()
    local scheduled, timer_why = pcall(bsx.after, 10000, report)
    if not scheduled then return fail("report timer unavailable: " .. tostring(timer_why)) end
    if pending then bsx.log("clock_fast_forward: " .. pending); pending = nil end
end
local scheduled, timer_why = pcall(bsx.after, 10000, report)
if not scheduled then fail("report timer unavailable: " .. tostring(timer_why)) end
