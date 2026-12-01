-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Reproduces an older mod's numeric DISPLAY-record fingerprint and edit.
-- It applies to any matching record, not only a proven owned horse, and is
-- not evidence of infinite gameplay stamina. Native approval is full trust.
local function log(message) bsx.log("horse_display_limit: " .. message) end
local speed_only = config.bool("HorseDisplayLimit", "SpeedOnly", false)
local site = "MountDisplay::CurrentComparison"
local status, status_why = cdal.status(site)
if status ~= "resolved" and status ~= "verified" then
    return log("off: " .. site .. ": " .. tostring(status_why or status))
end

-- Supported builds use either R12/RDX (short or long jumps) or R15/RCX.
-- Each form checks the comparison as well as the load, and checks the
-- record/object relationship before applying the limit.
local function install(record, compared, expected)
    local at = "[" .. record .. "+0x"
    local kind, typ = at .. "25].u8", at .. "26].u8"
    local key, maximum = at .. "28].u16", at .. "8].u64"
    local current, field10, field18 = at .. "0].u64", at .. "10].u64", at .. "18].u64"
    return cdal.rule(site, {
        expect = expected, enabled = false, stop_on_failure = true,
        when = {
            {record, "==", "&[r14+0x230]"},
            {kind, "==", 3}, {typ, ">=", 15}, {typ, "<=", speed_only and 15 or 18},
            {maximum, "==", 5000}, {field10, "==", 0}, {field18, "==", 1000},
            {current, "<=", maximum},
        },
        set = {
            {"%0.u64", "set", typ}, {"%0.u64", ">=", 15},
            {"%0.u64", "<=", speed_only and 15 or 18}, {"%0.u64", "add", 32},
            {key, "==", "%0.u64"},              -- key must equal the copied type + 32
            {"%1.u64", "set", maximum}, {"%1.u64", "==", 5000},
            {"%2.u64", "set", current}, {"%2.u64", "<=", "%1.u64"},
            {current, "set", "%1.u64"},         -- a failed write stops here
            {compared, "set", "%1.u64"},        -- only after that write succeeds
        },
    })
end
local forms = {
    {"r12", "rdx", "4D 8B 96 30 02 00 00 49 3B D2 75 09 49 3B 8E 38 02 00 00 74 7B"},
    {"r15", "rcx", "4D 8B 96 30 02 00 00 49 3B CA 75 0D 4D 3B AE 38 02 00 00 0F 84 80 00 00 00"},
    {"r12", "rdx", "4D 8B 96 30 02 00 00 49 3B D2 75 0D 49 3B 8E 38 02 00 00 0F 84 80 00 00 00"},
}
local rule, why
for _, form in ipairs(forms) do
    rule, why = install(form[1], form[2], form[3])
    if rule or not string.find(tostring(why), "differ from `expect`", 1, true) then break end
end
if not rule then return log("off: " .. tostring(why)) end

local on, alive, changed, last_hits, failure = false, true, false, 0, nil
local function stop(reason)
    if not alive then return end
    alive = false
    local removed, remove_why = rule:remove()
    if not removed then reason = reason .. "; removal failed: " .. tostring(remove_why) end
    failure = "off: " .. reason
end
local bound, key_why = pcall(bsx.hotkey, "ctrl+numpad9", function()
    if not alive then return end
    local ok, enable_why = rule:enable(not on)
    if not ok then return stop("toggle failed: " .. tostring(enable_why)) end
    on, changed = not on, true
end)
if not bound then
    stop("hotkey unavailable: " .. tostring(key_why))
    return log(failure)
end
-- Entries count even if the computed key check or guarded write fails.
local function report()
    if failure then return log(failure) end
    local hits, hits_why = rule:hits()
    if hits == nil then
        stop("hit count unavailable: " .. tostring(hits_why))
        return log(failure)
    end
    local queued, timer_why = pcall(bsx.after, 10000, report)
    if not queued then
        stop("timer unavailable: " .. tostring(timer_why))
        return log(failure)
    end
    if changed or hits ~= last_hits then
        log((on and "on" or "paused") .. "; matching display entries=" .. tostring(hits))
        last_hits, changed = hits, false
    end
end
local queued, timer_why = pcall(bsx.after, 10000, report)
if not queued then
    stop("timer unavailable: " .. tostring(timer_why))
    return log(failure)
end
log("ready: paused; Ctrl+Numpad9 toggles a display-only record edit")
