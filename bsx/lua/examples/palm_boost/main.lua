-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Enhanced Force Palm's timed vertical-step operation, with a BSX hotkey.
-- Native approval is full trust. It affects all matching physics bodies.
-- See r5-flight.md; no in-game test has been done.
local ffi = require("ffi")
ffi.cdef[[unsigned long long __stdcall GetTickCount64(void);]]
local kernel = ffi.load("kernel32")
local function log(message) bsx.log("palm_boost: " .. message) end
local boost = config.float("PalmBoost", "BoostValue", 35)
local window = config.int("PalmBoost", "WindowMs", 180)
local cooldown = config.int("PalmBoost", "TriggerCooldownMs", 400)
if not (boost >= -1000 and boost <= 1000 and window >= 1 and window <= 5000
        and cooldown >= 0 and cooldown <= 60000) then
    return log("off: boost must be -1000..1000, window 1..5000 ms and cooldown 0..60000 ms")
end
local site = "PhysicsBody::IntegratePosition_Delta"
local status, status_why = cdal.status(site)
if status ~= "resolved" and status ~= "verified" then
    return log("off: " .. site .. ": " .. tostring(status_why or status))
end

-- $0 is the last hook timestamp in microseconds; $1 is the active deadline
-- in milliseconds; $2 is the last timestamp plus 10 microseconds. The mod's
-- callback first measures elapsed time, then replaces the vertical lane with
-- clamp(BoostValue * min(elapsed_seconds, 0.05), -50, 50), if elapsed >= 10 us.
-- The two rules are installed in this order: calculate, then update the clock.
local change, why = cdal.rule(site, {
    expect = "41 0F 58 45 00 41 0F 11 45 00", enabled = false,
    when = {
        {"r13:u", ">=", 0x100000}, {"tick", "<", "$1.u64"},
        {"$0.u64", ">", 0}, {"tick_us", ">=", "$2.u64"},
    },
    set = {
        {"%0.u64", "set", "tick_us"}, {"%0.u64", "sub", "$0.u64"},
        {"%0.u64", "min", 50000}, {"%1.f64", "set", "%0.u64"},
        {"%1.f64", "div", 1000000}, {"%1.f64", "mul", boost},
        {"%1.f64", "max", -50}, {"%1.f64", "min", 50},
        {"xmm0.f32[1]", "set", "%1.f64"},
    },
})
if not change then return log("off: boost rule: " .. tostring(why)) end
local clock, clock_why = cdal.rule(site, {
    expect = "41 0F 58 45 00 41 0F 11 45 00", enabled = false,
    when = {{"r13:u", ">=", 0x100000}, {"tick", "<", "$1.u64"}},
    set = {
        {"$0.u64", "set", "tick_us"}, {"$2.u64", "set", "$0.u64"},
        {"$2.u64", "add", 10},
    },
})
if not clock then
    local removed, remove_why = change:remove()
    if not removed then log("remove failed: " .. tostring(remove_why)) end
    return log("off: clock rule: " .. tostring(clock_why))
end

local live, armed, serial, last_press = true, false, 0, nil
local function fail(reason)
    if not live then return end
    live = false
    for _, rule in ipairs({change, clock}) do
        local removed, remove_why = rule:remove()
        if not removed then log("remove failed: " .. tostring(remove_why)) end
    end
    log("off: " .. tostring(reason))
end
local function pause()
    local cleared, clear_why = cdal.set_cell(1, 0, "u64")
    if not cleared then return fail("cannot clear deadline: " .. tostring(clear_why)) end
    for _, rule in ipairs({change, clock}) do
        local stopped, stop_why = rule:enable(false)
        if not stopped then return fail("cannot pause: " .. tostring(stop_why)) end
    end
    armed = false
end
local ok, key_why = pcall(bsx.hotkey, "ctrl+shift+numpad3", function()
    if not live then return end
    local read_ok, now = pcall(function() return tonumber(kernel.GetTickCount64()) end)
    if not read_ok or not now or now <= 0 then return fail("Windows clock unavailable: " .. tostring(now)) end
    if last_press and now - last_press < cooldown then return end
    last_press = now
    serial = serial + 1
    local ticket = serial
    local scheduled, timer_why = pcall(bsx.after, window, function()
        if live and ticket == serial then pause() end
    end)
    if not scheduled then return fail("window timer unavailable: " .. tostring(timer_why)) end
    if not armed then
        -- Keep the deadline at zero until both rules have been enabled.
        for _, rule in ipairs({change, clock}) do
            local enabled, enable_why = rule:enable(true)
            if not enabled then return fail("cannot arm: " .. tostring(enable_why)) end
        end
        armed = true
    end
    local published, publish_why = cdal.set_cell(1, now + window, "u64")
    if not published then return fail("cannot publish deadline: " .. tostring(publish_why)) end
    log("boost window started; all matching bodies")
end)
if not ok then return fail("hotkey unavailable: " .. tostring(key_why)) end

local last_hits = 0
local function report()
    if not live then return end
    local hits, reason = change:hits()
    if hits == nil then return fail("counter unavailable: " .. tostring(reason)) end
    if hits ~= last_hits then log("boosted steps: " .. tostring(hits)); last_hits = hits end
    local scheduled, timer_why = pcall(bsx.after, 30000, report)
    if not scheduled then return fail("counter timer unavailable: " .. tostring(timer_why)) end
end
local scheduled, timer_why = pcall(bsx.after, 30000, report)
if not scheduled then return fail("counter timer unavailable: " .. tostring(timer_why)) end
log("paused; ctrl+shift+numpad3 starts a boost window")
