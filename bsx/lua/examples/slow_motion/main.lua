-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Slow Motion: a hotkey slows the whole world down.
-- Native tier: requires player approval.
--
-- Each frame the game timer stores its first speed curve's result (XMM0) into
-- the timer. The rule caps that value at Scale, as Crimson Sandevistan does
-- with easing off. The player slows down too; the mod's compensation, ramps,
-- sounds and effects are not included.
local function log(message) bsx.log("slow_motion: " .. message) end

local scale = config.float("SlowMotion", "Scale", 0.4)
if not (scale >= 0.05 and scale < 1) then return log("off: Scale must be 0.05 to below 1") end

local rule, why = cdal.rule("FrameTimer::PrimaryScaleStore", {
    expect = "C5 FA 11 83 ?? 0C 00 00 C5 F8 28 D6",  -- vmovss [rbx+0CE0/0CF8],xmm0
    enabled = config.bool("SlowMotion", "Enabled", false),
    set = { {"xmm0.f32", "min", scale} },
})
if not rule then return log("off: " .. tostring(why)) end

local chord = config.string("SlowMotion", "Hotkey", "ctrl+numpad0")
local ok, key_why = pcall(bsx.hotkey, chord, function()
    rule:enable(not rule:active())
    log(rule:active() and "slow motion" or ("normal speed (" .. rule:hits() .. " slowed frames so far)"))
end)
log("ready: speed " .. scale .. "; " .. (ok and chord .. " switches it" or "no toggle key: " .. tostring(key_why)))
