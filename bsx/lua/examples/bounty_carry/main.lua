-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Bounty Carry: keep holding a captured bounty while you teleport.
-- Native tier: requires player approval.
--
-- The game decides to release a carry at four tests and asks one function
-- whether the holder still carries. During the window, rules make the tests
-- say "keep" (BL, or EDI and EBX, set to 0) and the function return 1.
local function log(message) bsx.log("bounty_carry: " .. message) end

local seconds = config.float("BountyCarry", "WindowSeconds", 8)
if not (seconds >= 0.5 and seconds <= 30) then return log("off: WindowSeconds must be 0.5 to 30") end
local SITES = {}
if config.bool("BountyCarry", "KeepCatch", true) then
    SITES[#SITES + 1] = {"CatchControl::ServerReleaseTest", "84 DB 74 22", {set = {{"bl", "set", 0}}}}
    SITES[#SITES + 1] = {"CatchControl::ClientReleaseTest", "84 DB 74 22", {set = {{"bl", "set", 0}}}}
    SITES[#SITES + 1] = {"CatchTransition::ReleaseTest", "84 DB 74 20", {set = {{"bl", "set", 0}}}}
    SITES[#SITES + 1] = {"CatchActorComponent::ReleaseWatchdogTest", "85 FF 75 04 85 DB 74 3E",
                         {set = {{"edi", "set", 0}, {"ebx", "set", 0}}}}
end
if config.bool("BountyCarry", "KeepCarried", true) then
    SITES[#SITES + 1] = {"ActorState::TestOtherEntriesOrFlag", "48 89 5C 24 08 44 8B 41 1C", {ret = {"eax", 1}}}
end
if #SITES == 0 then return log("off: KeepCatch and KeepCarried are both 0") end

-- Installed paused: nothing changes until the hotkey opens the window.
local rules = {}
for _, site in ipairs(SITES) do
    local spec = site[3]
    spec.expect, spec.enabled = site[2], false
    local rule, why = cdal.rule(site[1], spec)
    if not rule then
        for _, r in ipairs(rules) do r:remove() end  -- all or none
        return log("off: " .. site[1] .. ": " .. tostring(why))
    end
    rules[#rules + 1] = rule
end

local open, window = false, 0
local function set_open(want, message)
    for _, r in ipairs(rules) do r:enable(want) end
    open = want
    log(message)
end
local chord = config.string("BountyCarry", "Hotkey", "ctrl+numpad8")
local ok, why = pcall(bsx.hotkey, chord, function()
    window = window + 1
    if open then return set_open(false, "window closed") end
    local mine = window
    set_open(true, "window open for " .. seconds .. " s: no carry in the game is released")
    bsx.after(math.floor(seconds * 1000), function()
        if mine == window and open then set_open(false, "window over") end
    end)
end)
if not ok then
    for _, r in ipairs(rules) do r:remove() end
    return log("off: no hotkey: " .. tostring(why))
end
log("ready: " .. chord .. " opens a " .. seconds .. " s carry window")
