-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Native-tier example (needs Native approval).
-- It affects every caller of the shared site.

local function log(text) bsx.log("infinite_items_exact: " .. text) end
local mode = config.int("InfiniteItemsExact", "Mode", 0)
if mode < 0 or mode > 2 then return log("off: Mode must be 0, 1 or 2") end

-- A mode-1 old quantity must be >= 2. Mode 2 also accepts INT64_MIN; using
-- a decimal string keeps the full signed 64-bit value exact in Lua.
local function threshold(value)
    if value == 2 then return "-9223372036854775808" end
    return 2
end
local names = { [0] = "off", [1] = "above one", [2] = "all" }

-- The rule runs BEFORE the store. CDAL's mid hook displaces both the store
-- and the following three-byte mov. When the unsigned decrease and the
-- mode's old-value test hold, reproduce that mov and resume after it.
-- Jumping only four bytes would land inside the hook's patched bytes.
-- `expect` covers exactly those two instructions; the store instruction after
-- them varies across builds.
local rule, why = cdal.rule("ItemValue::AdjustAmountStore", {
    expect = "48 89 53 10 4C 89 D8",
    enabled = false,
    when = {
        { "rdx:u", "<", "[rbx+0x10].u64" },
        { "[rbx+0x10].i64", ">=", threshold(mode) },
    },
    set = { { "rax", "set", "r11" } },
    jump = 7,
})
if not rule then return log("off: " .. tostring(why)) end

local failed, changed, last_hits = false, false, 0
local function fail(reason)
    failed = true
    local removed, remove_reason = rule:remove()
    if not removed then log("removal failed: " .. tostring(remove_reason)) end
    log("off: " .. tostring(reason))
end

local function use_mode(next_mode)
    if failed then return end
    -- Pause first so a mode change cannot briefly use the old threshold.
    local ok, reason = rule:enable(false)
    if not ok then return fail(reason) end
    if next_mode ~= 0 then
        ok, reason = rule:when(2, threshold(next_mode))
        if not ok then return fail(reason) end
        ok, reason = rule:enable(true)
        if not ok then return fail(reason) end
    end
    mode = next_mode
    changed = true
end

local ok, key_error = pcall(bsx.hotkey, "ctrl+alt+f6", function()
    use_mode((mode + 1) % 3)
end)
if not ok then return fail("hotkey: " .. tostring(key_error)) end
use_mode(mode)
if failed then return end
log("ready: mode " .. mode .. " (" .. names[mode] .. "); Ctrl+Alt+F6 cycles modes")
changed = false

local function report()
    if failed then return end
    local hits, reason = rule:hits()
    if hits == nil then return fail(reason) end
    if changed or hits ~= last_hits then
        log("mode " .. mode .. " (" .. names[mode] .. "); skipped stores so far: " .. tostring(hits))
        changed, last_hits = false, hits
    end
    local scheduled, err = pcall(bsx.after, 10000, report)
    if not scheduled then return fail("hit report stopped: " .. tostring(err)) end
end
local scheduled, err = pcall(bsx.after, 10000, report)
if not scheduled then return fail("hit report unavailable: " .. tostring(err)) end
