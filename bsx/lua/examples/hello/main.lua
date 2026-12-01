-- The smallest BSX Lua script: logs a frame now and then, every save load and a timer.
-- Copy this folder to BSX/scripts/hello. Its log lines go to BSX/bsx.log, prefixed [hello].

-- settings.ini next to this file can change it: [Hello] FrameEvery=600
local every = config.int("Hello", "FrameEvery", 600)

bsx.on("frame", function(e)
    if e.frame == 1 or e.frame % every == 0 then bsx.log("frame " .. e.frame) end
end)

-- A save starts loading. A script that starts after the save already loaded (BSX Lua starts
-- at the first frame, FastLoad can load earlier) still gets it once, with replayed = true.
bsx.on("save_load", function(e)
    bsx.log("save load: key " .. e.key .. ", argument " .. e.argument .. (e.replayed and " (replayed)" or ""))
end)

-- An event BSX can't offer on this game build raises an error. pcall keeps the script running
-- without it; without pcall the script would switch off with the reason in its status.
local ok, why = pcall(bsx.on, "save_loaded", function(e)
    bsx.log("save loaded: generation " .. e.generation)
end)
if not ok then bsx.log("no save_loaded event on this build: " .. tostring(why)) end

bsx.after(5000, function() bsx.log("five seconds after the script started") end)
