-- Copy to BSX/scripts/gear_report and press Ctrl+Shift+F1 after loading a save.
-- Snapshots are read-only copies. ItemNo is an exact string, not a Lua number.
local busy = false
local function report()
    if busy then return end -- Do not interleave two reports.
    local equipment, why = game.equipment_snapshot()
    if not equipment then return bsx.log("gear report: equipment unavailable (" .. tostring(why) .. ")") end
    busy = true
    bsx.after(0, function()
        -- Read on another frame so a large inventory does not share the first callback.
        local inventory, inventory_why = game.inventory.list(4096)
        local summary
        if not inventory then
            summary = "gear report: inventory unavailable (" .. tostring(inventory_why) .. ")"
        elseif inventory.actor_key ~= equipment.actor_key or inventory.generation ~= equipment.generation then
            summary = "gear report: inventory unavailable (player or save changed between snapshots)"
        else
            local seen, distinct = {}, 0
            for _, item in ipairs(inventory) do
                if not seen[item.row] then seen[item.row], distinct = true, distinct + 1 end
            end
            summary = "gear report: " .. (inventory.truncated and "at least " or "") .. distinct ..
                " distinct inventory rows" .. (inventory.truncated and " (truncated)" or "")
        end

        local count = math.min(#equipment, 18) -- 18 items + optional omission + summary = 20 lines.
        local index = 1
        local function emit()
            if index <= count then
                local item = equipment[index]
                local name, name_why = game.item_name(item.row)
                if not name then name = "row " .. item.row .. " (name unavailable: " .. tostring(name_why) .. ")" end
                bsx.log("gear report: slot=" .. item.slot_tag .. " name=" .. name ..
                    " ItemNo=" .. (item.instance_id or "unassigned"))
            elseif index == count + 1 and #equipment > count then
                bsx.log("gear report: " .. (#equipment - count) .. " more equipped items omitted")
            else
                if #equipment == 0 and index == 1 then
                    bsx.log("gear report: no equipped items")
                    index = index + 1
                    bsx.after(250, emit)
                    return
                end
                bsx.log(summary)
                busy = false
                return
            end
            index = index + 1
            bsx.after(250, emit) -- Stay below the host's ten-logs-per-second quota.
        end
        emit()
    end)
end

local ok, why = pcall(bsx.hotkey, "ctrl+shift+f1", report)
if not ok then bsx.log("gear report: hotkey unavailable (" .. tostring(why) .. ")") end
