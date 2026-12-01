-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Stat Factors: scale stamina and HP costs, drains and recovery.
-- Native tier: requires player approval.
--
-- The game changes every stat through three places. At each, a register holds
-- the amount and memory says which stat it is (a 16-bit selector). One rule per
-- stat, place and direction multiplies the amount when the selector matches.
local function log(message) bsx.log("stat_factors: " .. message) end

-- Each place: {CDAL ID, its instruction, where the selector is, the amount register}.
local PLACES = {
    use   = {"SkillResource::OneOffAmount_Hook", "E8 ?? ?? ?? ?? 90", "[r8+0x0].u16", "r9"},
    rate  = {"StatEntry::EvaluatedRateCoefficient_Hook", "4D 85 C0 74 1C", "[rbx+0x0].u16", "r11"},
    delta = {"StatEntry::ImmediateDelta_Hook", "48 8B 4C 24 58 4C 8D 04 19", "[rsi+0x0].u16", "rbx"},
}
-- Each factor: {settings section, key, place, "<" for losses or ">" for gains}.
local FACTORS = {
    {"Stamina", "UseFactor", "use", "<"},
    {"Stamina", "DrainFactor", "rate", "<"}, {"Stamina", "RecoveryFactor", "rate", ">"},
    {"Stamina", "CostFactor", "delta", "<"}, {"Stamina", "GainFactor", "delta", ">"},
    {"Health", "DrainFactor", "rate", "<"}, {"Health", "RecoveryFactor", "rate", ">"},
    {"Health", "DamageFactor", "delta", "<"}, {"Health", "HealFactor", "delta", ">"},
}
local SELECTORS = {Stamina = "StatDefinitions::StaminaSelector", Health = "StatDefinitions::HpSelector"}

-- Which selector belongs to stamina and HP is read from the game's own stat
-- definitions: root slot -> root -> holder -> +8 data -> +0x10 definition.
local slot = cdal.address("StatDefinitions::ClientRoot")
local function selector(stat)
    local offset = cdal.value(SELECTORS[stat])
    local p = mem.read_ptr(slot)
    for _, step in ipairs({0, 8, 0x10}) do
        if not p or p == 0 then return nil end
        p = mem.read_ptr(p + step)
    end
    if not p or p == 0 or not offset then return nil end
    local lo, hi = mem.read_u8(p + offset), mem.read_u8(p + offset + 1)
    if not lo or not hi or lo + hi * 256 == 0xFFFF then return nil end  -- 0xFFFF: not set up yet
    return lo + hi * 256
end

local rules, wanted = {}, {}
for _, f in ipairs(FACTORS) do
    local factor = config.float(f[1], f[2], f[2] == "UseFactor" and 0 or 1)
    if not (factor >= 0 and factor <= 1000) then return log("off: " .. f[1] .. " " .. f[2] .. " must be 0 to 1000") end
    if factor ~= 1 then wanted[#wanted + 1] = {stat = f[1], place = PLACES[f[3]], sign = f[4], factor = factor} end
end
if #wanted == 0 then return log("off: every factor is 1") end

local function remove_all()
    for _, w in ipairs(rules) do w.rule:remove() end
    rules = {}
end

-- Rules start paused; they turn on once both selectors are known.
local function install()
    for _, w in ipairs(wanted) do
        local place = w.place
        local rule, why = cdal.rule(place[1], {
            expect = place[2],
            enabled = false,
            when = { {place[3], "==", 0}, {place[4], w.sign, 0} },
            set = { {place[4], "mul", w.factor} },
        })
        if not rule then remove_all(); log("off: " .. place[1] .. ": " .. tostring(why)); return false end
        rules[#rules + 1] = {rule = rule, stat = w.stat}
    end
    return true
end

local on = false
local function apply()  -- returns false while a selector cannot be read yet
    local known = {Stamina = selector("Stamina"), Health = selector("Health")}
    local ready = true
    for _, w in ipairs(rules) do
        local value = known[w.stat]
        if value then w.rule:when(1, value) else ready = false end
        w.rule:enable(on and value ~= nil)
    end
    return ready
end

if not install() then return end
on = config.bool("StatFactors", "Enabled", false)
local function refresh() apply(); bsx.after(1000, refresh) end  -- definitions can be rebuilt
refresh()

local chord = config.string("StatFactors", "Hotkey", "ctrl+f4")
local ok, why = pcall(bsx.hotkey, chord, function()
    on = not on
    local ready = apply()
    log(on and (ready and "on" or "on, waiting for the game's stat definitions") or "off")
end)
log((on and "on" or "off") .. " (" .. #rules .. " changed factors); " .. (ok and chord .. " toggles" or "no toggle key: " .. tostring(why)))
