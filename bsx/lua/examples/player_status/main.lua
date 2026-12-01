-- Lua API 2 example: finds the controlled character and its components once a save has loaded.
-- Copy this folder to BSX/scripts/player_status. Everything here only reads; nothing changes the game.
-- Every ID the game helpers walk is listed in script.json, so a game build that lacks one shows
-- "off: needs X" in the status list instead of failing later.

local function report(when)
    local actor, why = game.player()
    if not actor then return bsx.log(when .. ": no player (" .. why .. ")") end
    local equipment, why_equipment = game.equipment(actor)
    local stats, why_stats = game.stats(actor)
    bsx.log(string.format("%s: player 0x%X, equipment %s, stats %s", when, actor,
        equipment and string.format("0x%X", equipment) or why_equipment,
        stats and string.format("0x%X", stats) or why_stats))
end

report("at start")

-- save_loaded is a completion event: it fires once the world is ready after a save load.
local ok, why = pcall(bsx.on, "save_loaded", function() report("after the save loaded") end)
if not ok then
    -- Without it, look once a second until a player exists.
    bsx.log("no save_loaded event on this build (" .. tostring(why) .. "), checking every second")
    local function poll()
        if game.player() then report("player found") else bsx.after(1000, poll) end
    end
    bsx.after(1000, poll)
end
