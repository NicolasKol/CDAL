-- Wardrobe Presets: save and restore player appearance presets as JSON via BSX Lua API 6.

local state = {
  auto_town = bsx.config.bool('WardrobePresets', 'AutoTown', false),
  status = 'Ready',
  summary = 'Dyes/Visuals: waiting for world_ready',
}

local function json_slot_file(slot_id)
  return 'preset_' .. slot_id .. '.json'
end

local function legacy_slot_file(slot_id)
  return 'preset_' .. slot_id .. '.txt'
end

local function count_table(t)
  local n = 0
  if type(t) ~= 'table' then return 0 end
  for _ in pairs(t) do n = n + 1 end
  return n
end

local function encode_preset(preset, dyes, visuals)
  local parts_str = {}
  if type(preset and preset.parts) == 'table' then
    for k, mode in pairs(preset.parts) do
      parts_str[tostring(k)] = tonumber(mode) or 0
    end
  end
  return bsx.json.encode({
    version = 2,
    parts = parts_str,
    customization = type(preset and preset.customization) == 'table' and preset.customization or nil,
    dye_slots = type(dyes) == 'table' and #dyes or 0,
    visual_slots = type(visuals) == 'table' and #visuals or 0,
    equipped_dyes = type(dyes) == 'table' and dyes or {},
    visual_items = type(visuals) == 'table' and visuals or {},
  }, { pretty = true })
end

local function deserialize_legacy(raw)
  local parts = {}
  local count = 0
  for line in string.gmatch(raw or '', '[^\r\n]+') do
    local k, v = string.match(line, '^(%d+)=(-?%d+)$')
    if k and v then
      parts[tonumber(k)] = tonumber(v)
      count = count + 1
    end
  end
  if count == 0 then return nil end
  return { parts = parts }, 0, 0
end

local function load_preset_slot(slot_id)
  local jfile = json_slot_file(slot_id)
  if bsx.fs.exists(jfile) then
    local ok_r, raw = pcall(bsx.fs.read, jfile)
    if ok_r and type(raw) == 'string' then
      local doc = bsx.json.decode(raw)
      if type(doc) == 'table' then
        local parts = {}
        if type(doc.parts) == 'table' then
          for k, v in pairs(doc.parts) do
            local nk = tonumber(k)
            if nk and type(v) == 'number' then
              parts[nk] = v
            end
          end
        end
        return { parts = parts, customization = doc.customization }, tonumber(doc.dye_slots) or 0, tonumber(doc.visual_slots) or 0
      end
    end
  end
  local lfile = legacy_slot_file(slot_id)
  if bsx.fs.exists(lfile) then
    local ok_r, raw = pcall(bsx.fs.read, lfile)
    if ok_r and type(raw) == 'string' then
      return deserialize_legacy(raw)
    end
  end
  return nil
end

local panel = bsx.ui.panel('Wardrobe Presets')
local status_lbl = panel and panel:text('Status: Ready')
local summary_lbl = panel and panel:text('Dyes/Visuals: waiting for world_ready')

local function set_status(msg)
  state.status = msg
  if panel and status_lbl then
    panel:set_text(status_lbl, 'Status: ' .. msg)
  end
end

local function refresh_appearance_summary()
  local ok_d, dyes = pcall(game.appearance.equipped_dyes)
  local ok_v, visuals = pcall(game.appearance.visual_items)
  local d_cnt = (ok_d and type(dyes) == 'table') and #dyes or -1
  local v_cnt = (ok_v and type(visuals) == 'table') and #visuals or -1
  local parts = {}
  parts[#parts + 1] = d_cnt >= 0 and ('Dyes=' .. d_cnt) or 'Dyes=n/a'
  parts[#parts + 1] = v_cnt >= 0 and ('VisualSlots=' .. v_cnt) or 'VisualSlots=n/a'
  state.summary = table.concat(parts, ' | ')
  if panel and summary_lbl then
    panel:set_text(summary_lbl, state.summary)
  end
  return dyes, visuals
end

local function save_slot(slot_id, label)
  local preset, err = game.appearance.export_preset()
  if not preset then
    set_status('Export unavailable: ' .. tostring(err))
    return
  end
  local dyes, visuals = refresh_appearance_summary()
  local encoded, jerr = encode_preset(preset, dyes, visuals)
  if not encoded then
    set_status('Encode failed: ' .. tostring(jerr))
    return
  end
  local ok, werr = pcall(bsx.fs.write, json_slot_file(slot_id), encoded)
  if ok then
    set_status(string.format('Saved %s (%d parts, %d dye slots, %d visuals)',
      label, count_table(preset.parts), type(dyes) == 'table' and #dyes or 0, type(visuals) == 'table' and #visuals or 0))
    bsx.ui.toast('Saved ' .. label, { title = 'Wardrobe Presets' })
  else
    set_status('Save failed: ' .. tostring(werr))
  end
end

local function apply_slot(slot_id, label)
  local preset, d_cnt, v_cnt = load_preset_slot(slot_id)
  if not preset then
    set_status(label .. ' not saved yet')
    return
  end
  local ok, err = game.appearance.apply_preset(preset)
  if ok then
    set_status(string.format('Applied %s (%d parts; saved dyes=%d visuals=%d)',
      label, count_table(preset.parts), d_cnt or 0, v_cnt or 0))
  else
    set_status('Apply failed: ' .. tostring(err))
  end
end

if panel then
  for _, slot in ipairs({
    { id = '1', name = 'Slot 1 (Town)' },
    { id = '2', name = 'Slot 2 (Combat)' },
    { id = '3', name = 'Slot 3 (Stealth)' },
  }) do
    panel:button('Save ' .. slot.name, function() save_slot(slot.id, slot.name) end)
    panel:same_line()
    panel:button('Apply ' .. slot.name, function() apply_slot(slot.id, slot.name) end)
  end
  panel:separator()
  panel:checkbox('Auto-apply Slot 1 on entering town', state.auto_town, function(v)
    state.auto_town = (v == true)
    bsx.config.set('WardrobePresets', 'AutoTown', state.auto_town)
    bsx.config.save()
  end)
  panel:button('Refresh Dyes & Visuals', function() refresh_appearance_summary() end)
  panel:same_line()
  panel:button('Reset Native Appearance', function()
    local ok, err = game.appearance.clear_part_overrides()
    set_status(ok and 'Cleared part overrides' or ('Clear failed: ' .. tostring(err)))
  end)
end

pcall(bsx.on, 'zone_changed', function(e)
  if state.auto_town and e and e.in_town and not e.prev_in_town then
    apply_slot('1', 'Slot 1 (Town)')
  end
end)

bsx.on('world_ready', function()
  refresh_appearance_summary()
  bsx.log('WARDROBE_PRESETS_READY ' .. state.summary)
end)
