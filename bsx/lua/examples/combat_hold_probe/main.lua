-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Observation only: the key is not consumed and no game state is changed.
-- This is not Combat Evolved or Guard Cancel: the original filters, input
-- polling and controller behavior are not established for this probe.
local function log(message) bsx.log("combat_hold_probe: " .. message) end
local key = config.int("CombatHoldProbe", "Key", 32)
local hold = config.int("CombatHoldProbe", "HoldMs", 400)
if key < 1 or key > 255 then return log("off: Key must be 1 to 255") end
if hold < 1 or hold > 10000 then return log("off: HoldMs must be 1 to 10000") end

local site = "ClientCharacterControlActorComponent::CheckConditionExtend"
local status, why = cdal.status(site)
if status ~= "resolved" and status ~= "verified" then
    return log("off: " .. site .. ": " .. tostring(why or status))
end

-- $0 says a KEY down has reached Lua; $1 is its deadline in the rule's
-- monotonic milliseconds. The rule sees no physical-input timestamp: KEY
-- delivery is queued until FRAME. A hit only means this entry was reached
-- after that deadline while the latest delivered key state was held.
local rule, error_text = cdal.rule(site, {
    expect = "48 89 5C 24 10 48 89 6C 24 18",
    enabled = false,
    stop_on_failure = true,
    when = { {"$0.u64", "==", 1}, {"tick", ">=", "$1.u64"} },
    set = { {"$2.u64", "set", "tick"} },
})
if not rule then return log("off: " .. tostring(error_text)) end

local on, alive, changed, last_hits, failure = false, true, false, 0, nil
local function stop(reason)
    if not alive then return end
    alive = false
    local removed, err = rule:remove()
    if not removed then reason = reason .. "; removal failed: " .. tostring(err) end
    failure = "off: " .. reason
end
local function set_cell(index, value)
    local ok, err = cdal.set_cell(index, value, "u64")
    if not ok then stop("input state unavailable: " .. tostring(err)); return false end
    return true
end

local subscribed, subscribe_error = pcall(bsx.on, "key", function(e)
    if not alive or not on then return end
    if e.reset or (e.virtual_key == key and not e.down) then
        set_cell(0, 0)  -- includes focus-loss and queue-overflow reset
    elseif e.virtual_key == key and e.down and not e["repeat"] then
        local now, tick_error = cdal.tick()
        if now == nil then return stop("clock unavailable: " .. tostring(tick_error)) end
        -- Publish the deadline first. A game thread must not see held=1 with
        -- the previous deadline for this press.
        if set_cell(0, 0) and set_cell(1, now + hold) then set_cell(0, 1) end
    end
end)
if not subscribed then
    stop("KEY unavailable: " .. tostring(subscribe_error))
    return log(failure)
end

local bound, key_error = pcall(bsx.hotkey, "ctrl+alt+shift+numpad5", function()
    if not alive then return end
    -- Never reuse a held observation after pausing or re-enabling the probe.
    if not set_cell(0, 0) then return end
    local ok, err = rule:enable(not on)
    if not ok then return stop("toggle failed: " .. tostring(err)) end
    on, changed = not on, true
end)
if not bound then
    stop("hotkey unavailable: " .. tostring(key_error))
    return log(failure)
end

local function report()
    if failure then return log(failure) end
    local hits, err = rule:hits()
    if hits == nil then stop("hit count unavailable: " .. tostring(err)); return log(failure) end
    local scheduled, schedule_error = pcall(bsx.after, 10000, report)
    if not scheduled then stop("timer unavailable: " .. tostring(schedule_error)); return log(failure) end
    if changed or hits ~= last_hits then
        log((on and "on" or "paused") .. "; held-key condition entries=" .. tostring(hits))
        last_hits, changed = hits, false
    end
end
local scheduled, schedule_error = pcall(bsx.after, 10000, report)
if not scheduled then stop("timer unavailable: " .. tostring(schedule_error)); return log(failure) end
log("ready: paused; Ctrl+Alt+Shift+Numpad5 toggles observation")
