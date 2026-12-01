-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- The on-foot filter and formula from the examined No Reload wrapper.
-- Name/object identity remains inferred; see r4-stamina.md.
-- Native approval gives this script full process trust. No in-game test yet.
local function log(s) bsx.log("onfoot_reload_predicate: " .. s) end
local report_seconds = config.int("OnfootReloadPredicate", "ReportSeconds", 10)
if not (report_seconds >= 10 and report_seconds <= 600) then
    return log("off: ReportSeconds must be 10 to 600")
end
local site = "FirearmAnimation::UpdateCall"
local names = {site, "FirearmAnimation::UpdateUpperFloat",
    "FirearmAnimation::UpdatePositionFloat", "FirearmAnimation::UpdateScaleFloat",
    "FirearmAnimation::UpdateStateLink"}

-- Scan-only addresses cannot approve a layout. These are CDAL metadata calls,
-- not calls into the game.
local ffi = require("ffi")
local ok, why = pcall(function()
    ffi.cdef[[
        int cdal_build_matched(void);
        unsigned int cdal_id_by_name(const char *name);
        int cdal_build_supports(unsigned int id, int require_checked);
    ]]
    local lib = ffi.load("cdal.dll")
    if lib.cdal_build_matched() == 0 then error("no exact game build match") end
    for _, name in ipairs(names) do
        local id = lib.cdal_id_by_name(name)
        if id == 0 or lib.cdal_build_supports(id, 0) == 0 then error("no stored value for " .. name) end
    end
end)
if not ok then return log("off: CDAL build requirements: " .. tostring(why)) end
local upper, upper_why = cdal.value("FirearmAnimation::UpdateUpperFloat")
local position, position_why = cdal.value("FirearmAnimation::UpdatePositionFloat")
local scale, scale_why = cdal.value("FirearmAnimation::UpdateScaleFloat")
local state_link, state_link_why = cdal.value("FirearmAnimation::UpdateStateLink")
if upper == nil or position == nil or scale == nil or state_link == nil then
    return log("off: offset unavailable: " .. tostring(upper_why or position_why or scale_why or state_link_why))
end
local old = upper == 0xF0 and position == 0x100 and scale == 0x108 and state_link == 0x118
local later = upper == 0xF8 and position == 0x108 and scale == 0x110 and state_link == 0x120
if not (old or later) then return log("off: unrecognized animation layout") end

local function field(offset, kind) return string.format("[rcx+0x%X].%s", offset, kind) end
-- The callee reads this pointer on the checked path. Its complete gameplay
-- meaning and the name object's identity still need a live trace.
local linked = field(state_link, "u64")
local p1 = "[rcx+0x68].u64"
local p2 = "[[rcx+0x68]+0x18].u64"
local name_pointer = "[[[rcx+0x68]+0x18]+0].u64"
local low, high = 65536, 140737488355328
local rule, err = cdal.rule(site, {
    expect = old and "E8 A8 DF FF FF" or "E8 88 DF FF FF",
    enabled = false, stop_on_failure = true,
    when = {
        {"r9b:u", "~=", 0}, {"rcx:u", ">=", low}, {"rcx:u", "<", high},
        {"[rcx+0x50].u8", "==", 0}, {"[rcx+0x91].u8", "==", 0},
        {"[rcx+0x94].u8", "==", 0}, {linked, "==", 0},
        {p1, ">=", low}, {p1, "<", high}, {p2, ">=", low}, {p2, "<", high},
        {name_pointer, ">=", low}, {name_pointer, "<", high},
    },
    -- The string is a third pointer read, one deeper than a text operand can
    -- express directly. Walk exactly one element at that pointer: @ is the
    -- text address, without borrowing or modifying a game register. r9b is
    -- nonzero above and max=1 limits even a flag greater than one to one walk.
    each = {list = name_pointer, count = "r9b:u", stride = 1, max = 1, set = {
        {"[@].str192", "contains", "/1_pc/"},
        {"[@].str192", "contains", "_reload_"},
        {"%0.u32", "set", 1},
    }},
    set = {
        {"%0.u32", "==", 1},
        {"%1.f32", "set", field(upper, "f32")},
        {"%2.f32", "set", field(position, "f32")},
        {"%3.f32", "set", field(scale, "f32")},
        {"%4.f32", "set", "xmm1.f32"},
        {"%1.f32", ">=", 0.1}, {"%1.f32", "<=", 15},
        {"%2.f32", ">=", 0}, {"%3.f32", ">=", 0.1},
        {"%3.f32", "<=", 32}, {"%4.f32", ">", 0},
        {"%4.f32", "<=", 0.25}, {"%2.f32", "<", "%1.f32"},
        {"%1.f32", "sub", "%2.f32"}, {"%1.f32", "add", 0.0001},
        {"%1.f32", "div", "%3.f32"}, {"xmm1.f32", "max", "%1.f32"},
    },
})
if not rule then return log("off: " .. tostring(err)) end

local alive, on = true, false
local function stop(reason)
    if not alive then return end
    alive = false
    local removed, problem = rule:remove()
    if not removed then reason = reason .. "; removal failed: " .. tostring(problem) end
    error("onfoot_reload_predicate: off: " .. reason, 0)
end
ok, why = pcall(bsx.hotkey, "ctrl+alt+shift+numpad7", function()
    if not alive then return end
    local changed, problem = rule:enable(not on)
    if not changed then return stop("toggle: " .. tostring(problem)) end
    on = not on
end)
if not ok then stop("hotkey: " .. tostring(why)) end
local function report()
    if not alive then return end
    local hits, problem = rule:hits()
    if hits == nil then stop("hit count: " .. tostring(problem)) end
    local queued, failure = pcall(bsx.after, report_seconds * 1000, report)
    if not queued then stop("timer: " .. tostring(failure)) end
    log((on and "on" or "paused") .. "; eligible call entries=" .. tostring(hits))
end
ok, why = pcall(bsx.after, report_seconds * 1000, report)
if not ok then stop("timer: " .. tostring(why)) end
log("ready: paused; Ctrl+Alt+Shift+Numpad7 toggles the on-foot filter")
