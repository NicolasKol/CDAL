-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- A global, per-position direction-history preview. It does not identify the
-- player, read analog input, suppress locked movement or slow the world.
-- Read r6-combat.md before enabling this full-trust script.
local function log(s) bsx.log("motion_smooth_history: " .. s) end
local step = config.float("MotionSmoothHistory", "Step", 0.07)
local weight = config.float("MotionSmoothHistory", "DirectionWeight", 0.30)
if not (step > 0 and step <= 1) then return log("off: Step must be greater than 0 and at most 1") end
if not (weight >= 0 and weight <= 1) then return log("off: DirectionWeight must be 0 to 1") end
local site = "PhysicsBody::IntegratePosition_Delta"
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

local function actions(recent)
    -- Normalize the current X/Z step. Division by zero, an unreadable value
    -- or nonfinite arithmetic stops before changing the row or a game lane.
    local a = {
        {"%0.f32", "set", "xmm0.f32[0]"}, {"%1.f32", "set", "xmm0.f32[2]"},
        {"%2.f32", "set", "%0.f32"}, {"%2.f32", "mul", "%0.f32"},
        {"%3.f32", "set", "%1.f32"}, {"%3.f32", "mul", "%1.f32"},
        {"%2.f32", "add", "%3.f32"}, {"%2.f32", "sqrt", "%2.f32"},
        {"%0.f32", "div", "%2.f32"}, {"%1.f32", "div", "%2.f32"},
    }
    if recent then
        -- Blend with this body's last unit direction, then normalize again.
        a[#a+1] = {"%0.f32", "mul", weight}
        a[#a+1] = {"%1.f32", "mul", weight}
        a[#a+1] = {"%2.f32", "set", "#0[r13].0.f32"}
        a[#a+1] = {"%2.f32", "mul", 1 - weight}
        a[#a+1] = {"%0.f32", "add", "%2.f32"}
        a[#a+1] = {"%2.f32", "set", "#0[r13].1.f32"}
        a[#a+1] = {"%2.f32", "mul", 1 - weight}
        a[#a+1] = {"%1.f32", "add", "%2.f32"}
        a[#a+1] = {"%2.f32", "set", "%0.f32"}
        a[#a+1] = {"%2.f32", "mul", "%0.f32"}
        a[#a+1] = {"%3.f32", "set", "%1.f32"}
        a[#a+1] = {"%3.f32", "mul", "%1.f32"}
        a[#a+1] = {"%2.f32", "add", "%3.f32"}
        a[#a+1] = {"%2.f32", "sqrt", "%2.f32"}
        a[#a+1] = {"%0.f32", "div", "%2.f32"}
        a[#a+1] = {"%1.f32", "div", "%2.f32"}
    end
    a[#a+1] = {"#0[r13].0.f32", "set", "%0.f32"}
    a[#a+1] = {"#0[r13].1.f32", "set", "%1.f32"}
    a[#a+1] = {"xmm0.f32[0]", "set", "%0.f32"}
    a[#a+1] = {"xmm0.f32[0]", "mul", step}
    a[#a+1] = {"xmm0.f32[2]", "set", "%1.f32"}
    a[#a+1] = {"xmm0.f32[2]", "mul", step}
    return a
end

-- An existing row is checked first. An absent row is initialized by the
-- second rule. Within each rule the row's check, read and writes share one
-- nonblocking table lock; a busy table leaves the game step unchanged.
local rules = {}
local function install(presence, recent)
    local r, err = cdal.rule(site, {expect = "41 0F 58 45 00 41 0F 11 45 00",
        enabled = false, stop_on_failure = true,
        when = {{"r13:u", ">=", 65536}, {"#0[r13].0", presence}}, set = actions(recent)})
    if r then rules[#rules+1] = r end
    return r, err
end
local first, err = install("present", true)
if first then first, err = install("absent", false) end
if not first then
    local message = "off: " .. tostring(err)
    for _, r in ipairs(rules) do
        local removed, problem = r:remove()
        if not removed then error("motion_smooth_history: " .. message .. "; removal failed: " .. tostring(problem), 0) end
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
    error("motion_smooth_history: off: " .. reason, 0)
end
ok, why = pcall(bsx.hotkey, "ctrl+alt+shift+numpad8", function()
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
log("ready: paused; Ctrl+Alt+Shift+Numpad8 toggles the global preview")
