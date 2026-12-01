-- Copy this folder to BSX/scripts/travel_journal. Ctrl+Shift+F2 records a
-- read-only observation in data/journal.txt, which the first entry creates.
-- Keep data/journal.txt when updating the script: it is shared across saves.
local path = "journal.txt"
local configured_note = config.string("TravelJournal", "Note", "")
local note_end = math.min(#configured_note, 48)
local next_byte = string.byte(configured_note, note_end + 1)
if next_byte and next_byte >= 128 and next_byte <= 191 then
    -- Don't cut a UTF-8 character in half at the byte limit.
    while note_end > 0 do
        local byte = string.byte(configured_note, note_end)
        if byte < 128 or byte > 191 then break end
        note_end = note_end - 1
    end
    note_end = math.max(0, note_end - 1)
end
local note = string.sub(configured_note, 1, note_end)
local safe_note = {}
for i = 1, #note do
    local byte = string.byte(note, i)
    safe_note[i] = (byte < 32 or byte == 127 or byte == 124) and " " or string.sub(note, i, i)
end
note = table.concat(safe_note)

local function finite(n)
    return type(n) == "number" and n == n and math.abs(n) < math.huge
end

-- os.date is not in the sandbox. Convert Unix seconds to a readable UTC date.
local function utc_date(timestamp)
    if timestamp < 0 or timestamp > 253402300799 or timestamp ~= math.floor(timestamp) then
        return nil, "real time is outside 1970..9999"
    end
    local days = math.floor(timestamp / 86400)
    local seconds = timestamp - days * 86400
    local year = 1970
    local function leap(y) return y % 4 == 0 and (y % 100 ~= 0 or y % 400 == 0) end
    while true do
        local length = leap(year) and 366 or 365
        if days < length then break end
        days, year = days - length, year + 1
    end
    local months = {31, leap(year) and 29 or 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}
    local month = 1
    while days >= months[month] do days, month = days - months[month], month + 1 end
    local hour = math.floor(seconds / 3600)
    local minute = math.floor((seconds % 3600) / 60)
    return string.format("%04d-%02d-%02dT%02d:%02d:%02dZ", year, month, days + 1, hour, minute, seconds % 60)
end

-- string.find accepts at most 4096 input bytes in the safe sandbox. Read in
-- chunks, and refuse malformed/oversized files instead of overwriting them.
local function read_lines()
    local ok, text = pcall(bsx.fs.read, path)
    if not ok then
        -- No journal yet: the first entry creates it.
        if string.find(tostring(text), "cannot open file", 1, true) then return {} end
        return nil, tostring(text)
    end
    local lines, partial = {}, ""
    for offset = 1, #text, 4096 do
        local chunk = string.sub(text, offset, offset + 4095)
        local start = 1
        while true do
            local finish = string.find(chunk, "\n", start, true)
            if not finish then
                partial = partial .. string.sub(chunk, start)
                break
            end
            local line = partial .. string.sub(chunk, start, finish - 1)
            if #line > 1024 or #lines == 2048 then return nil, "journal has too many or oversized lines" end
            lines[#lines + 1], partial, start = line, "", finish + 1
        end
        if #partial > 1024 then return nil, "journal has an oversized line" end
    end
    if #partial > 0 then return nil, "journal has an incomplete last line" end
    return lines
end

-- The last line holds rounded XYZ, so distance also survives a script reload.
local function previous_position(line)
    if not line or #line > 1024 then return nil end
    local fields, start = {}, 1
    for i = 1, 5 do
        local finish = string.find(line, " | ", start, true)
        if not finish then return nil end
        fields[i] = string.sub(line, start, finish - 1)
        start = finish + 3
    end
    if string.sub(fields[3], 1, 2) ~= "x=" or string.sub(fields[4], 1, 2) ~= "y=" or
       string.sub(fields[5], 1, 2) ~= "z=" then return nil end
    local x, y, z = tonumber(string.sub(fields[3], 3)), tonumber(string.sub(fields[4], 3)), tonumber(string.sub(fields[5], 3))
    if not finite(x) or not finite(y) or not finite(z) then return nil end
    return {x = x, y = y, z = z}
end

local function record()
    local position, position_why = game.player_position()
    if not position then return bsx.log("travel journal: position unavailable (" .. tostring(position_why) .. ")") end
    local time, time_why = game.time()
    if not time then return bsx.log("travel journal: game time unavailable (" .. tostring(time_why) .. ")") end
    local weather, weather_why = game.weather()
    if not weather then return bsx.log("travel journal: weather unavailable (" .. tostring(weather_why) .. ")") end
    local clock_ok, timestamp = pcall(os.time)
    if not clock_ok or not finite(timestamp) then return bsx.log("travel journal: real time unavailable (" .. tostring(timestamp) .. ")") end
    local utc, clock_why = utc_date(timestamp)
    if not utc then return bsx.log("travel journal: real time unavailable (" .. tostring(clock_why) .. ")") end

    local lines, read_why = read_lines()
    if not lines then return bsx.log("travel journal: cannot read journal (" .. tostring(read_why) .. ")") end
    local x, y, z = string.format("%.0f", position.x), string.format("%.0f", position.y), string.format("%.0f", position.z)
    local entry = string.format("utc=%s unix=%.0f | day=%.0f %02d:%02d:%02d | x=%s | y=%s | z=%s | rain=%.9g | snow=%.9g",
        utc, timestamp, time.day, time.hour, time.minute, time.second, x, y, z, weather.rain_base, weather.snow_base)
    if note ~= "" then entry = entry .. " | note=" .. note end
    if #entry > 900 then return bsx.log("travel journal: entry is too long to record") end

    local previous = previous_position(lines[#lines])
    local distance = "first entry or previous position unavailable"
    if previous then
        local dx, dy, dz = tonumber(x) - previous.x, tonumber(y) - previous.y, tonumber(z) - previous.z
        local length = math.sqrt(dx * dx + dy * dy + dz * dz)
        distance = finite(length) and string.format("%.3f game units", length) or "distance out of range"
    end

    -- Keep the newest 499 old lines, and also respect the 64 KiB host limit.
    local first = math.max(1, #lines - 498)
    local bytes = #entry + 1
    for i = first, #lines do bytes = bytes + #lines[i] + 1 end
    while bytes > 65536 and first <= #lines do
        bytes = bytes - #lines[first] - 1
        first = first + 1
    end
    local old = first <= #lines and (table.concat(lines, "\n", first, #lines) .. "\n") or ""
    local ok, write_why = pcall(bsx.fs.write, path, old .. entry .. "\n")
    if not ok then return bsx.log("travel journal: write failed (" .. tostring(write_why) .. ")") end
    bsx.log("travel journal: " .. entry .. " | distance=" .. distance)
end

local ok, why = pcall(bsx.hotkey, "ctrl+shift+f2", record)
if not ok then bsx.log("travel journal: hotkey unavailable (" .. tostring(why) .. ")") end
