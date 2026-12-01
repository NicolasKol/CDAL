-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Flight Freedom: fly over towns and into no-fly zones, summon flying mounts anywhere.
-- Native tier: requires player approval. Do not run the
-- Flight Freedom ASI at the same time.
local ffi = require("ffi")
local function log(message) bsx.log("flight_freedom: " .. message) end
local function setting(key) return config.bool("FlightFreedom", key, true) end

-- Two checks are functions that answer yes or no; a rule makes them return
-- 0 (no) at once: "this region does not forbid the vehicle", "not above a road".
local CHECKS = {
    {"NoFlyZones", "VehicleRegion::ContainsRelatedKey", "48 89 5C 24 08 48 89 74 24 10"},
    {"TownFlight", "ConditionData_IsAboveRoad::Evaluate", "48 83 EC 28 48 8B 82 28 08 00 00"},
}
-- Two summon refusals are a JE (74 xx) that a JMP (EB xx) replaces. The jump
-- distance xx differs on 2976, so it is checked against the known values.
local BRANCHES = {
    {"AbyssSummon", "FlightFreedom::AbyssSummonBranch", {[0x75] = true, [0x7D] = true}},
    {"BlockedSummon", "FlightFreedom::BlockedSummonBranch", {[0x35] = true, [0x36] = true}},
}

local rules = {}
for _, c in ipairs(CHECKS) do
    if setting(c[1]) then
        local rule, why = cdal.rule(c[2], { expect = c[3], ret = {"eax", 0} })
        if rule then rules[#rules + 1] = rule else log(c[1] .. " off: " .. tostring(why)) end
    end
end

for _, b in ipairs(BRANCHES) do
    if setting(b[1]) then
        local at = tonumber(ffi.cast("uintptr_t", cdal.address(b[2])))
        if mem.read_u8(at) ~= 0x74 or not b[3][mem.read_u8(at + 1)] then
            log(b[1] .. " off: the game's bytes are not the checked jump")
        else
            local ok, why = cdal.patch(b[2], "\xEB")
            log(b[1] .. (ok and " on" or " off: " .. tostring(why)))
        end
    end
end

if #rules == 0 then return log("no flight rules on") end
local chord = config.string("FlightFreedom", "Hotkey", "ctrl+numpad3")
local ok, why = pcall(bsx.hotkey, chord, function()
    local on = not rules[1]:active()
    for _, r in ipairs(rules) do r:enable(on) end
    log("flight rules " .. (on and "on" or "off"))
end)
log(#rules .. " flight rules on; " .. (ok and chord .. " toggles them" or "no toggle key: " .. tostring(why)))
