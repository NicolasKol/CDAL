-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Menu Pause: menus that only slow the game down pause it instead.
-- Native tier: requires player approval.
--
-- The game asks the open menus for a time scale. Where it returns the answer,
-- XMM0 holds the scale and RBP the menu's descriptor. When both say Speed,
-- the rule returns 0 instead. Other speeds, and no menu at all, stay as they are.
local function log(message) bsx.log("menu_pause: " .. message) end

local speed = config.float("MenuPause", "Speed", 0.3)
if not (speed > 0.001 and speed < 0.99) then return log("off: Speed must be between 0.001 and 0.99") end
local near = 0.00005  -- float rounding
local offset, offset_why = cdal.value("UiControlDescriptor::RequestedTimeScale")  -- 0x23C on 2976, 0x24C later
if not offset then return log("off: " .. tostring(offset_why)) end
local descriptor = string.format("[rbp+0x%X].f32", offset)

local rule, why = cdal.rule("UiControlManager::MenuTimeScaleResult", {
    expect = "48 8B 5C 24 40 48 8B 6C 24 48",  -- mov rbx,[rsp+40]; mov rbp,[rsp+48]
    enabled = config.bool("MenuPause", "Enabled", true),
    when = { {"xmm0.f32", ">=", speed - near}, {"xmm0.f32", "<=", speed + near},
             {descriptor, ">=", speed - near}, {descriptor, "<=", speed + near} },
    set = { {"xmm0.f32", "set", 0} },
})
if not rule then return log("off: " .. tostring(why)) end

local chord = config.string("MenuPause", "Hotkey", "ctrl+numpad5")
local ok, key_why = pcall(bsx.hotkey, chord, function()
    rule:enable(not rule:active())
    log((rule:active() and "on" or "off") .. " (" .. rule:hits() .. " menu speeds changed so far)")
end)
log((rule:active() and "on" or "off") .. ": menus at speed " .. speed .. " pause the game; "
    .. (ok and chord .. " toggles" or "no toggle key: " .. tostring(key_why)))
