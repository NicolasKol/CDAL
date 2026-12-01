-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- First eligible, non-neutral descriptor after the game's getter returns.
-- Native approval is required; see r6-combat.md. No in-game test has run.
local function log(s) bsx.log("menu_first_descriptor: " .. s) end
local site = "UiControlManager::GetMenuTimeScale"
local phase = "UIGamePlayControl::Phase"
local speed_field = "UiControlDescriptor::RequestedTimeScale"
local link_field = "UiControl::DescriptorLink"
local required = {site, phase, speed_field, link_field}
local target = config.float("MenuFirstDescriptor", "Speed", 0.3)
if not (target > 0.001 and target < 0.99) then
    return log("off: Speed must be between 0.001 and 0.99")
end

-- These are CDAL metadata calls, not calls into the game. In particular, a
-- scan result is not enough to approve this layout on an unknown build.
local ffi = require("ffi")
local ok, why = pcall(function()
    ffi.cdef[[
        int cdal_build_matched(void);
        unsigned int cdal_id_by_name(const char *name);
        int cdal_build_supports(unsigned int id, int require_checked);
    ]]
    local lib = ffi.load("cdal.dll")
    if lib.cdal_build_matched() == 0 then error("no exact game build match") end
    for _, name in ipairs(required) do
        local id = lib.cdal_id_by_name(name)
        if id == 0 or lib.cdal_build_supports(id, 0) == 0 then error("no stored value for " .. name) end
    end
end)
if not ok then return log("off: CDAL build requirements: " .. tostring(why)) end
local state, state_why = cdal.value("UIGamePlayControl::Phase")
if state == nil then return log("off: " .. phase .. ": " .. tostring(state_why)) end
local speed, speed_why = cdal.value("UiControlDescriptor::RequestedTimeScale")
if speed == nil then return log("off: " .. speed_field .. ": " .. tostring(speed_why)) end
local link, link_why = cdal.value("UiControl::DescriptorLink")
if link == nil then return log("off: " .. link_field .. ": " .. tostring(link_why)) end
-- The site and both complete layouts have been checked on all seven images.
if not ((state == 0x26F and speed == 0x23C and link == 0x10) or
        (state == 0x281 and speed == 0x24C and link == 0x28)) then
    return log("off: unrecognized control layout")
end

local entry = "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20"
local pointer = string.format("[[[@]+0xA0]+0x%X].u64", link)
local state_value = string.format("[rax+0x%X].u8", state)
local speed_value = string.format("[rax+0x%X].f32", speed)

-- The first installed function rule is the outer wrapper in CDAL's
-- equal-priority chain. It saves this thread's previous value per invocation,
-- initializes it, then checks the value supplied by the inner rule after the
-- native getter returns. Restore the previous value before any check step.
local outer, err = cdal.rule(site, {
    after = true, enabled = false, expect = entry, stop_on_failure = true,
    before = {{"%0.f32", "set", "^1.f32"}, {"^1.f32", "set", 1}},
    set = {
        {"%1.f32", "set", "^1.f32"}, {"^1.f32", "set", "%0.f32"},
        {"xmm0.f32", ">", 0}, {"xmm0.f32", "<", 0.999},
        {"%1.f32", "sub", "xmm0.f32"}, {"%1.f32", "mul", "%1.f32"},
        {"%1.f32", "<", 0.00000001},
        {"%2.f32", "set", target}, {"%2.f32", "sub", "xmm0.f32"},
        {"%2.f32", "mul", "%2.f32"}, {"%2.f32", "<", 0.00000001},
        {"xmm0.f32", "set", 0},
    },
})
if not outer then return log("off: wrapper: " .. tostring(err)) end

-- The list is an array of pointers, not an array of descriptors. The rule
-- saves and restores RAX around the deeper guarded pointer walk. Failed reads
-- leave the sentinel state/speed values, so that element is skipped. Keeping
-- stop_on_failure off here is essential: RAX must always be restored.
local inner
inner, err = cdal.rule(site, {
    after = true, enabled = false, expect = entry,
    each = {list = "[[rcx+0x38]+0].u64", count = "[[rcx+0x38]+8].u32",
        stride = 8, max = 1024,
        set = {
            {"^1.f32", "==", 1},
            {pointer, "~=", 0},
            {"%7.u64", "set", "rax:u"}, {"rax:u", "set", 0},
            {"rax:u", "set", pointer},
            {"%6.u8", "set", 255}, {"%6.u8", "set", state_value},
            {"%2.f32", "set", 1}, {"%2.f32", "set", speed_value},
            {"rax:u", "set", "%7.u64"},
            {"%6.u8", "<=", 1},
            {"%3.f32", "set", "%2.f32"}, {"%3.f32", "sub", 1},
            {"%3.f32", "mul", "%3.f32"}, {"%3.f32", ">", 0.000000000001},
            {"^1.f32", "set", "%2.f32"},
        }},
})
if not inner then
    local removed, problem = outer:remove()
    return log("off: list rule: " .. tostring(err) .. (removed and "" or "; removal failed: " .. tostring(problem)))
end

local live, on, pending = true, false, nil
local function stop(reason)
    live, on = false, false
    local a, a_why = outer:remove()
    local b, b_why = inner:remove()
    local problem = "menu_first_descriptor: off: " .. tostring(reason)
    if not a then problem = problem .. "; wrapper removal failed: " .. tostring(a_why) end
    if not b then problem = problem .. "; list removal failed: " .. tostring(b_why) end
    -- Lua cannot unregister one hotkey; an error stops the script so the host
    -- removes its hotkey token and any remaining hooks before closing it.
    error(problem, 0)
end
ok, why = pcall(bsx.hotkey, "ctrl+alt+shift+numpad1", function()
    if not live then return end
    local next_on = not on
    -- An enabled outer rule without a scan only sees the neutral sentinel;
    -- an enabled inner rule alone never changes the function result.
    local changed, problem = inner:enable(next_on)
    if not changed then return stop("list toggle: " .. tostring(problem)) end
    changed, problem = outer:enable(next_on)
    if not changed then return stop("wrapper toggle: " .. tostring(problem)) end
    on = next_on
    pending = on and "on" or "paused"
end)
if not ok then stop("hotkey: " .. tostring(why)) end

local function report()
    if not live then return end
    local hits, problem = inner:hits()
    if hits == nil then stop("hit count: " .. tostring(problem)) end
    local scheduled, timer_error = pcall(bsx.after, 10000, report)
    if not scheduled then stop("timer: " .. tostring(timer_error)) end
    log((pending or (on and "on" or "paused")) .. "; getter calls=" .. tostring(hits))
    pending = nil
end
ok, why = pcall(bsx.after, 10000, report)
if not ok then stop("timer: " .. tostring(why)) end
log("ready: paused; Ctrl+Alt+Shift+Numpad1 toggles the global filter")
