# Weapon Enchants & VFX Studio (`spellcraft_enchants`)

> **Experimental Test:** This mod and the underlying `game.vfx` v2 native `.effect` pipeline are an **Experimental Test**. Core pieces (equipped `MeshSet` part discovery, `part:@MainWeapon` aliases, 3D socket gizmo helpers, and weapon enchant layers) work in early tests, while multiple behaviors (including alignment on certain weapon/sheathed transforms, effect state/cleanup edge cases, and live parameter/FX behavior across weapons) do **not** work as intended yet. Treat it as a promising work-in-progress preview, not a finished showcase mod.

Multi-layer weapon VFX enchantments (`Lightning` default plus custom `.effect` layers), 3D blade socket gizmo, on-hit/on-kill procs, and spawn-time effect overrides (`lua_api: 8`).

## Requirements

- CDAL `0.8.0` and BSX / BSX Lua `0.4.0`
- `[Lua] ServerCommands=1`
- Script `changes` approval (via `Approve BSX scripts.cmd` or BSX Overlay `[Approve Changes & Reload]`)
- `[Overlay] Enabled=1` to open the **Weapon Enchants** panel (`F10`)
