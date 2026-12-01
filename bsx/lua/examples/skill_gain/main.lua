-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Skill Gain: faster skill experience.
-- Native tier: requires player approval.
--
-- All sublevel experience goes through one function. On entry R8W is the
-- sublevel ordinal and R9 the signed change, so one rule multiplies positive
-- changes for ordinals 20 to 22. A result too large for R9 stays at its maximum.
local function log(message) bsx.log("skill_gain: " .. message) end

local factor = config.float("SkillGain", "Factor", 8)
if not (factor >= 0 and factor <= 1000) then return log("off: Factor must be 0 to 1000") end

local rule, why = cdal.rule("CommonSubLevelActorComponent::ApplyExperienceDelta", {
    expect = "48 89 5C 24 08",  -- mov [rsp+8],rbx, the first instruction on every checked build
    enabled = config.bool("SkillGain", "Enabled", true),
    when = { {"r8w", ">=", 20}, {"r8w", "<=", 22}, {"r9", ">", 0} },
    set = { {"r9", "mul", factor} },
})
if not rule then return log("off: " .. tostring(why)) end

local chord = config.string("SkillGain", "Hotkey", "ctrl+numpad6")
local ok, key_why = pcall(bsx.hotkey, chord, function()
    rule:enable(not rule:active())
    log((rule:active() and "on" or "off") .. " (" .. rule:hits() .. " gains so far)")
end)
log((rule:active() and "on" or "off") .. ": skill experience x" .. factor .. "; "
    .. (ok and chord .. " toggles" or "no toggle key: " .. tostring(key_why)))
