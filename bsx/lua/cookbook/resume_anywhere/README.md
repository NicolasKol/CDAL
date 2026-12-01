# Resume Anywhere (`resume_anywhere`)

Save exact world coordinates (plus optional in-game time and weather) automatically or on demand and warp back on load (`lua_api: 7`).

## Features

- **Dual Storage Fallback:** Writes to `data/last_location.json` and mirrors into per-save `[BSX] CoSave=1` storage (`bsx.save`), falling back to JSON when CoSave is empty or older.
- **Fast-Travel Guard & Terrain/Prop Snap:** Uses `e.follows_save` to distinguish reloads from map fast-travel, preserves saved elevation above terrain heightmaps under boulders/props, probes surfaces with `game.world.raycast_segment`, and runs a post-resume anti-clip nudge.
- **Fade Curtain:** Masks terrain streaming behind a smooth `bsx.draw` + `bsx.tween` transition.

## Requirements

- CDAL `0.8.0` and BSX / BSX Lua `0.4.0`
- `[Lua] ServerCommands=1`
- Script `changes` approval (via `Approve BSX scripts.cmd` or BSX Overlay `[Approve Changes & Reload]`)
- `[Overlay] Enabled=1` (`F10`) and optional `[BSX] CoSave=1`
