# Combat Overhaul Kit

Flagship BSX Lua API 8 example (`"lua_api": 8`, `"changes": true`, `"uses": ["combat", "player", "snapshots", "server_commands", "world", "ui"]`) bundling interactive combat overhaul controls into one [BSX Overlay](../../../overlay/README.md) panel (`F10`):

- **Tempo, Hitstop & Speed**: live `game.combat.set_attack_speed_scale`, `set_action_speed_scale`, `set_move_speed_scale`, and throttled `game.combat.hitstop` on `bsx.on("attack_hit", ...)` when hitting enemies.
- **Damage, Stagger & Life Steal**: `set_damage_dealt_scale`, `set_damage_taken_scale`, `set_knockback_scale`, `set_life_steal`, and `set_groggy_scale`.
- **Regen**: `game.gameplay.set_hp_regen_scale`, `set_stamina_regen_scale`, and `set_mp_regen_scale` (movement/no-fall toggles live in [God Mode & Sandbox](../../cookbook/godmode_sandbox/README.md) to avoid mod overlap).
- **Reactive Telemetry**: counters for `attack_hit`, `kill` (with optional Wwise `KillAudioEvent` in `settings.ini` when `game.audio.available().has_post`), `just_action` (perfect guard / dodge), `groggy_changed`, `buff_applied`, and `buff_removed`, plus `game.stats.find_by_name("AttackSpeedRate")`.
- Debounced `settings.ini` persistence, God Mode (`damage_taken == 0.0`) coexistence guard, and clean auto-revert in `on_unload()`.

See [BSX Lua Examples](../../EXAMPLES.md#example-scripts).
