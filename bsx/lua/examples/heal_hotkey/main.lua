-- Refusal probe only: no heal, native call, game read or completion claim.
-- Stat 0 and 5000 are the retained helper's legacy inputs, not a key/scale proof.
local function log(text) bsx.log("heal_hotkey: " .. text) end
local ok, why = pcall(bsx.on, "key", function(e)
    -- KEY callbacks run from the Lua FRAME queue. Observe Ctrl+F8; do not consume it.
    if e.reset or not e.down or e["repeat"] or e.virtual_key ~= 0x77 or e.modifiers ~= 1 then return end
    if not game.stats.add then
        log("read-only; changes approval required")
        return
    end
    local queued, reason = game.stats.add(0, 5000)
    if queued then
        log("queued; application not confirmed")
    else
        log("refused: " .. tostring(reason))
    end
end)
if not ok then log("KEY unavailable: " .. tostring(why))
else log("Ctrl+F8 refusal probe ready; this example does not heal") end
