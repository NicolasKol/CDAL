-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Ammo Saving: shooting does not use up arrows and other ammunition.
-- Native tier: requires player approval.
--
-- When ammunition is used, one caller asks a lookup function for a chance
-- value, with a selector in R8D. The ammunition-saving mod answers 1000000 for
-- six selectors. Each rule here does the same: only for that one caller (the
-- return address at [rsp] on entry) and one selector, the function returns
-- 1000000 at once. Every other call runs normally.
local function log(message) bsx.log("ammo_saving: " .. message) end
local SELECTORS = {1000000, 1000013, 1000014, 1000015, 1000017, 1000018}

local caller = cdal.address("AmmoSave::ChanceLookupReturn")
local start = config.bool("Ammo", "Enabled", true)
local rules = {}
for _, selector in ipairs(SELECTORS) do
    local rule, why = cdal.rule("AmmoSave::ChanceLookup", {
        expect = "E9 ?? ?? ?? ??",  -- the entry is a jump on every checked build
        enabled = start,
        when = { {"[rsp+0x0].u64", "==", caller}, {"r8d", "==", selector} },
        ret = {"eax", 1000000},
    })
    if not rule then
        for _, r in ipairs(rules) do r:remove() end  -- all six or none
        return log("off: " .. tostring(why))
    end
    rules[#rules + 1] = rule
end

local function hits()
    local total = 0
    for _, r in ipairs(rules) do total = total + r:hits() end
    return total
end
local chord = config.string("Ammo", "Hotkey", "ctrl+numpad2")
local ok, why = pcall(bsx.hotkey, chord, function()
    local on = not rules[1]:active()
    for _, r in ipairs(rules) do r:enable(on) end
    log((on and "on" or "off") .. " (" .. hits() .. " matching uses so far)")
end)
log((start and "on" or "off") .. "; " .. (ok and chord .. " toggles" or "no toggle key: " .. tostring(why)))
