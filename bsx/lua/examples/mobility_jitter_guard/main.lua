-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- A global horizontal-multiplier preview with Mobility's direction guard.
-- This affects NPCs and objects too; it does not read sprint/dodge input or
-- implement jumps or landings. See r5-flight.md before enabling it.
local function log(s) bsx.log("mobility_jitter_guard: " .. s) end
local factor = config.float("MobilityJitterGuard", "Factor", 1.5)
if not (factor >= 1 and factor <= 10) then return log("off: Factor must be 1 to 10") end
local site = "PhysicsBody::IntegratePosition_Write"
local ffi = require("ffi")
local ok, why = pcall(function()
    ffi.cdef[[
        int cdal_build_matched(void);
        unsigned int cdal_id_by_name(const char *name);
        int cdal_build_supports(unsigned int id, int require_checked);
    ]]
    local lib = ffi.load("cdal.dll")
    if lib.cdal_build_matched() == 0 then error("no exact game build match") end
    local id = lib.cdal_id_by_name(site)
    if id == 0 or lib.cdal_build_supports(id, 0) == 0 then error("no stored value for " .. site) end
end)
if not ok then return log("off: CDAL build requirements: " .. tostring(why)) end

-- The original direction cache has 16 records. Configure the table before
-- installing any rules, and leave the feature off if the host refuses it.
local called, configured, problem = pcall(cdal.table_rows, 0, 16)
if not called then return log("off: table setup: " .. tostring(configured)) end
if not configured then return log("off: table setup: " .. tostring(problem)) end

-- XMM0 contains the proposed position; R13 points at the old position.
-- Prepare both new lanes before changing the keyed record or either lane.
local function actions(recent)
    local a = {
        {"%0.f32", "set", "xmm0.f32[0]"}, {"%0.f32", "sub", "[r13].f32"},
        {"%1.f32", "set", "xmm0.f32[2]"}, {"%1.f32", "sub", "[r13+8].f32"},
        {"%2.f32", "set", "%0.f32"}, {"%2.f32", "mul", "%0.f32"},
        {"%3.f32", "set", "%1.f32"}, {"%3.f32", "mul", "%1.f32"},
        {"%2.f32", "add", "%3.f32"}, {"%2.f32", ">", 0.000025},
    }
    if recent then
        a[#a+1] = {"%2.f32", "set", "#0[r13].0.f32"}
        a[#a+1] = {"%2.f32", "mul", "%0.f32"}
        a[#a+1] = {"%3.f32", "set", "#0[r13].1.f32"}
        a[#a+1] = {"%3.f32", "mul", "%1.f32"}
        a[#a+1] = {"%2.f32", "add", "%3.f32"} -- negative means a reversal
    end
    a[#a+1] = {"%4.f32", "set", "%0.f32"}
    a[#a+1] = {"%4.f32", "mul", factor}
    a[#a+1] = {"%4.f32", "add", "[r13].f32"}
    a[#a+1] = {"%5.f32", "set", "%1.f32"}
    a[#a+1] = {"%5.f32", "mul", factor}
    a[#a+1] = {"%5.f32", "add", "[r13+8].f32"}
    a[#a+1] = {"#0[r13].0.f32", "set", "%0.f32"}
    a[#a+1] = {"#0[r13].1.f32", "set", "%1.f32"}
    a[#a+1] = {"#0[r13].2.u64", "set", "tick"}
    a[#a+1] = {"#0[r13].2.u64", "add", 250}
    if recent then a[#a+1] = {"%2.f32", ">=", 0} end
    a[#a+1] = {"xmm0.f32[0]", "set", "%4.f32"}
    a[#a+1] = {"xmm0.f32[2]", "set", "%5.f32"}
    return a
end

-- Order matters: an existing recent row is handled first; its new deadline
-- makes the expired rule skip. A new row is made only by the final rule.
-- Each rule holds the same table's nonblocking lock through its whole action.
local rules = {}
local function install(conditions, recent)
    local r, err = cdal.rule(site, {expect = "41 0F 11 45 00", enabled = false,
        stop_on_failure = true, when = conditions, set = actions(recent)})
    if r then rules[#rules+1] = r end
    return r, err
end
local nonnull = {"r13:u", ">=", 65536}
local first, err = install({nonnull, {"#0[r13].0", "present"},
    {"tick", "<", "#0[r13].2.u64"}}, true)
if first then first, err = install({nonnull, {"#0[r13].0", "present"},
    {"tick", ">=", "#0[r13].2.u64"}}, false) end
if first then first, err = install({nonnull, {"#0[r13].0", "absent"}}, false) end
if not first then
    local message = "off: " .. tostring(err)
    for _, r in ipairs(rules) do
        local removed, problem = r:remove()
        if not removed then error("mobility_jitter_guard: " .. message .. "; removal failed: " .. tostring(problem), 0) end
    end
    return log(message)
end

local alive, on = true, false
local function stop(reason)
    if not alive then return end
    alive = false
    for _, r in ipairs(rules) do
        local removed, problem = r:remove()
        if not removed then reason = reason .. "; removal failed: " .. tostring(problem) end
    end
    error("mobility_jitter_guard: off: " .. reason, 0)
end
ok, why = pcall(bsx.hotkey, "ctrl+alt+shift+numpad6", function()
    if not alive then return end
    local next_on = not on
    for _, r in ipairs(rules) do
        local changed, problem = r:enable(next_on)
        if not changed then return stop("toggle: " .. tostring(problem)) end
    end
    on = next_on
end)
if not ok then stop("hotkey: " .. tostring(why)) end
local function report()
    if not alive then return end
    local total = 0
    for _, r in ipairs(rules) do
        local hits, problem = r:hits()
        if hits == nil then stop("hit count: " .. tostring(problem)) end
        total = total + hits
    end
    local queued, failure = pcall(bsx.after, 10000, report)
    if not queued then stop("timer: " .. tostring(failure)) end
    log((on and "on" or "paused") .. "; all bodies; rule entries=" .. tostring(total))
end
ok, why = pcall(bsx.after, 10000, report)
if not ok then stop("timer: " .. tostring(why)) end
log("ready: paused; Ctrl+Alt+Shift+Numpad6 toggles the global preview")
