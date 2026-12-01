# World Inspector (Lua API 4)

Read-only BSX Overlay inspector panel built with Lua API 4 (`bsx.ui`, paginated **Target Actor** selection with `< Prev` / `Next >`, `Alive only`, `Hide Objects`, `character_name`, `SnapshotProvider`, `bsx.save`, and `bsx.bus`).

## Requirements

- In `BSX/plugins/BSX.Lua.dll.ini`:
  - `[Lua] SnapshotProvider=1` for `game.actors()`, `game.player_state()`, `game.position()`, and live `WeatherController` fields
- In `BSX/bsx.ini`:
  - `[BSX] CoSave=1` (optional) to remember the sort mode, filter, `Alive only`, and auto-refresh toggle per save slot
- In `BSX/plugins/BSX.Overlay.dll.ini`:
  - `[Overlay] Enabled=1` for `BSX.Overlay.dll` to view and interact with the panel
