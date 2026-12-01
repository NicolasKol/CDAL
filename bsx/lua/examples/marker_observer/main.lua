-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Observes changed map markers. It does not teleport or write game memory.
-- Requires Native approval. Samples are informational.
local function log(message) bsx.log("marker_observer: " .. message) end

local interval = config.int("MarkerObserver", "ReportSeconds", 10)
if interval < 10 or interval > 600 then return log("off: ReportSeconds must be 10 to 600") end

-- At this ID, RDX points to three float32 marker coordinates. The game's
-- own instruction and the following copy are unchanged. Every source read
-- is guarded by the rule engine. Self-comparisons also reject NaNs.
-- $3 counts started copies and $4 finished ones: a sample read while the
-- two differ is half-written, so the reader below skips it. This holds while
-- one game thread changes markers at a time. Read all three into call-local
-- scratch first: a failed later read must not publish a partial sample.
local rule, why = cdal.rule("Map::SetDestinationMarker_Changed", {
    expect = "48 83 79 28 00 C5 FB 10 02",
    enabled = false,
    stop_on_failure = true,
    when = {
        {"[rdx+0x0].f32", "==", "[rdx+0x0].f32"},
        {"[rdx+0x4].f32", "==", "[rdx+0x4].f32"},
        {"[rdx+0x8].f32", "==", "[rdx+0x8].f32"},
    },
    set = {
        {"%0.f32", "set", "[rdx+0x0].f32"},
        {"%1.f32", "set", "[rdx+0x4].f32"},
        {"%2.f32", "set", "[rdx+0x8].f32"},
        {"$3.u64", "add", 1},
        {"$0.f32", "set", "%0.f32"},
        {"$1.f32", "set", "%1.f32"},
        {"$2.f32", "set", "%2.f32"},
        {"$4.u64", "set", "$3.u64"},
    },
})
if not rule then return log("off: marker rule: " .. tostring(why)) end

local on, alive, last_hits, last_sample = false, true, 0, 0
local function stop_rule(reason)
    if not alive then return end
    alive = false
    local removed, error_text = rule:remove()
    if not removed then log("remove failed: " .. tostring(error_text)) end
    log("off: " .. reason)
end

local chord = config.string("MarkerObserver", "Hotkey", "ctrl+alt+numpad7")
local registered, error_text = pcall(bsx.hotkey, chord, function()
    if not alive then return end
    local changed, reason = rule:enable(not on)
    if not changed then return stop_rule("toggle failed: " .. tostring(reason)) end
    on = not on
    log(on and "sampling changed markers" or "paused")
end)
if not registered then return stop_rule("hotkey unavailable: " .. tostring(error_text)) end

local function finite(value)
    return type(value) == "number" and value == value and math.abs(value) < math.huge
end
-- One consistent X, Y, Z: read "finished", the three values, then "started".
-- Equal counts mean no copy ran in between. Returns nil after three tries,
-- or false and a reason when a cell cannot be read.
local function sample()
    for _ = 1, 3 do
        local done, why = cdal.cell(4, "u64")
        if done == nil then return false, why end
        local x = cdal.cell(0, "f32")
        local y = cdal.cell(1, "f32")
        local z = cdal.cell(2, "f32")
        local started = cdal.cell(3, "u64")
        if x == nil or y == nil or z == nil or started == nil then return false, "read failed" end
        if started == done then return x, y, z, done end
    end
    return nil
end
local function report()
    if not alive then return end
    local hits, reason = rule:hits()
    if hits == nil then return stop_rule("hit count unavailable: " .. tostring(reason)) end
    if on and hits > last_hits then
        local x, y, z, generation = sample()
        if x == false then return stop_rule("cell unavailable: " .. tostring(y)) end
        if x == nil then
            log("sample skipped: the marker was changing; hits=" .. tostring(hits))
        elseif generation == 0 or generation == last_sample then
            log("sample skipped: no new complete copy; hits=" .. tostring(hits))
        elseif finite(x) and finite(y) and finite(z) then
            log(string.format("sample XYZ=(%.3f, %.3f, %.3f); hits=%d", x, y, z, hits))
            last_sample = generation
        else
            log("sample ignored: a coordinate is not finite; hits=" .. tostring(hits))
        end
    end
    last_hits = hits
    local scheduled, schedule_error = pcall(bsx.after, interval * 1000, report)
    if not scheduled then stop_rule("timer unavailable: " .. tostring(schedule_error)) end
end

local scheduled, schedule_error = pcall(bsx.after, interval * 1000, report)
if not scheduled then return stop_rule("timer unavailable: " .. tostring(schedule_error)) end
log("ready: " .. chord .. " starts sampling; no character will move")
