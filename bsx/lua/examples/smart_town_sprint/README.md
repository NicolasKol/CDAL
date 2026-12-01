# Smart Town Sprint

A BSX Lua 5 example created with CDAL Studio's **Visual Flow Builder** (`flow.json` -> `main.lua` + `script.json`):

- Checks **MCM Checkbox** (`Enable town movement boost`), `in_town == true`, and `in_battle == false` using API 5 `game.player_state()`.
- Automatically applies `game.hooks.add('on_move_speed', { mult = 1.40 })` while exploring safely in town and removes it cleanly when combat begins or leaving town.

See [BSX Lua Examples](../../EXAMPLES.md#example-scripts).
