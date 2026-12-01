-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Scale the getter's result for every caller. Native approval is required.
-- Starts paused.
local function log(message) bsx.log("wind_result: " .. message) end
local factor = config.float("WindResult", "Multiplier", 0.10)
if not (factor >= 0 and factor <= 1) then return log("off: Multiplier must be 0 to 1") end

local site = "Weather::GetDustIntensity"
local status, why = cdal.status(site)
if status ~= "resolved" and status ~= "verified" then
    return log("off: " .. site .. ": " .. tostring(why or status))
end

-- The checked entry has two exact forms. Retry the later form only when
-- the first byte check fails, never after a hook conflict or another error.
-- The hook calls the next function, then acts on its XMM0 float result.
local function install(expect)
    return cdal.rule(site, {
        expect = expect, enabled = false, after = true,
        when = {{"xmm0.f32", ">=", 0}},
        set = {{"xmm0.f32", "mul", factor}},
    })
end
local rule, rule_why = install("48 8B 41 60 41 B8 40 00 00 00 48 85 C0 41 B9 60 01 00 00")
if not rule and string.find(tostring(rule_why), "differ from `expect`", 1, true) then
    rule, rule_why = install("48 8B 41 60 41 B8 48 00 00 00 48 85 C0 41 B9 60 01 00 00")
end
if not rule then return log("off: " .. tostring(rule_why)) end

local live, on, failure = true, false, nil
local function stop(reason)
    if live then
        local removed, remove_why = rule:remove()
        live = false
        if not removed then reason = reason .. "; removal failed: " .. tostring(remove_why) end
    end
    on = false
    failure = "off: " .. reason
end

local bound, key_why = pcall(bsx.hotkey, "ctrl+alt+numpad6", function()
    if not live then return end
    local ok, enable_why = rule:enable(not on)
    if not ok then return stop("cannot change rule: " .. tostring(enable_why)) end
    on = not on
end)
if not bound then
    stop("hotkey unavailable: " .. tostring(key_why))
    return log(failure)
end

-- One status line per ten seconds, even if the key is pressed rapidly.
-- A failure between reports removes the hook immediately and reports why at
-- the next tick; no game-thread callback runs Lua or logs.
local function report()
    if failure then return log(failure) end
    local hits, hits_why = rule:hits()
    if hits == nil then
        stop("hit count unavailable: " .. tostring(hits_why))
        return log(failure)
    end
    local queued, timer_why = pcall(bsx.after, 11000, report)
    if not queued then
        stop("status timer unavailable: " .. tostring(timer_why))
        return log(failure)
    end
    log((on and "on" or "paused") .. "; matching returns=" .. hits)
end
local queued, timer_why = pcall(bsx.after, 11000, report)
if not queued then
    stop("status timer unavailable: " .. tostring(timer_why))
    return log(failure)
end
log("ready: paused; ctrl+alt+numpad6 toggles; status at least 10 seconds apart")
