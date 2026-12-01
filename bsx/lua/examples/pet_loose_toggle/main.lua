-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Pet loose loot toggle: the loose-item switch from Master Looter.
-- Requires Native approval; applies globally to matching conditions.
local function log(message) bsx.log("pet loose loot: " .. message) end
local SITE = "ConditionData_IsPetLooting::Evaluate"
local EXPECT = "48 89 5C 24 08 48 89 74 24 18 48 89 7C 24 20"

-- Stored values exist only for checked builds, and `expect` below refuses
-- changed instructions, so an unknown build or a scanned guess stays off.
local status = cdal.status(SITE)
if status ~= "resolved" and status ~= "verified" then
    return log("off: " .. SITE .. ": " .. tostring(status))
end

-- This is a three-valued condition, not a boolean. The ASI returns code 1
-- for its "stop loose items" switch. Other kinds of pet work are separate.
local rule, why = cdal.rule(SITE, {
    expect = EXPECT,
    enabled = false,
    ret = {"eax", 1},
})
if not rule then return log("off: " .. SITE .. ": " .. tostring(why)) end
local live = true
local function remove_rule()
    live = false
    local removed, reason = rule:remove()
    if not removed then log("could not remove the rule: " .. tostring(reason)) end
end
local on = false
local function set_enabled(want)
    if not live then return false end
    local changed, reason = rule:enable(want)
    if not changed then
        remove_rule()
        on = false
        log("off: cannot change the rule: " .. tostring(reason))
        return false
    end
    on = want
    log(on and "on: the loose-item condition returns 1 globally" or "off")
    return true
end

local chord = config.string("PetLooseLoot", "Hotkey", "ctrl+alt+f5")
local ok
ok, why = pcall(bsx.hotkey, chord, function() set_enabled(not on) end)
if not ok then remove_rule(); return log("off: hotkey unavailable: " .. tostring(why)) end
if config.bool("PetLooseLoot", "Enabled", false) then
    if not set_enabled(true) then return end
else
    log("off; " .. chord .. " toggles the loose-item condition")
end

local last_count = 0
local function report()
    if not live then return end
    local count, reason = rule:hits()
    if count == nil then log("hit counter unavailable: " .. tostring(reason)); return end
    if count ~= last_count then log("rule hits: " .. count); last_count = count end
    local scheduled, failure = pcall(bsx.after, 10000, report)
    if not scheduled then log("hit reporting stopped: " .. tostring(failure)) end
end
ok, why = pcall(bsx.after, 10000, report)
if not ok then log("hit reporting unavailable: " .. tostring(why)) end
