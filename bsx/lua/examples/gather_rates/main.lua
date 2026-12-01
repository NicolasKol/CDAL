-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Gather catch rates: more bugs and fish per catch, like Desert Tooling's catch factors.
-- Native tier: requires player approval. Affects every catch reaching this site.
--
-- At this place the game has just put the catch quantity (1) in R8D, and RAX is
-- the caught creature's class object. One rule per class multiplies R8D.
local SITE = "LootCatch::QuantityReady"
-- lea rdx,[rbp+0x1D0]; lea rcx,[rbp+0xB0]: the same on all seven checked builds.
local EXPECT = "48 8D 95 D0 01 00 00 48 8D 8D B0 00 00 00"
local CLASS = "[rax+0x5a].u8"  -- the class byte Desert Tooling reads

local function log(message) bsx.log("gather rates: " .. message) end

local bugs = config.int("Catch", "Bugs", 1)
local fish = config.int("Catch", "Fish", 1)
local hotkey = config.string("Catch", "Hotkey", "ctrl+shift+f4")
if bugs < 1 or bugs > 100 or fish < 1 or fish > 100 then
    return log("off: Bugs and Fish must be whole numbers from 1 to 100")
end

local CLASSES = { {0x80, bugs}, {0x23, fish}, {0x83, fish} }  -- bug, fish, fish
local rules = {}

local function remove_all()
    for _, rule in ipairs(rules) do rule:remove() end
    rules = {}
end

local function install()
    for _, entry in ipairs(CLASSES) do
        local rule, why = cdal.rule(SITE, {
            expect = EXPECT,
            when = { {CLASS, "==", entry[1]} },
            set  = { {"r8d", "mul", entry[2]} },
        })
        if not rule then
            remove_all()  -- all three or none
            log("off: " .. tostring(why))
            return false
        end
        rules[#rules + 1] = rule
    end
    log("on (bugs x" .. bugs .. ", fish x" .. fish .. "); " .. hotkey .. " toggles")
    return true
end

local function toggle()
    if #rules == 0 then return install() end
    local on = not rules[1]:active()
    for _, rule in ipairs(rules) do rule:enable(on) end
    log(on and "on" or "off")
end

if config.bool("Catch", "Enabled", true) then
    if not install() then return end
else
    log("off; " .. hotkey .. " turns it on")
end
local ok, why = pcall(bsx.hotkey, hotkey, toggle)
if not ok then log("no toggle key: " .. tostring(why)) end

-- hits() counts catches that matched a class: proof in game that the rule is reached.
local function report()
    local total = 0
    for _, rule in ipairs(rules) do total = total + rule:hits() end
    if #rules > 0 then log("catches changed so far: " .. total) end
    bsx.after(60000, report)
end
bsx.after(10000, report)
