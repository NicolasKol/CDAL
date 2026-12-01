# Combat Meter, Floating Combat Text & Enemy Nameplates (`dps_meter`)

Safe-tier DPS meter, 3D floating combat text, and customizable actor nameplates rendered through `BSX.Overlay` (`lua_api: 8`).

## Features

- **3-Panel Overlay & Pinned HUD:** Compact pinned DPS meter HUD plus tabbed **Combat Text & Nameplates** and **Nameplate Colors & Themes** panels (`Clean Modern`, `Minimal Sleek`, `Crimson Tactical`, `RPG Classic`, `Arcane Frost`, `High Contrast`).
- **Combat / Aggro Default Filtering:** Defaults to **Combat / Aggro Only**, excludes non-combat props/chests and passive wildlife with whole-word matching, caches faction agreements, prioritizes engaged attackers (`e.attacker_key`), and filters engine-internal buff tags (`BuffLevel`, `Difficulty`, `Average`, etc.).
- **Persistent Manual Nameplate Exclusions (`Exclusions` tab):** Saves `[Nameplates] ExcludeNames` in `settings.ini` (pre-seeded with `Shadow Harpy`). Supports manual add/remove, **Exclude Current Target**, and a searchable **Nearby Actors** picker.
- **UI Suppression & Overlap Guard:** Automatically hides when World Map, menus, or cutscenes are open (`game.ui.state()`), and prevents `Above Bar` titles from overlapping `Above Right` HP text.

## Requirements

- CDAL `0.8.0` and BSX / BSX Lua `0.4.0`
- `[Overlay] Enabled=1` (`F10` opens settings panels)
- `[Lua] SnapshotProvider=1` (enabled by default in BSX)
