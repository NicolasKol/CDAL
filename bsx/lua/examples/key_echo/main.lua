-- Copy this folder to BSX/scripts/key_echo to find Windows virtual key codes in BSX/bsx.log.
-- The modifier mask is Ctrl=1, Alt=2, Shift=4, Win=8. It is not text input. With [BSX] Gamepad=1
-- controller buttons are logged too, with their controller number.

local listening = true
local function on_key(e)
    if not listening then return end
    if e.virtual_key == 0 then
        -- This marker means focus or queue state was reset, not a key press.
        bsx.log("key echo: reset marker")
    elseif e.down and not e["repeat"] and not e.reset then
        if e.gamepad then
            bsx.log("key echo: controller " .. e.scan_code .. " button, virtual key " .. e.virtual_key)
        else
            bsx.log("key echo: virtual key " .. e.virtual_key .. ", modifiers " .. e.modifiers)
        end
    end
end

-- Return nil and the reason when key events are unavailable, rather than switching off.
local function listen()
    local ok, why = pcall(bsx.on, "key", on_key)
    if not ok then return nil, why end
    return true
end

local started, why = listen()
if not started then
    bsx.log("key echo: key events unavailable (" .. tostring(why) .. ")")
else
    bsx.log("key echo: listening for 30 seconds")
    bsx.after(30000, function()
        -- Lua has no per-callback unsubscribe; ignore further keys until stop or reload.
        listening = false
        bsx.log("key echo: finished")
    end)
end
