# Multi-File Kit

Demonstrates modular BSX Lua 4 scripting:

- Relative module loading via `require('helpers.format')` (`helpers/format.lua`).
- JSON persistence via `bsx.json.encode(..., { pretty = true })` / `bsx.json.decode` inside sandboxed `data/presets/` (`bsx.fs.mkdir`, `bsx.fs.exists`, `bsx.fs.list`, `bsx.fs.write`, `bsx.fs.read`).
- Overlay UI v3 tabs (`begin_tab_bar`, `tab`, `end_tab`, `end_tab_bar`) and RGBA color picker (`panel:color`).
- Foreground Draw v2 scaled text (`bsx.draw.text(x, y, text, color, font_scale)`).

See [BSX Lua Examples](../../EXAMPLES.md#example-scripts).
