# Photo Studio

Lua API 4 screenshot and framing studio powered by verified BSX camera, DOF, raycast, and time/weather helpers.

## What It Provides

- **Photo Studio** overlay panel:
  - **Free Cam** (`game.camera.set_free_cam`) with customizable hotkey (`F8` by default, WASD + E/Space up + Q/Ctrl/C down, Shift fast, Alt fine slow) and **Cam Speed** slider (`1..200`).
  - **Time Freeze / Slow-Mo**: `Freeze 0x` (`game.world.set_game_speed(0.05)` fallback or time scale pause), `Slow-Mo`, and `1.0x`. Notice `game.world.set_game_speed` supports `0.05..5.0` and `game.world.set_time_scale` supports `0.1..3.0`.
  - **Framing**: **FOV** (`30..140` deg) and **Roll** (`-180..180` deg) sliders, **TP Player to Cam**, **TP to Crosshair** (`game.world.raycast`), and **Reset View**.
  - **Camera Bookmarks** (3 slots): saves camera coordinates, FOV, roll, and DOF configuration to `data/bookmarks.json` and restores them cleanly (moving Free Cam directly to saved coordinates).
- **Photo Studio: DOF & Lighting** overlay panel:
  - Live Depth of Field override (`game.camera.set_dof`) with **Focus Distance**, **Focal Length**, **Aperture**, and **Bokeh Size** sliders + Portrait / Landscape / Native DOF presets.
  - Quick **Time** and **Weather** presets (`game.world.set_time`, `game.world.set_weather`, `game.world.reset_weather`).

## Requirements

- `[Lua] ServerCommands=1` in `BSX.Lua.dll.ini` and script **Changes** approval.
- `[Lua] SnapshotProvider=1` for player coordinates.
- [BSX Overlay](../../../overlay/README.md) (`Enabled=1`) to interact with the UI panels (`F10` to toggle overlay).
