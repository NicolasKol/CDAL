-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Flight Freedom's BlackstarStays action filter. Native approval gives this
-- script full process trust.
-- Do not load Flight Freedom's ASI with this example: they edit the same entry.
local function log(message) bsx.log("blackstar_stays: " .. message) end

-- At function entry R9 points to an action record. The ASI compares its first
-- eight bytes with this action identifier and answers false on a match. It does
-- not filter by actor, so this example also applies to any matching actor.
local rule, why = cdal.rule("FlightFreedom::StartAiAction", {
    expect = "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 50 49 8B ?? 08 49 8B D9 49 8B F0 48 8B F9",
    enabled = false,
    when = {{"[r9+0x0].u64", "==", 0x513043A8}},
    ret = {"eax", 0},
})
if not rule then return log("off: " .. tostring(why)) end

local on = false
local function switch(want)
    local ok, reason = rule:enable(want)
    if not ok then log("could not change state: " .. tostring(reason)); return end
    on = want
    log(on and "on" or "off")
end

if config.bool("BlackstarStays", "Enabled", false) then switch(true) end
local chord = config.string("BlackstarStays", "Hotkey", "ctrl+shift+numpad1")
local ok, reason = pcall(bsx.hotkey, chord, function() switch(not on) end)
if not ok then log("no toggle key: " .. tostring(reason)) end

-- At most one counter line per 30 seconds. A hit means the action matched,
-- not that a particular mount was identified or that flight was tested.
local function report()
    local count, error = rule:hits()
    if count == nil then return log("counter off: " .. tostring(error)) end
    log("matching actions refused: " .. tostring(count))
    local scheduled, schedule_error = pcall(bsx.after, 30000, report)
    if not scheduled then log("counter off: " .. tostring(schedule_error)) end
end
local scheduled, schedule_error = pcall(bsx.after, 30000, report)
if not scheduled then log("counter off: " .. tostring(schedule_error)) end
log("ready; " .. (ok and chord .. " toggles" or "toggle key unavailable"))
