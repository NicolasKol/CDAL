-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Catch type rates: Desert Tooling's bug/fish catch classifier.
-- Requires Native approval.
local function log(message) bsx.log("catch types: " .. message) end
local SITE = "LootCatch::QuantityReady"
local EXPECT = "48 8D 95 D0 01 00 00 48 8D 8D B0 00 00 00"

-- Stored values exist only for checked builds, and `expect` below refuses
-- changed instructions, so an unknown build or a scanned guess stays off.
local status = cdal.status(SITE)
if status ~= "resolved" and status ~= "verified" then
    return log("off: " .. SITE .. ": " .. tostring(status))
end

local bugs = config.int("Catch", "Bugs", 1)
local fish = config.int("Catch", "Fish", 1)
local hotkey = config.string("Catch", "Hotkey", "ctrl+alt+f4")
if bugs < 1 or bugs > 100 or fish < 1 or fish > 100 then
    return log("off: Bugs and Fish must be whole numbers from 1 to 100")
end

-- At the site R15 is the actor and RAX is the actor's class object. Nested
-- reads are guarded by the rule engine; a missing pointer makes a check false.
local TYPE = "[[r15+0x88]+0x1].u8"
local CLASS = "[rax+0x5a].u8"
local choices = {
    {3, 0x80, bugs}, {6, 0x80, bugs},
    {6, 0x23, fish}, {6, 0x44, fish}, {6, 0x65, fish}, {6, 0x83, fish},
}
local rules = {}
local live = true
local function remove_all()
    live = false
    for _, rule in ipairs(rules) do
        local removed, why = rule:remove()
        if not removed then log("could not remove a rule: " .. tostring(why)) end
    end
    rules = {}
end

-- Install all rules paused so a partial installation cannot change a catch.
for _, choice in ipairs(choices) do
    local rule, why = cdal.rule(SITE, {
        expect = EXPECT, enabled = false,
        when = {{TYPE, "==", choice[1]}, {CLASS, "==", choice[2]}},
        set = {{"r8d", "set", choice[3]}},
    })
    if not rule then
        remove_all()
        return log("off: " .. SITE .. ": " .. tostring(why))
    end
    rules[#rules + 1] = rule
end

local on = false
local function set_enabled(want)
    if not live then return false end
    for _, rule in ipairs(rules) do
        local changed, why = rule:enable(want)
        if not changed then
            remove_all()
            on = false
            log("off: cannot change a rule: " .. tostring(why))
            return false
        end
    end
    on = want
    log(on and "on" or "off")
    return true
end

local bound, key_why = pcall(bsx.hotkey, hotkey, function() set_enabled(not on) end)
if not bound then
    remove_all()
    return log("off: hotkey unavailable: " .. tostring(key_why))
end
if config.bool("Catch", "Enabled", false) then
    if not set_enabled(true) then return end
else
    log("off; " .. hotkey .. " toggles bug and fish rates")
end

-- A hit means a rule ran, not that an item reached the bag. Log only changes.
local last_total = 0
local function report()
    if not live then return end
    local total = 0
    for _, rule in ipairs(rules) do
        local count, why = rule:hits()
        if count == nil then log("hit counter unavailable: " .. tostring(why)); return end
        total = total + count
    end
    if #rules == 0 then return end
    if total ~= last_total then log("rule hits: " .. total); last_total = total end
    local scheduled, why = pcall(bsx.after, 10000, report)
    if not scheduled then log("hit reporting stopped: " .. tostring(why)) end
end
local scheduled, schedule_why = pcall(bsx.after, 10000, report)
if not scheduled then log("hit reporting unavailable: " .. tostring(schedule_why)) end
