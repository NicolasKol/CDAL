-- Helper module loaded via require('helpers.format').

local M = {}

function M.sanitize_hex(hex, fallback)
  if type(hex) == 'string' and (hex:match('^#%x%x%x%x%x%x$') or hex:match('^#%x%x%x%x%x%x%x%x$')) then
    return string.upper(hex)
  end
  return fallback or '#64E6FFFF'
end

function M.summarize_files(files)
  if type(files) ~= 'table' or #files == 0 then
    return '(none)'
  end
  local names = {}
  for i = 1, math.min(#files, 6) do
    names[#names + 1] = tostring(files[i])
  end
  if #files > 6 then
    names[#names + 1] = string.format('(+%d more)', #files - 6)
  end
  return table.concat(names, ', ')
end

function M.format_banner(cfg)
  local title = (type(cfg) == 'table' and type(cfg.title) == 'string' and cfg.title ~= '') and cfg.title or 'Multi-File Kit'
  local scale = (type(cfg) == 'table' and tonumber(cfg.scale)) or 1.0
  return string.format('%s (scale %.2fx)', title, scale)
end

return M
