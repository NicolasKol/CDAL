-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Wind Tuning: scale the getter used by Calmer Dynamic Wind, for every caller.
-- Requires Native approval.
local function log(message) bsx.log("wind_tuning: " .. message) end

local factor = config.float("WindTuning", "Multiplier", 0.10)
if not (factor >= 0 and factor <= 1) then return log("off: Multiplier must be 0 to 1") end

-- Each rule changes XMM1 before the game takes a maximum. The first path
-- needs the first rule; the second path needs both. Install both paused.
local rules = {}
local function remove_all()
    for _, r in ipairs(rules) do
        local ok, why = r:remove()
        if not ok then log("remove failed: " .. tostring(why)) end
    end
    rules = {}
end

-- A scanned address is not a checked build. Stored results plus expect
-- refuse an unknown or changed build rather than guessing its operands.
local base_status, base_why = cdal.status("Weather::DustClampedInput")
local final_status, final_why = cdal.status("Weather::DustSecondPathMaximum")
if base_status ~= "resolved" and base_status ~= "verified" then
    return log("off: base site: " .. tostring(base_why or base_status))
end
if final_status ~= "resolved" and final_status ~= "verified" then
    return log("off: second path: " .. tostring(final_why or final_status))
end

local base, why = cdal.rule("Weather::DustClampedInput", {
    expect = "C5 F8 57 C0 74 05 C5 FA 5F C1 C3 C5 FA 5F D1", enabled = false,
    when = {{"xmm1.f32", ">=", 0}}, set = {{"xmm1.f32", "mul", factor}},
})
if not base then return log("off: base site: " .. tostring(why)) end
rules[1] = base
local final, final_rule_why = cdal.rule("Weather::DustSecondPathMaximum", {
    expect = "C5 EA 5F C1 C3 CC CC CC CC", enabled = false,
    when = {{"xmm1.f32", ">=", 0}}, set = {{"xmm1.f32", "mul", factor}},
})
if not final then
    remove_all()
    return log("off: second path: " .. tostring(final_rule_why))
end
rules[2] = final

local on = false
local function set_enabled(want)
    for _, r in ipairs(rules) do
        local ok, why = r:enable(want)
        if not ok then
            remove_all()
            log("off: cannot change rule: " .. tostring(why))
            return false
        end
    end
    on = want
    return true
end

local chord = config.string("WindTuning", "Hotkey", "ctrl+alt+numpad2")
local key_ok, key_why = pcall(bsx.hotkey, chord, function()
    if #rules == 0 then return end
    if set_enabled(not on) then log(on and "on" or "off") end
end)
if not key_ok then
    remove_all()
    return log("off: cannot register hotkey: " .. tostring(key_why))
end
if not set_enabled(config.bool("WindTuning", "Enabled", true)) then return end
log((on and "on" or "off") .. ": factor " .. factor .. "; " .. chord .. " toggles")

-- The counts show which path ran. Do not log more than once every ten seconds.
local function report()
    if #rules == 0 then return end
    local a, why_a = rules[1]:hits()
    local b, why_b = rules[2]:hits()
    if a == nil or b == nil then return log("hit count unavailable: " .. tostring(why_a or why_b)) end
    log("hits: base=" .. a .. ", second path=" .. b)
    local ok, why = pcall(bsx.after, 60000, report)
    if not ok then log("hit timer unavailable: " .. tostring(why)) end
end
local timer_ok, timer_why = pcall(bsx.after, 60000, report)
if not timer_ok then log("hit timer unavailable: " .. tostring(timer_why)) end
