-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Scale positive ItemValue adjustments. Its relationship to Player Status
-- Modifier's item-gain hook is unconfirmed; no in-game test was run.
-- Native approval is required.
-- This is GLOBAL and includes transfers. It does not cover empty-slot copies.
local function log(message) bsx.log("item_gain_factor: " .. message) end
local SITE = "ItemValue::AdjustAmount"
local EXPECT = "40 53 48 83 EC 50 48 B8 00 00 00 00 00 00 00 80"

local status = cdal.status(SITE)
if status ~= "resolved" and status ~= "verified" then
    return log("off: " .. SITE .. ": " .. tostring(status))
end
local factor = config.float("ItemGainFactor", "Factor", 2)
if not (factor >= 0 and factor <= 100) then
    return log("off: Factor must be between 0 and 100")
end

-- R8 is the signed change. Ignore negative and zero changes and amounts
-- above one billion. The original native range checks run after this rule.
local rule, why = cdal.rule(SITE, {
    expect = EXPECT, enabled = false,
    when = {{"r8", ">", 0}, {"r8", "<=", 1000000000}},
    set = {{"r8", "mul", factor}},
})
if not rule then return log("off: " .. SITE .. ": " .. tostring(why)) end

local live, on = true, false
local function remove_rule()
    live = false
    local removed, reason = rule:remove()
    if not removed then log("could not remove rule: " .. tostring(reason)) end
end
local function toggle()
    if not live then return end
    local changed, reason = rule:enable(not on)
    if not changed then
        remove_rule()
        on = false
        return log("off: cannot change rule: " .. tostring(reason))
    end
    on = not on
    log(on and "on: positive adjustments change globally, including transfers" or "off")
end

local chord = config.string("ItemGainFactor", "Hotkey", "ctrl+alt+f11")
local ok
ok, why = pcall(bsx.hotkey, chord, toggle)
if not ok then
    remove_rule()
    return log("off: hotkey unavailable: " .. tostring(why))
end
log("off; " .. chord .. " toggles positive item adjustments")

-- A hit is a matching adjustment, not proof of a completed inventory change.
local last = 0
local function report()
    if not live then return end
    local count, reason = rule:hits()
    if count == nil then
        remove_rule()
        return log("off: hit counter unavailable: " .. tostring(reason))
    end
    if count ~= last then log("rule hits: " .. count); last = count end
    local scheduled, failure = pcall(bsx.after, 10000, report)
    if not scheduled then
        remove_rule()
        log("off: hit reporting unavailable: " .. tostring(failure))
    end
end
ok, why = pcall(bsx.after, 10000, report)
if not ok then
    remove_rule()
    return log("off: hit reporting unavailable: " .. tostring(why))
end
