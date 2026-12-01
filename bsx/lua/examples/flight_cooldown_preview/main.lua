-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- A configurable global preview, not a Blackstar identity or a full port.
-- The row is sampled during the original call, earlier than the ASI's lookup.
local function log(s) bsx.log("flight_cooldown_preview: " .. s) end
local entry = "MercenaryClan::CheckMemberTimedStatus"
local load = "MercenaryClan::TimedStatusRowMemberLoad"
local row = config.int("FlightCooldownPreview", "RowKey", -1)
local status = config.int("FlightCooldownPreview", "StatusCode", -1)
local seconds = config.int("FlightCooldownPreview", "ReportSeconds", 10)
if row < -1 or row > 65535 or status < -1 or status == 0 or seconds < 10 or seconds > 120 then
    return log("off: RowKey must be -1 or 0..65535, StatusCode -1 or positive, and ReportSeconds 10..120")
end
-- An unset value leaves an impossible u16 match. The hooks still start paused.
local configured = row >= 0 and status > 0
local key_match = configured and row or 65536
local status_match = configured and status or 1

-- CDAL metadata calls do not call the game. A scan alone does not approve the layout.
local ffi = require("ffi")
local ok, why = pcall(function()
    ffi.cdef[[
        int cdal_build_matched(void);
        unsigned int cdal_id_by_name(const char *name);
        int cdal_build_supports(unsigned int id, int require_checked);
    ]]
    local lib = ffi.load("cdal.dll")
    if lib.cdal_build_matched() == 0 then error("no exact game build match") end
    for _, name in ipairs({entry, load}) do
        local id = lib.cdal_id_by_name(name)
        if id == 0 or lib.cdal_build_supports(id, 0) == 0 then error("no stored value for " .. name) end
    end
end)
if not ok then return log("off: CDAL build requirements: " .. tostring(why)) end

-- Each invocation has its own zeroed sample and present flag. The CAS checks
-- the returned status again at the actual write; no sample means no write.
local outer, err = cdal.rule(entry, {
    after = true, context = true, enabled = false, stop_on_failure = true,
    expect = "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57",
    set = {
        {"%1.u64", "==", 1}, {"%0.u64", "==", key_match},
        {"[rax].u32", "cas", 0, status_match}, {"$0.u64", "add", 1},
    },
})
if not outer then return log("off: wrapper: " .. tostring(err)) end

-- Both encodings are checked on real images. Try each with its own `expect`;
-- the host compares original bytes, including when another hook is present.
local function capture(offset, instruction)
    return cdal.rule(load, {
        enabled = false, stop_on_failure = true, expect = instruction,
        when = {{"depth", ">", 0}},
        set = {
            {"%%0.u64", "set", "[rax+0x" .. offset .. "].u16"},
            {"%%1.u64", "set", 1},
        },
    })
end
local inner, first_why = capture("20", "0F B7 50 20 4D 8B C6")
local second_why
if not inner then inner, second_why = capture("24", "0F B7 50 24 4D 8B C6") end
if not inner then
    local removed, problem = outer:remove()
    return log("off: row capture: " .. tostring(first_why) .. "; " .. tostring(second_why)
        .. (removed and "" or "; removal failed: " .. tostring(problem)))
end

local live, on, pending = true, false, nil
local function stop(reason)
    live, on = false, false
    local a, a_why = inner:remove()
    local b, b_why = outer:remove()
    local message = "flight_cooldown_preview: off: " .. tostring(reason)
    if not a then message = message .. "; capture removal failed: " .. tostring(a_why) end
    if not b then message = message .. "; wrapper removal failed: " .. tostring(b_why) end
    error(message, 0) -- the host also cancels the hotkey and queued timer
end
ok, why = pcall(bsx.hotkey, "ctrl+f5", function()
    if not live then return end
    local next_on = not on
    -- Capture without a marked wrapper cannot change anything. Enable it
    -- first; on pause disable the wrapper first and then the capture.
    local first, second = next_on and inner or outer, next_on and outer or inner
    local changed, problem = first:enable(next_on)
    if not changed then return stop("toggle: " .. tostring(problem)) end
    changed, problem = second:enable(next_on)
    if not changed then return stop("toggle: " .. tostring(problem)) end
    on = next_on
    pending = on and "on" or "paused"
end)
if not ok then stop("hotkey: " .. tostring(why)) end

local function report()
    if not live then return end
    local count, problem = cdal.cell(0, "u64")
    if count == nil then return stop("count: " .. tostring(problem)) end
    local hits, hit_problem = inner:hits()
    if hits == nil then return stop("hit count: " .. tostring(hit_problem)) end
    local scheduled, timer_problem = pcall(bsx.after, seconds * 1000, report)
    if not scheduled then return stop("timer: " .. tostring(timer_problem)) end
    log((pending or (on and "on" or "paused")) .. "; row-load hits=" .. tostring(hits)
        .. "; successful clears about " .. tostring(count))
    pending = nil
end
ok, why = pcall(bsx.after, seconds * 1000, report)
if not ok then stop("timer: " .. tostring(why)) end
log("ready: paused; Ctrl+F5 toggles global preview" .. (configured and "" or "; configure RowKey and StatusCode for changes"))
