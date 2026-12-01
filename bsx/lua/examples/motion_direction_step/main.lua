-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- A stateless direction experiment, inspired by Sandevistan's smooth mode.
-- It affects EVERY matching physics body, including NPCs and objects. It does
-- not identify the player, smooth direction, check input, or slow the world.
-- Native tier: full-trust script; requires player approval.
local function log(message) bsx.log("motion_direction_step: " .. message) end

local step = config.float("MotionDirectionStep", "Step", 0.07)
local minimum = config.float("MotionDirectionStep", "MinDelta", 0.0001)
if not (step > 0 and step <= 1) then return log("off: Step must be greater than 0 and at most 1") end
if not (minimum >= 0.000001 and minimum <= 1) then return log("off: MinDelta must be 0.000001 to 1") end
local site = "PhysicsBody::IntegratePosition_Delta"
local status, status_why = cdal.status(site)
if status ~= "resolved" and status ~= "verified" then
    return log("off: " .. site .. ": " .. tostring(status_why or status))
end

-- Length = sqrt(X*X + Z*Z). Only after the length check and all arithmetic
-- succeeds do we replace the two horizontal lanes. Scratch values belong to
-- this call, so different physics calls do not share a direction or length.
local rule, why = cdal.rule(site, {
    expect = "41 0F 58 45 00 41 0F 11 45 00",
    enabled = false,
    stop_on_failure = true,
    set = {
        {"%0.f64", "set", "xmm0.f32[0]"},
        {"%1.f64", "set", "xmm0.f32[2]"},
        {"%2.f64", "set", "%0.f64"},
        {"%2.f64", "mul", "%0.f64"},
        {"%3.f64", "set", "%1.f64"},
        {"%3.f64", "mul", "%1.f64"},
        {"%2.f64", "add", "%3.f64"},
        {"%2.f64", "sqrt", "%2.f64"},
        {"%2.f64", ">", minimum},
        {"%0.f64", "div", "%2.f64"},
        {"%1.f64", "div", "%2.f64"},
        {"%0.f64", "mul", step},
        {"%1.f64", "mul", step},
        {"xmm0.f32[0]", "set", "%0.f64"},
        {"xmm0.f32[2]", "set", "%1.f64"},
    },
})
if not rule then return log("off: " .. tostring(why)) end

local on, alive, changed, last_hits, failure = false, true, false, 0, nil
local function stop(reason)
    if not alive then return end
    alive = false
    local removed, error_text = rule:remove()
    if not removed then reason = reason .. "; removal failed: " .. tostring(error_text) end
    failure = "off: " .. reason
end

local bound, key_error = pcall(bsx.hotkey, "ctrl+alt+numpad8", function()
    if not alive then return end
    local ok, reason = rule:enable(not on)
    if not ok then return stop("toggle failed: " .. tostring(reason)) end
    on, changed = not on, true
end)
if not bound then
    stop("hotkey unavailable: " .. tostring(key_error))
    return log(failure)
end

-- The count includes calls stopped by the length or arithmetic checks.
local function report()
    if failure then return log(failure) end
    local hits, reason = rule:hits()
    if hits == nil then
        stop("hit count unavailable: " .. tostring(reason))
        return log(failure)
    end
    local scheduled, schedule_error = pcall(bsx.after, 10000, report)
    if not scheduled then
        stop("timer unavailable: " .. tostring(schedule_error))
        return log(failure)
    end
    if changed or hits ~= last_hits then
        log((on and "on" or "paused") .. "; all bodies; rule entries=" .. tostring(hits))
        last_hits, changed = hits, false
    end
end
local scheduled, schedule_error = pcall(bsx.after, 10000, report)
if not scheduled then
    stop("timer unavailable: " .. tostring(schedule_error))
    return log(failure)
end
log("ready: paused; Ctrl+Alt+Numpad8 toggles a stateless step for all bodies")
