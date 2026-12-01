-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Preview of Sandevistan's older, non-smooth horizontal compensation mode.
-- Native approval gives this script full process trust. It affects EVERY body
-- reaching this instruction, including NPCs; it does not identify the player.
-- It does not slow time. Native approval required.
local function log(message) bsx.log("legacy_motion_compensation: " .. message) end

local scale = config.float("LegacyMotionCompensation", "TimeScale", 0.4)
local strength = config.float("LegacyMotionCompensation", "Strength", 1.0)
local maximum = config.float("LegacyMotionCompensation", "MaxFactor", 8.0)
if not (scale >= 0.05 and scale <= 1) then return log("off: TimeScale must be 0.05 to 1") end
if not (strength >= 0 and strength <= 2) then return log("off: Strength must be 0 to 2") end
if not (maximum >= 1 and maximum <= 20) then return log("off: MaxFactor must be 1 to 20") end

-- In the old mode, factor = min(maximum, max(1, 1 + (1 / scale - 1) * strength)).
-- This is fixed at startup: choose the actual steady scale, not an easing target.
local factor = math.min(maximum, math.max(1, 1 + (1 / scale - 1) * strength))
local rule, why = cdal.rule("PhysicsBody::IntegratePosition_Delta", {
    expect = "41 0F 58 45 00 41 0F 11 45 00", -- add the delta; store the position
    enabled = false,
    set = {
        {"xmm0.f32[0]", "mul", factor}, -- X; lane 1 (vertical) is unchanged
        {"xmm0.f32[2]", "mul", factor}, -- Z; lane 3 is unchanged
    },
})
if not rule then return log("off: " .. tostring(why)) end

local on, alive, changed, last_hits = false, true, false, 0
local function stop(reason)
    if not alive then return end
    alive = false
    local removed, error_text = rule:remove()
    if not removed then log("removal failed: " .. tostring(error_text)) end
    log("off: " .. reason)
end

local bound, key_error = pcall(bsx.hotkey, "ctrl+shift+numpad6", function()
    if not alive then return end
    local ok, reason = rule:enable(not on)
    if not ok then return stop("toggle failed: " .. tostring(reason)) end
    on, changed = not on, true
end)
if not bound then return stop("hotkey unavailable: " .. tostring(key_error)) end

-- Report state and executions at most once per ten seconds, never on a hook.
-- A hit is an execution, not proof of safe physics or player identification.
local function report()
    if not alive then return end
    local hits, reason = rule:hits()
    if hits == nil then return stop("hit count unavailable: " .. tostring(reason)) end
    if changed or hits ~= last_hits then
        log((on and "on" or "paused") .. "; all bodies; executions=" .. tostring(hits))
        last_hits, changed = hits, false
    end
    local scheduled, schedule_error = pcall(bsx.after, 10000, report)
    if not scheduled then stop("timer unavailable: " .. tostring(schedule_error)) end
end
local scheduled, schedule_error = pcall(bsx.after, 10000, report)
if not scheduled then return stop("timer unavailable: " .. tostring(schedule_error)) end
log(string.format("ready: paused; Ctrl+Shift+Numpad6 toggles x%.3f for all bodies", factor))
