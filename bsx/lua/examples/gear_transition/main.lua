-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- One Gear Hider transition write for one already-known numeric part key.
-- Requires Native approval and rule version 2 memory writes. This affects
-- all actors with that key and does not refresh or restore cached parts.
local function log(message) bsx.log("gear_transition: " .. message) end

local key = config.float("GearTransition", "PartKey", -1)
if not (key >= 0 and key <= 4294967295 and math.floor(key) == key) then
    return log("off: PartKey must be an already-known unsigned 32-bit part key")
end

local site = "PartInOutSocket::TransitionCheck"
local status, status_why = cdal.status(site)
if status ~= "resolved" and status ~= "verified" then
    return log("off: " .. site .. ": " .. tostring(status_why or status))
end
local offset, why = cdal.value("PartInOut::Visibility")
if offset == nil then return log("off: " .. tostring(why)) end
if offset ~= 0x20 then return log("off: visibility offset differs from the checked instruction") end

local rule, rule_why = cdal.rule(site, {
    expect = "45 0F B6 58 20", enabled = false,
    when = {{"[rdx+0x0].u32", "==", key}},
    set = {{string.format("[r8+0x%X].u8", offset), "set", 2}},
})
if not rule then return log("off: " .. tostring(rule_why)) end

local on, live = false, true
local function set_enabled(want)
    if not live then return false end
    local ok, reason = rule:enable(want)
    if not ok then
        local removed, remove_why = rule:remove()
        if not removed then log("remove failed: " .. tostring(remove_why)) end
        live = false
        log("off: cannot change rule: " .. tostring(reason))
        return false
    end
    on = want
    return true
end
local chord = config.string("GearTransition", "Hotkey", "ctrl+alt+numpad3")
local key_ok, key_why = pcall(bsx.hotkey, chord, function()
    if set_enabled(not on) then
        log(on and "on; wait for a native part transition" or "off; cached parts may stay hidden")
    end
end)
if not key_ok then
    local removed, remove_why = rule:remove()
    if not removed then log("remove failed: " .. tostring(remove_why)) end
    return log("off: cannot register hotkey: " .. tostring(key_why))
end
if not set_enabled(config.bool("GearTransition", "Enabled", false)) then return end
log((on and "on" or "off") .. ": one key, all actors; " .. chord .. " toggles")

local function report()
    if not live then return end
    local hits, reason = rule:hits()
    if hits == nil then return log("hit count unavailable: " .. tostring(reason)) end
    log("matching transitions=" .. hits .. "; a hit does not confirm a visible change")
    local ok, timer_why = pcall(bsx.after, 60000, report)
    if not ok then log("hit timer unavailable: " .. tostring(timer_why)) end
end
local timer_ok, timer_why = pcall(bsx.after, 60000, report)
if not timer_ok then log("hit timer unavailable: " .. tostring(timer_why)) end
