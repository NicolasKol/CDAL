# World Controller (Lua API 4)

Overlay control panel for time of day, **Freeze Time**, world speed (`World Speed` slider + `0.5x`/`1.0x`/`1.5x`), volumetric-cloud weather presets (`Clear`, `Partly Cloudy`, `Overcast`, `Dense Fog`, `Light Rain`, `Storm`, `Snow`, `Blizzard`) plus collapsible **Weather Fine-Tuning** sliders (cloud cover, fog/haze, rain, snow, wind speed, cloud speed, sun brightness, dust), per-save teleport waypoints, **TP to Map Pin**, **TP to Crosshair**, **Up +10m**, **Map Zoom Scale**, and safe **Quick Menu** access using `game.world.*`, `game.ui.open_panel`, `bsx.ui`, `bsx.save`, and `bsx.bus`.

## Requirements

- Approve this script in the **Changes** tier (`"changes": true`)
- In `BSX/plugins/BSX.Lua.dll.ini`:
  - `[Lua] ServerCommands=1` to allow `game.world.set_time`, `set_time_scale`, `set_weather`, `reset_weather`, and `teleport`
  - `[Lua] SnapshotProvider=1` for `game.player_position()` yaw and live `WeatherController` readouts
- In `BSX/bsx.ini`:
  - `[BSX] CoSave=1` (optional) to save waypoint slots per save slot
- In `BSX/plugins/BSX.Overlay.dll.ini`:
  - `[Overlay] Enabled=1` for `BSX.Overlay.dll`
