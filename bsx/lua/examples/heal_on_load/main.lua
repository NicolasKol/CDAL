-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- A five-HP request after each SAVE_LOADED, only with player approval.
local last_generation
local function stored_hp()
    local actor, why = game.player()
    if not actor then return nil, why end
    local stats
    stats, why = game.stats(actor)
    if not stats then return nil, why end
    local entries_offset = cdal.value('StatusComponent::StatEntries')
    local current_offset = cdal.value('StatEntry::Current')
    if not entries_offset or not current_offset then return nil, 'HP offsets unavailable' end
    local entries
    entries, why = mem.read_ptr(stats + entries_offset)
    if not entries or entries == 0 then return nil, why or 'no stat entries' end
    local low, high = mem.read_u8(entries), mem.read_u8(entries + 1)
    if low ~= 0 or high ~= 0 then return nil, 'first stat entry is not HP key 0' end
    return mem.read_u64(entries + current_offset)
end
local ok, why = pcall(bsx.on, 'save_loaded', function(event)
    if last_generation == event.generation then return end
    last_generation = event.generation
    local before, reason = stored_hp()
    if not before then return bsx.log('heal_on_load: ' .. reason) end
    if type(game.stats) ~= 'table' or not game.stats.add then
        return bsx.log('heal_on_load: read-only; HP before=' .. before .. ' after=' .. before .. ' (x1000)')
    end
    local result
    result, reason = game.stats.add(0, 5000)
    if not result then return bsx.log('heal_on_load: refused: ' .. reason) end
    local after
    after, reason = stored_hp()
    bsx.log('heal_on_load: HP before=' .. before .. ' after=' .. (after or reason) ..
        ' native_result=' .. result .. ' (x1000); requested +5 HP')
end)
if not ok then bsx.log('heal_on_load: SAVE_LOADED unavailable: ' .. tostring(why)) end
