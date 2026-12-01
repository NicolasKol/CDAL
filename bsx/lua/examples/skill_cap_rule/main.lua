-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Skill Cap Rule: native-tier example (requires Native approval).
-- This changes shared definitions for every matching actor. A changed row is
-- not restored by toggling off; earned/saved progress is not undone either.
local function log(message) bsx.log("skill_cap_rule: " .. message) end
local site = "SubLevelDefinition::MaximumComparison"
local field = "SubLevelDefinition::MaximumLevel"
local status = cdal.status(site)
if status ~= "resolved" and status ~= "verified" then
    return log("off: comparison does not have a stored build value: " .. tostring(status))
end
local offset, why = cdal.value(field)
if offset == nil then return log("off: maximum offset: " .. tostring(why)) end
-- Match register layout and jump length using the resolved MaximumLevel offset.
local forms
local ordinal_reg = "ebx"
local target_reg = "rax"
if offset == 0x18 then forms = {"3B 70 18 0F 8D CD 00 00 00"}
elseif offset == 0x24 then
    forms = {"3B 71 24 0F 8D E1 00 00 00"}
    ordinal_reg = "r14d"
    target_reg = "rcx"
elseif offset == 0x28 then forms = {"3B 70 28 0F 8D C0 00 00 00", "3B 70 28 0F 8D CD 00 00 00"}
else return log("off: unexpected maximum offset " .. tostring(offset)) end

local maximum = config.int("SkillCap", "Maximum", 999)
if maximum < 501 or maximum > 9999 then return log("off: Maximum must be 501 to 9999") end
local target = string.format("[%s+0x%X].i32", target_reg, offset)
local rule, problem
for _, expected in ipairs(forms) do
    rule, problem = cdal.rule(site, {
        expect = expected,
        enabled = false, -- no momentary activation before the hotkey is ready
        when = { {ordinal_reg, ">=", 20}, {ordinal_reg, "<=", 22},
                 {target, ">=", 1}, {target, "<=", 500} },
        set = { {target, "set", maximum} },
    })
    if rule or not string.find(tostring(problem), "differ from `expect`", 1, true) then break end
end
if not rule then return log("off: " .. tostring(problem)) end

local on = false
local function toggle(want)
    local ok, err = rule:enable(want)
    if not ok then log("cannot change rule: " .. tostring(err)); return end
    on = want
    log(on and "on: shared skill definitions may be changed" or
        "off: previously changed definitions remain until the game reloads them")
end
local chord = config.string("SkillCap", "Hotkey", "ctrl+shift+numpad8")
local ok, key_error = pcall(bsx.hotkey, chord, function() toggle(not on) end)
if not ok then
    local removed, remove_error = rule:remove()
    if not removed then log("could not remove disabled rule: " .. tostring(remove_error)) end
    return log("off: hotkey unavailable: " .. tostring(key_error))
end
local next_log = os.time() + 10
ok, problem = pcall(bsx.on, "frame", function()
    local now = os.time()
    if on and now >= next_log then
        next_log = now + 10
        local hits, err = rule:hits()
        if hits == nil then log("hit count unavailable: " .. tostring(err))
        else log("matching comparisons: " .. tostring(hits)) end
    end
end)
if not ok then
    local removed, remove_error = rule:remove()
    if not removed then log("could not remove disabled rule: " .. tostring(remove_error)) end
    return log("off: FRAME unavailable: " .. tostring(problem))
end
if config.bool("SkillCap", "Enabled", false) then toggle(true)
else log("off: " .. chord .. " enables the skill cap rule") end
