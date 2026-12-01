-- Instant Interact: hold-to-interact prompts finish at once (or after a fixed time).
-- Native tier: requires player approval.
--
-- The game picks a hold time and stores it into the prompt button at two places.
-- Just before each store, the time is the low float of XMM0, so one rule per
-- place replaces it. Every button that reaches these two places is affected.
local SITES = {
    "KeyGuideButton::InteractionHoldStore",  -- when a prompt is set up
    "InteractionUi::RefreshHoldStore",       -- when the prompt list refreshes
}
-- vmovss [rbx+disp32],xmm0; the button offset is 0x1D8 on 2976 and 0x1C8 later.
local STORE = "C5 FA 11 83 ?? 01 00 00"

local function log(message) bsx.log("instant_interact: " .. message) end

local seconds = config.float("InstantInteract", "Duration", 0.0)
if not (seconds >= 0 and seconds <= 3.4e38) then
    return log("off: Duration must be 0 or more")
end

local rules = {}
local function remove_all()
    for _, rule in ipairs(rules) do rule:remove() end
    rules = {}
end

local function install()
    for _, site in ipairs(SITES) do
        local rule, why = cdal.rule(site, {
            expect = STORE,
            set = { {"xmm0.f32", "set", seconds} },
        })
        if not rule then
            remove_all()  -- both places or neither
            log("off: " .. site .. ": " .. tostring(why))
            return false
        end
        rules[#rules + 1] = rule
    end
    log("on: hold time " .. seconds .. " s; Ctrl+Shift+F3 toggles")
    return true
end

local function set_enabled(on)
    for _, rule in ipairs(rules) do rule:enable(on) end
    log(on and "on" or "off (prompts already shown keep their time until refreshed)")
end

if config.bool("InstantInteract", "Enabled", true) then
    if not install() then return end
else
    log("off; Ctrl+Shift+F3 turns it on")
end

-- pcall: without the hotkey service the rules still work, just without a toggle.
local ok, why = pcall(bsx.hotkey, "ctrl+shift+f3", function()
    if #rules == 0 then install()
    else set_enabled(not rules[1]:active()) end
end)
if not ok then log("no toggle key: " .. tostring(why)) end

-- hits() counts how often the game ran each rule: proof in game that it is reached.
local function report()
    if #rules == 2 then
        log("hits: setup=" .. rules[1]:hits() .. ", refresh=" .. rules[2]:hits())
    end
    bsx.after(60000, report)
end
bsx.after(10000, report)
