-- FastLoad-Inspired Load-Time Profiler & History CSV Logger (Safe tier, Lua API 7+)
local CSV_FILE = "load_history.csv"
local startup_time = os.clock()
local first_world_done = false

local cfg = {
    show_toast = config.bool("Profiler", "LoadToast", true),
    save_csv = config.bool("Profiler", "SaveCSV", true)
}

local function save_cfg()
    config.set("Profiler", "LoadToast", cfg.show_toast)
    config.set("Profiler", "SaveCSV", cfg.save_csv)
    config.save()
end

local pending = nil -- { kind, start_t, stage, prev_stage, save_key }
local records = {}  -- { kind, sec, ram_mb, stage, follow_save }

local function split_plain_fields(line, sep)
    local out = {}
    local start = 1
    while true do
        local p = string.find(line, sep, start, true)
        if not p then
            out[#out + 1] = string.sub(line, start)
            break
        end
        out[#out + 1] = string.sub(line, start, p - 1)
        start = p + #sep
    end
    return out
end

local function parse_csv_history()
    if not (bsx.fs and bsx.fs.exists and bsx.fs.exists(CSV_FILE)) then return end
    local ok, raw = pcall(bsx.fs.read, CSV_FILE)
    if not ok or type(raw) ~= "string" then return end
    local pos = 1
    local raw_len = #raw
    while pos <= raw_len do
        local nl = string.find(raw, "\n", pos, true)
        local line = nl and string.sub(raw, pos, nl - 1) or string.sub(raw, pos)
        pos = nl and (nl + 1) or (raw_len + 1)
        if #line > 0 and string.sub(line, -1) == "\r" then
            line = string.sub(line, 1, -2)
        end
        if #line > 0 and string.sub(line, 1, 5) ~= "kind," then
            local cols = split_plain_fields(line, ",")
            local k, sec_s, ram_s, stg_s, fs_s = cols[1], cols[2], cols[3], cols[4], cols[5]
            local sec = tonumber(sec_s)
            if k and #k > 0 and sec and sec > 0 then
                records[#records + 1] = {
                    kind = k,
                    sec = sec,
                    ram_mb = tonumber(ram_s) or 0,
                    stage = tonumber(stg_s) or 0,
                    follow_save = (fs_s == "1" or fs_s == "true")
                }
            end
        end
    end
    while #records > 40 do table.remove(records, 1) end
end

local function write_csv_history()
    if not cfg.save_csv or not (bsx.fs and bsx.fs.write) then return end
    local lines = { "kind,seconds,ram_mb,stage,follows_save" }
    for i = 1, #records do
        local r = records[i]
        lines[#lines + 1] = string.format("%s,%.2f,%.0f,%d,%s",
            r.kind, r.sec, r.ram_mb or 0, r.stage or 0, r.follow_save and "1" or "0")
    end
    pcall(bsx.fs.write, CSV_FILE, table.concat(lines, "\n") .. "\n")
end

parse_csv_history()

local ok_p, panel = pcall(bsx.ui.panel, "Load-Time Profiler")
if not ok_p then panel = nil end
if panel and panel.set_theme then
    pcall(panel.set_theme, panel, {
        accent = "#38BDF8",
        header = "#0F1E2E",
        child_bg = "#0E141B",
        border = "#1E3A5F"
    })
end

local w_stats = panel and panel:text("No loads recorded yet.") or nil
local w_last = panel and panel:text("Last Load: --") or nil
local w_recent = {}

local function compute_summary()
    if #records == 0 then
        return "No loads recorded yet (waiting for startup or travel load)."
    end
    local sum, best, worst = 0.0, 999999.0, 0.0
    for i = 1, #records do
        local s = records[i].sec
        sum = sum + s
        if s < best then best = s end
        if s > worst then worst = s end
    end
    return string.format("Loads: %d | Avg: %.2fs | Best: %.2fs | Worst: %.2fs", #records, sum / #records, best, worst)
end

local function refresh_ui()
    if not panel then return end
    panel:set_text(w_stats, compute_summary())
    local last = records[#records]
    if last then
        panel:set_text(w_last, string.format("Last: %s in %.2fs (RAM %.0f MB, stage %d)",
            last.kind, last.sec, last.ram_mb or 0, last.stage or 0))
    else
        panel:set_text(w_last, "Last Load: --")
    end
    for idx = 1, #w_recent do
        local r = records[#records - idx + 1]
        if r then
            panel:set_text(w_recent[idx], string.format("#%d %-8s  %6.2fs  |  %.0f MB RAM",
                #records - idx + 1, r.kind, r.sec, r.ram_mb or 0))
        else
            panel:set_text(w_recent[idx], string.format("#%d --", idx))
        end
    end
end

if panel then
    panel:separator()
    panel:checkbox("Show Load-Time Toast on World Ready", cfg.show_toast, function(v) cfg.show_toast = v; save_cfg() end)
    panel:same_line()
    panel:checkbox("Save data/load_history.csv", cfg.save_csv, function(v) cfg.save_csv = v; save_cfg() end)
    panel:section("Recent Loads (Newest First)", true)
    for i = 1, 6 do
        w_recent[i] = panel:text(string.format("#%d --", i))
    end
    panel:end_section()
    panel:button("Copy Benchmark Report", function()
        local out = { "BSX Load-Time Profiler Report", compute_summary(), "" }
        for i = #records, math.max(1, #records - 14), -1 do
            local r = records[i]
            out[#out + 1] = string.format("- #%d [%s] %.2fs (RAM: %.0f MB, stage %d)", i, r.kind, r.sec, r.ram_mb or 0, r.stage or 0)
        end
        local ok = bsx.system.copy_text(table.concat(out, "\n"))
        bsx.ui.toast(ok and "Load benchmark copied!" or "Clipboard busy", { level = ok and "ok" or "warn" })
    end)
    panel:same_line()
    panel:button("Clear History", function()
        records = {}
        write_csv_history()
        refresh_ui()
        bsx.ui.toast("Cleared load history", { level = "info" })
    end)
    refresh_ui()
end

bsx.on("load_request", function(e)
    pending = {
        kind = "Travel",
        start_t = os.clock(),
        stage = tonumber(e.requested_stage) or 0,
        prev_stage = tonumber(e.previous_stage) or 0,
        save_key = nil
    }
end)

bsx.on("save_loaded", function(e)
    if not pending then
        pending = {
            kind = first_world_done and "SaveLoad" or "Startup",
            start_t = first_world_done and os.clock() or startup_time,
            stage = 0,
            prev_stage = 0,
            save_key = e.key
        }
    else
        pending.kind = first_world_done and "SaveLoad" or "Startup"
        pending.save_key = e.key
    end
end)

bsx.on("world_ready", function(e)
    local now = os.clock()
    local kind, elapsed
    if pending then
        kind = pending.kind
        elapsed = math.max(0.05, now - pending.start_t)
    elseif not first_world_done then
        kind = "Startup"
        elapsed = math.max(0.05, now - startup_time)
    else
        return
    end
    first_world_done = true
    local mem = bsx.memory and bsx.memory.info and bsx.memory.info() or nil
    local ram_mb = mem and mem.working_set_mb or 0
    local entry = {
        kind = kind,
        sec = elapsed,
        ram_mb = ram_mb,
        stage = (pending and pending.stage and pending.stage > 0) and pending.stage or (tonumber(e.requested_stage) or 0),
        follow_save = e.follows_save == true
    }
    pending = nil
    records[#records + 1] = entry
    while #records > 40 do table.remove(records, 1) end
    write_csv_history()
    refresh_ui()
    if cfg.show_toast and bsx.ui and bsx.ui.toast then
        bsx.ui.toast(string.format("%s load finished in %.2fs (RAM %.0f MB)", kind, elapsed, ram_mb), { level = "ok", duration_ms = 3200 })
    end
end)

bsx.on("title_screen", function()
    pending = nil
    startup_time = os.clock()
end)
