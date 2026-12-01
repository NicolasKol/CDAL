-- No changes permission. The queue contains copied text, never game pointers.
local lines, next_line
local function flush()
    if not lines then return end
    bsx.log(lines[next_line])
    next_line = next_line + 1
    if next_line > #lines then lines = nil else bsx.after(250, flush) end
end
bsx.hotkey("ctrl+shift+f9", function()
    if lines then return end
    local items, why = game.inventory.list(50)
    if not items then bsx.log("inventory_dump: " .. tostring(why)); return end
    lines, next_line = {}, 1
    for i, item in ipairs(items) do
        lines[i] = "inventory_dump: bucket=" .. item.bucket .. " index=" .. item.index
            .. " row=" .. item.row .. " count=" .. item.count
            .. " instance=" .. (item.instance_id or "unassigned")
            .. ((i == #items and items.truncated) and " (truncated at 50)" or "")
    end
    if #lines == 0 then lines[1] = "inventory_dump: empty" end
    flush()
end)
