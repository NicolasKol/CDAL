-- Custom Teleport Bookmarks & Shareable Waypoints (Changes tier, Lua API 7+)
local FILE = "bookmarks.json"
local p = bsx.ui.panel("Waypoints & Bookmarks")
p:set_theme({ accent = "#D7263D", child_bg = "#141318" })

local bookmarks = {}
if bsx.fs.exists(FILE) then
    local ok, parsed = pcall(bsx.json.decode, bsx.fs.read(FILE))
    if ok and type(parsed) == "table" then bookmarks = parsed end
end

local new_name, filter_q, sel = "My Spot", "", 1
local shown_indices, list_id = {}, nil

local function save_all() bsx.fs.write(FILE, bsx.json.encode(bookmarks)) end

local function refresh_list()
    local items, q = {}, filter_q:lower()
    shown_indices = {}
    for i, bm in ipairs(bookmarks) do
        local lbl = string.format("%s (%.0f, %.0f, %.0f)", bm.name, bm.x, bm.y, bm.z)
        if q == "" or lbl:lower():find(q, 1, true) then
            items[#items + 1] = lbl
            shown_indices[#shown_indices + 1] = i
        end
    end
    if #items == 0 then items[1] = "(no matching bookmarks)" end
    if list_id then p:set_items(list_id, items, math.min(sel, #items)) end
end

p:input_text("New Name", new_name, function(v) new_name = (v ~= "" and v or "Bookmark") end)
p:same_line()
p:button("Save Here", function()
    local pos, err = game.player_position()
    if not pos then bsx.ui.toast(tostring(err), { level = "warn" }); return end
    bookmarks[#bookmarks + 1] = { name = new_name, x = pos.x, y = pos.y, z = pos.z, yaw = pos.yaw_deg or 0 }
    save_all()
    refresh_list()
    bsx.ui.toast("Saved bookmark: " .. new_name, { level = "ok" })
end)

p:input_text("Search", filter_q, function(v) filter_q = v or ""; refresh_list() end, { live = true })
list_id = p:listbox("Saved Spots", { "(no saved bookmarks)" }, { height = 200 }, function(idx) sel = idx end)

p:button("Teleport Selected", function()
    local bm = bookmarks[shown_indices[sel] or 0]
    if not bm then return end
    local ok, err = game.world.teleport(bm.x, bm.y, bm.z, bm.yaw or 0, true)
    bsx.ui.toast(ok and ("Warped to " .. bm.name) or tostring(err), { level = ok and "ok" or "warn" })
end)
p:same_line()
p:button("Copy Share JSON", function()
    local bm = bookmarks[shown_indices[sel] or 0]
    if bm and bsx.system.copy_text(bsx.json.encode(bm)) then
        bsx.ui.toast("Copied waypoint JSON to clipboard!", { level = "ok" })
    end
end)
p:same_line()
p:button("Delete", function()
    local real_idx = shown_indices[sel]
    if not real_idx then return end
    table.remove(bookmarks, real_idx)
    save_all()
    refresh_list()
end)
refresh_list()
