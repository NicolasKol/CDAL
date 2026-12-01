# Appearance Studio

Lua API 4 controlled-player part visibility studio, equipped visual gear inspector, and customization observer.

## What It Provides

- **Equipped Visual Gear**: lists currently equipped items via `game.equipment_snapshot()` with localized display names (`game.item_display_name`).
- **Part Visibility Overrides**: lists observed `Appearance::EvaluatePartVisibility` keys restricted strictly to the controlled player (`game.appearance.parts()`), showing each part's resolved `IndexedStringA` name, native value, and active script override, with **Hide (0)**, **Show (1)**, **Native (-1)**, and **Clear All Overrides** controls.
- **Visibility Presets**: saves and loads active override sets to `data/preset_1.json` .. `data/preset_3.json`.
- **Customization Observer**: displays mesh part and decoration changes observed via `CharacterCustomizationController::SetMeshPart` / `SetDecoration` (`game.appearance.customization()`).

## Requirements

- `[Lua] ServerCommands=1` in `BSX.Lua.dll.ini` and script **Changes** approval.
- `[Lua] SnapshotProvider=1` for equipped item snapshot reads.
- [BSX Overlay](../../../overlay/README.md) (`Enabled=1`) to interact with the UI panel (`F10` to toggle overlay).
