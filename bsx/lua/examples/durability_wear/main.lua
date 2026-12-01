-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Durability Wear: weapons and armour lose less (or no) durability.
-- Native tier: requires player approval.
--
-- The game applies every durability change through one function. At its first
-- instruction DX is the signed change, so one rule scales the negative ones.
local function log(message) bsx.log("durability_wear: " .. message) end

local factor = config.float("Durability", "WearFactor", 0)
if not (factor >= 0 and factor <= 1) then return log("off: WearFactor must be 0 to 1") end

local rule, why = cdal.rule("ItemDurability::ApplyDelta", {
    expect = "48 89 5C 24 08 48 89 6C 24 10",  -- the function's first two instructions
    enabled = config.bool("Durability", "Enabled", true),
    when = { {"dx", "<", 0} },
    set = { {"dx", "mul", factor} },
})
if not rule then return log("off: " .. tostring(why)) end

local chord = config.string("Durability", "Hotkey", "ctrl+numpad1")
local ok, key_why = pcall(bsx.hotkey, chord, function()
    rule:enable(not rule:active())
    log((rule:active() and "on" or "off") .. " (" .. rule:hits() .. " wear changes so far)")
end)
log((rule:active() and "on" or "off") .. ": wear x" .. factor .. "; "
    .. (ok and chord .. " toggles" or "no toggle key: " .. tostring(key_why)))
