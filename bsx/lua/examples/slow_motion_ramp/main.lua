-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Ramp the timer clamp used by Crimson Sandevistan. This native-tier example
-- does not compensate player movement.
local function log(message) bsx.log("slow_motion_ramp: " .. message) end

local scale = config.float("SlowMotionRamp", "Scale", 0.4)
local ease_in = config.int("SlowMotionRamp", "EaseInMs", 250)
local ease_out = config.int("SlowMotionRamp", "EaseOutMs", 400)
if not (scale >= 0.05 and scale <= 0.98) then return log("off: Scale must be 0.05 to 0.98") end
if not (ease_in >= 0 and ease_in <= 60000 and ease_out >= 0 and ease_out <= 60000) then
    return log("off: easing times must be 0 to 60000 ms")
end

-- On Windows os.clock() is real time in seconds. FRAME reads it; the hook never does.
local tick = os.clock()

-- Start paused; no game value changes between installing and publishing a cap.
local rule, why = cdal.rule("FrameTimer::PrimaryScaleStore", {
    expect = "C5 FA 11 83 ?? 0C 00 00 C5 F8 28 D6",
    enabled = false,
    set = { {"xmm0.f32", "min", 1.0} },
})
if not rule then return log("off: " .. tostring(why)) end

local target_on, current, active, faulted = false, 1.0, false, false
local function fail(reason)
    faulted = true
    if active then
        local stopped, stop_why = rule:enable(false)
        if stopped then
            active = false
        else
            log("updates stopped but the rule may still be on: " .. tostring(stop_why))
            return log("update failed: " .. tostring(reason))
        end
    end
    log("off: " .. tostring(reason))
end

-- The inspected mod approaches its target by (1 - Scale) * elapsed / time.
-- FRAME publishes this cap; the hook itself never calls Lua.
local function advance()
    if faulted then return end
    local now = os.clock()
    local elapsed = math.max(0, (now - tick) * 1000)
    tick = now
    local target = target_on and scale or 1.0
    local duration = target_on and ease_in or ease_out
    local step = duration <= 1 and (1.0 - scale) or (1.0 - scale) * elapsed / duration
    if target_on then current = math.max(target, current - step)
    else current = math.min(target, current + step) end

    if current < 0.999 then
        local changed, reason = rule:set(1, current)
        if not changed then return fail(reason) end
        if not active then
            local enabled, enable_why = rule:enable(true)
            if not enabled then return fail(enable_why) end
            active = true
        end
    elseif active then
        local stopped, stop_why = rule:enable(false)
        if not stopped then return fail(stop_why) end
        active = false
    end
end

local registered, frame_why = pcall(bsx.on, "frame", advance)
if not registered then return log("off: FRAME unavailable: " .. tostring(frame_why)) end
local bound, key_why = pcall(bsx.hotkey, "ctrl+shift+numpad5", function()
    if faulted then return end
    advance() -- settle the previous direction before reversing it
    if faulted then return end
    target_on = not target_on
    advance() -- apply zero-duration changes immediately
    if not faulted then log(target_on and "easing in" or "easing out") end
end)
if not bound then return log("off: hotkey unavailable: " .. tostring(key_why)) end
if config.bool("SlowMotionRamp", "Enabled", false) then
    target_on = true
    advance()
end
if not faulted then log("ready: Ctrl+Shift+Numpad5 toggles") end

-- Avoid logging on a game hook and report executions no more than every 10 s.
local last_hits = 0
local function report_hits()
    if faulted then return end
    local hits, reason = rule:hits()
    if hits == nil then return log("hit count unavailable: " .. tostring(reason)) end
    if hits ~= last_hits then log("rule executions: " .. hits); last_hits = hits end
    local scheduled, schedule_why = pcall(bsx.after, 10000, report_hits)
    if not scheduled then log("hit reporting off: " .. tostring(schedule_why)) end
end
local scheduled, schedule_why = pcall(bsx.after, 10000, report_hits)
if not scheduled then log("hit reporting off: " .. tostring(schedule_why)) end
