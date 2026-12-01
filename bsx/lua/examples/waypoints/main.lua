-- Read-only game observations. Writes only this script's data/last-waypoint.txt.
-- Direction is signed XYZ in game world units.
local path = "last-waypoint.txt"
local last
local function finite(value)
    return type(value) == "number" and value == value and math.abs(value) < math.huge
end
local function restore()
    local ok, text = pcall(bsx.fs.read, path)
    if not ok then return end
    if type(text) ~= "string" or #text > 512 then return end
    local fields, start = {}, 1
    for i = 1, 5 do
        local finish = string.find(text, "\n", start, true)
        if not finish then return end
        fields[i] = string.sub(text, start, finish - 1)
        start = finish + 1
    end
    if start ~= #text + 1 or #fields[1] == 0 or #fields[1] > 96 then return end
    local stamp, x, y, z = tonumber(fields[2]), tonumber(fields[3]), tonumber(fields[4]), tonumber(fields[5])
    if not finite(stamp) or stamp < 0 or stamp ~= math.floor(stamp) or
       not finite(x) or not finite(y) or not finite(z) then return end
    last = {name = fields[1], timestamp = stamp, x = x, y = y, z = z}
end
restore()

local function save()
    local p, why = game.player_position()
    if not p then return bsx.log("waypoints: save unavailable (" .. why .. ")") end
    local stamp = os.time()
    local name = "Waypoint " .. string.format("%.0f", stamp)
    local text = string.format("%s\n%.0f\n%.17g\n%.17g\n%.17g\n", name, stamp, p.x, p.y, p.z)
    local ok, error_text = pcall(bsx.fs.write, path, text)
    if not ok then return bsx.log("waypoints: save failed (" .. tostring(error_text) .. ")") end
    last = {name = name, timestamp = stamp, x = p.x, y = p.y, z = p.z}
    bsx.log(string.format("waypoints: saved %s at (%.3f, %.3f, %.3f)", name, p.x, p.y, p.z))
end
local function locate()
    if not last then return bsx.log("waypoints: no saved waypoint; press Ctrl+F11") end
    local p, why = game.player_position()
    if not p then return bsx.log("waypoints: distance unavailable (" .. why .. ")") end
    local dx, dy, dz = last.x - p.x, last.y - p.y, last.z - p.z
    local distance = math.sqrt(dx*dx + dy*dy + dz*dz)
    if not finite(distance) then return bsx.log("waypoints: saved coordinates are out of range") end
    local divisor = distance > 0 and distance or 1
    bsx.log(string.format("waypoints: %s timestamp=%.0f distance=%.3f game units; direction XYZ=(%.3f, %.3f, %.3f)",
        last.name, last.timestamp, distance, dx/divisor, dy/divisor, dz/divisor))
end
for _, key in ipairs({{"ctrl+f11", save}, {"ctrl+shift+f11", locate}}) do
    local ok, why = pcall(bsx.hotkey, key[1], key[2])
    if not ok then bsx.log("waypoints: " .. key[1] .. " unavailable (" .. tostring(why) .. ")") end
end
