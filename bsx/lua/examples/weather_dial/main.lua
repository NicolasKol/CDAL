-- Opt-in offline preview. Raw climate reads are not final rendered intensities.
local factors, step = {1, 0.5, 0}, 0
local function log(text) bsx.log("weather_dial: " .. text) end
local ok, why = pcall(bsx.on, "key", function(e)
    -- Exact Ctrl+Shift+F5 (modifier mask Ctrl=1 + Shift=4). Ignore repeats.
    if e.reset or not e.down or e["repeat"] or e.virtual_key ~= 0x74 or e.modifiers ~= 5 then return end
    if not game.weather.scale_precipitation then
        log("read-only; changes approval required")
        return
    end
    local next_step = step % #factors + 1
    local factor = factors[next_step]
    local applied, reason = game.weather.scale_precipitation(factor, factor)
    if not applied then log("refused: " .. tostring(reason)); return end
    step = next_step
    log("policy factor " .. (factor * 100) .. "% (visible result unconfirmed)")
    local raw, read_reason = game.weather()
    if raw then log("raw rain_base=" .. raw.rain_base .. " snow_base=" .. raw.snow_base)
    else log("raw weather unavailable: " .. tostring(read_reason)) end
end)
if not ok then log("KEY unavailable: " .. tostring(why))
else log("Ctrl+Shift+F5 cycles 100% / 50% / 0%; enable [Policies] precipitation=1 and approve this folder") end
-- The host resets the policy even on errors, removal and reload; no Lua cleanup
-- callback is needed and no game resource is written.
