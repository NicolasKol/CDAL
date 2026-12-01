-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Infinite items: using, selling or dropping an item does not lower its amount,
-- like Infinite Items' modes. Native tier: requires player approval.
--
-- At this place the game subtracts R9 (how many to remove) from RDX (the old
-- amount). Setting R9 to 0 keeps the old amount. It applies to every item
-- decrease the game makes this way, for every character and container.
local SITE = "ItemValue::SubtractAmountChecked"
local EXPECT = "4C 29 CA EB"  -- sub rdx,r9; jmp

local function log(message) bsx.log("infinite_items: " .. message) end

local mode = config.int("InfiniteItems", "Mode", 1)
local hotkey = config.string("InfiniteItems", "Hotkey", "ctrl+f2")
if mode < 0 or mode > 2 then return log("off: Mode must be 0, 1 or 2") end
local NAMES = { [0] = "off", "keep amounts above one", "never lose any" }

-- Mode 1 changes only amounts above one; mode 2 every amount of at least one.
local function threshold(m) return m == 1 and 1 or 0 end

local rule, why = cdal.rule(SITE, {
    expect = EXPECT,
    when = { {"rdx", ">", threshold(mode)} },
    set  = { {"r9", "set", 0} },
})
if not rule then return log("off: " .. tostring(why)) end
rule:enable(mode ~= 0)
log("mode " .. mode .. " (" .. NAMES[mode] .. "); " .. hotkey .. " cycles modes")

local ok, err = pcall(bsx.hotkey, hotkey, function()
    mode = (mode + 1) % 3
    if mode ~= 0 then rule:when(1, threshold(mode)) end
    rule:enable(mode ~= 0)
    log("mode " .. mode .. " (" .. NAMES[mode] .. ")")
end)
if not ok then log("no mode key: " .. tostring(err)) end

-- hits() counts item decreases the rule kept: proof in game that it is reached.
local function report()
    log("decreases kept so far: " .. rule:hits())
    bsx.after(60000, report)
end
bsx.after(10000, report)
