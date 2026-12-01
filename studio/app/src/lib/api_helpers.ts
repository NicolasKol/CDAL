import {
  BSX_API_CATALOG,
  type BsxApiEntry,
  type BsxClassField,
} from "./bsx_api_catalog";

export type ApiGroupId =
  | "all"
  | "events"
  | "core"
  | "player"
  | "world"
  | "ui"
  | "hooks"
  | "native";

export interface ApiGroupMeta {
  id: ApiGroupId;
  label: string;
}

export const API_GROUPS: ApiGroupMeta[] = [
  { id: "all", label: "All" },
  { id: "events", label: "Events" },
  { id: "core", label: "Core & IO" },
  { id: "player", label: "Player & Combat" },
  { id: "world", label: "World & Systems" },
  { id: "ui", label: "UI, Audio & Draw" },
  { id: "hooks", label: "Hooks & Tweaks" },
  { id: "native", label: "Native" },
];

const CATEGORY_TO_GROUP: Record<string, Exclude<ApiGroupId, "all" | "events">> = {
  bsx: "core",
  "bsx.fs": "core",
  json: "core",
  "bsx.save": "core",
  "bsx.bus": "core",
  "bsx.mods": "core",
  "bsx.memory": "core",
  "bsx.system": "core",
  handle: "core",
  config: "core",
  global: "core",

  game: "player",
  "game.combat": "player",
  "game.stats": "player",
  "game.equipment": "player",
  "game.inventory": "player",
  "game.actors": "player",
  "game.movement": "player",
  "game.appearance": "player",
  "game.skills": "player",
  "game.buffs": "player",
  "game.input": "player",

  "game.world": "world",
  "game.camera": "world",
  "game.weather": "world",
  "game.vfx": "world",
  vfx_handle: "world",
  "game.render": "world",
  "game.factions": "world",
  "game.quests": "world",
  "game.fishing": "world",
  "game.pets": "world",
  "game.mounts": "world",
  "game.minigames": "world",
  "game.interaction": "world",
  "game.recipes": "world",
  "game.items": "world",
  "game.categories": "world",
  "game.characters": "world",
  "game.stores": "world",
  "game.craft_tools": "world",

  "bsx.ui": "ui",
  "bsx.ui.panel": "ui",
  "bsx.draw": "ui",
  "bsx.audio": "ui",
  "game.audio": "ui",
  "bsx.tween": "ui",
  "game.ui": "ui",

  "game.tweaks": "hooks",
  "game.hooks": "hooks",
  game_hook: "hooks",
  "game.gameplay": "hooks",
  "game.request": "hooks",

  cdal: "native",
  rule: "native",
  pack: "native",
  mem: "native",
};

const CATEGORY_PRIORITY = [
  "bsx",
  "game",
  "bsx.ui",
  "bsx.ui.panel",
  "bsx.draw",
  "bsx.audio",
  "game.audio",
  "bsx.tween",
  "game.gameplay",
  "game.combat",
  "game.world",
  "game.vfx",
  "vfx_handle",
  "game.stats",
  "game.inventory",
  "game.equipment",
  "game.actors",
  "game.camera",
  "game.render",
  "game.weather",
  "game.appearance",
  "game.skills",
  "game.buffs",
  "game.quests",
  "game.recipes",
  "game.items",
  "game.categories",
  "game.characters",
  "game.stores",
  "game.craft_tools",
  "game.factions",
  "game.fishing",
  "game.pets",
  "game.mounts",
  "game.minigames",
  "game.interaction",
  "game.movement",
  "game.input",
  "game.ui",
  "game.tweaks",
  "game.hooks",
  "game_hook",
  "game.request",
  "bsx.bus",
  "bsx.mods",
  "bsx.memory",
  "bsx.system",
  "bsx.fs",
  "json",
  "bsx.save",
  "handle",
  "config",
  "cdal",
  "pack",
  "mem",
  "rule",
];

const PRIORITY_INDEX = new Map(CATEGORY_PRIORITY.map((c, i) => [c, i]));
const TIER_RANK: Record<BsxApiEntry["tier"], number> = {
  safe: 0,
  changes: 1,
  native: 2,
};

export function groupForCategory(cat: string): Exclude<ApiGroupId, "all" | "events"> {
  return CATEGORY_TO_GROUP[cat] ?? "core";
}

export function categoriesForGroup(group: ApiGroupId): string[] {
  if (group === "events") return [];
  if (group === "all") return BSX_API_CATALOG.categories;
  return BSX_API_CATALOG.categories.filter((c) => groupForCategory(c) === group);
}

const FN_INDEX = new Map(BSX_API_CATALOG.functions.map((f, i) => [f, i]));

export function compareApiEntries(a: BsxApiEntry, b: BsxApiEntry): number {
  const ta = TIER_RANK[a.tier] ?? 9;
  const tb = TIER_RANK[b.tier] ?? 9;
  if (ta !== tb) return ta - tb;
  const ca = PRIORITY_INDEX.get(a.category) ?? 999;
  const cb = PRIORITY_INDEX.get(b.category) ?? 999;
  if (ca !== cb) return ca - cb;
  return (FN_INDEX.get(a) ?? 0) - (FN_INDEX.get(b) ?? 0);
}

export interface ResolvedTypeInfo {
  name: string;
  kind: "class" | "alias";
  doc: string;
  aliasDef?: string;
  fields: BsxClassField[];
}

export function collectClassFields(
  className: string,
  seen: Set<string> = new Set(),
): BsxClassField[] {
  if (!className || seen.has(className)) return [];
  const cls = BSX_API_CATALOG.classes[className];
  if (!cls) return [];
  seen.add(className);
  const inherited = cls.base ? collectClassFields(cls.base, seen) : [];
  return [...inherited, ...cls.fields];
}

export function resolveTypeNames(typeExpr: string): string[] {
  if (!typeExpr) return [];
  const tokens = typeExpr.match(/[A-Za-z_][A-Za-z0-9_]*/g) ?? [];
  const out: string[] = [];
  for (const tok of tokens) {
    if (out.includes(tok)) continue;
    if (BSX_API_CATALOG.classes[tok] || BSX_API_CATALOG.aliases?.[tok]) {
      out.push(tok);
    }
  }
  return out;
}

export function collectTypeInfos(typeExprs: string[]): ResolvedTypeInfo[] {
  const seen = new Set<string>();
  const out: ResolvedTypeInfo[] = [];
  for (const expr of typeExprs) {
    for (const name of resolveTypeNames(expr)) {
      if (seen.has(name)) continue;
      seen.add(name);
      const cls = BSX_API_CATALOG.classes[name];
      if (cls) {
        out.push({
          name,
          kind: "class",
          doc: cls.doc,
          fields: collectClassFields(name),
        });
        continue;
      }
      const aliasDef = BSX_API_CATALOG.aliases?.[name];
      if (aliasDef) {
        out.push({
          name,
          kind: "alias",
          doc: "",
          aliasDef,
          fields: [],
        });
      }
    }
  }
  return out;
}

export function collectFunctionTypes(fn: BsxApiEntry): ResolvedTypeInfo[] {
  return collectTypeInfos([
    ...fn.returns.map((r) => r.type),
    ...fn.params.map((p) => p.type),
  ]);
}

const FIELD_SEARCH_CACHE = new WeakMap<BsxApiEntry, string>();

export function functionFieldSearchBlob(fn: BsxApiEntry): string {
  const cached = FIELD_SEARCH_CACHE.get(fn);
  if (cached !== undefined) return cached;
  const parts: string[] = [];
  for (const r of fn.returns) {
    if (r.name) parts.push(r.name);
  }
  for (const p of fn.params) {
    if (p.name) parts.push(p.name);
    if (p.doc) parts.push(p.doc);
  }
  for (const info of collectFunctionTypes(fn)) {
    parts.push(info.name);
    if (info.aliasDef) parts.push(info.aliasDef);
    for (const f of info.fields) {
      parts.push(f.name, f.doc);
    }
  }
  for (const u of fn.requires?.uses ?? []) parts.push(u);
  for (const i of fn.requires?.ini ?? []) parts.push(i);
  const blob = parts.join(" ").toLowerCase();
  FIELD_SEARCH_CACHE.set(fn, blob);
  return blob;
}

const CURATED_EXAMPLES: Record<string, string> = {
  "bsx.on": 'bsx.on("world_ready", function(e)\n  bsx.log("Entered world: gen=" .. e.generation)\nend)',
  "bsx.hotkey": 'bsx.hotkey("ctrl+f6", function()\n  bsx.ui.toast("Hotkey pressed!", { level = "ok" })\nend)',
  "bsx.after": 'bsx.after(1500, function()\n  bsx.log("Delayed action ran after 1.5s")\nend)',
  "bsx.ui.panel": 'local panel = bsx.ui.panel("My Mod")\npanel:checkbox("Active", true, function(on)\n  bsx.log("Active=" .. tostring(on))\nend)',
  "bsx.ui.hud": 'local hud = bsx.ui.hud("Status HUD", { pinned = true, alpha = 0.65, x = 24, y = 24 })\nlocal lbl = hud:text("Ready")',
  "bsx.ui.mcm": 'local mcm = bsx.ui.mcm("My Settings", {\n  { type = "checkbox", section = "Main", key = "Enabled", label = "Enable", default = true },\n})',
  "bsx.ui.toast": 'bsx.ui.toast("Settings saved", { level = "ok", duration_ms = 2500 })',
  "bsx.draw.text": 'bsx.on("frame", function()\n  bsx.draw.clear()\n  bsx.draw.text(40, 40, "Overlay HUD", "#FFFFFFFF", 1.2)\nend)',
  "bsx.draw.world_label": 'local sx, sy = game.camera.world_to_screen(x, y, z)\nif sx then bsx.draw.world_label(x, y + 2, z, "Target", "#FFD54FFF") end',
  "bsx.draw.image": 'bsx.draw.image("icon.png", 32, 32, 64, 64)',
  "bsx.audio.play": 'local voice, err = bsx.audio.play("chime.wav", { volume = 0.8 })',
  "bsx.tween.to": 'bsx.tween.to(0, 1, 0.5, { ease = "out_quad", on_update = function(v) end })',
  "game.player_state": 'local st, err = game.player_state()\nif st and st.in_town then bsx.log("In town: " .. (st.character_name or "")) end',
  "game.player_position": 'local pos, err = game.player_position()\nif pos then bsx.log(string.format("%.1f, %.1f, %.1f", pos.x, pos.y, pos.z)) end',
  "game.stats.read": 'local st, err = game.stats.read(game.player(), 0)\nif st then bsx.log("HP=" .. st.current .. "/" .. st.max) end',
  "game.stats.add": 'local ok, err = game.stats.add(0, 250)\nif not ok then bsx.log("Refused: " .. tostring(err)) end',
  "game.items.find": 'local rows = game.items.find("potion", 10)\nfor _, it in ipairs(rows or {}) do bsx.log(it.row .. ": " .. it.name) end',
  "game.recipes.find": 'local rows = game.recipes.find("", 10)\nfor _, r in ipairs(rows or {}) do bsx.log(r.row .. ": " .. (r.name or "")) end',
  "game.combat.set_attack_speed_scale": 'local ok, err = game.combat.set_attack_speed_scale(1.25)\nif not ok then bsx.log("Combat tweak skipped: " .. tostring(err)) end',
  "game.combat.hitstop": 'local ok, err = game.combat.hitstop(80, 0.08)',
  "game.audio.post": 'local pid, err = game.audio.post("Play_UI_Confirm")\nif not pid then bsx.log("Audio skipped: " .. tostring(err)) end',
  "game.vfx.spawn": 'local vfx, err = game.vfx.spawn({ path = "effect/weapon/fire_blade_aura.level.effect", attach_actor = game.player(), socket = "Weapon_R" })',
  "game.ui.state": 'local ui = game.ui.state()\nif ui and ui.world_map_open then bsx.log("World map open") end',
  "game.render.set_resolution_scale": 'local ok, err = game.render.set_resolution_scale(0.85)',
  "bsx.memory.info": 'local m = bsx.memory.info()\nbsx.log(string.format("Working set: %.1f MB", m.working_set_mb or 0))',
  "bsx.system.info": 'local s = bsx.system.info()\nbsx.log(s.cpu_brand .. " (" .. tostring(s.ram_gb) .. " GB)")',
  "game.tweaks.set_item": 'local ok, err = game.tweaks.set_item(1, { max_stack = 999 })',
  "game.tweaks.set_recipe": 'local ok, err = game.tweaks.set_recipe(1, { material_count_scale = 0.5 })',
  "game.hooks.add": 'local h, err = game.hooks.add("on_damage", { priority = 10, mult = 1.5 })\nif h then bsx.log("Hook active") end',
  "game.world.teleport": 'local ok, err = game.world.teleport(x, y, z)\nif not ok then bsx.log("Teleport skipped: " .. tostring(err)) end',
  "cdal.rule": 'local r = cdal.rule({ hook = "Player::Move", set = { { "xmm0", "mul", 1.25 } } })',
};

function sampleArg(name: string, type: string): string {
  const clean = name.replace(/\?$/, "");
  if (clean === "callback" || type.startsWith("fun(")) return "function() end";
  if (clean === "opts" || type.includes("Options") || type.includes("Tweak")) return "{}";
  if (clean === "color" || type.includes("Color")) return '"#FFFFFFFF"';
  if (clean === "query") return '""';
  if (clean === "limit") return "20";
  if (clean === "cursor") return "0";
  if (clean === "row" || clean === "ordinal") return "1";
  if (clean === "actor") return "game.player()";
  if (type === "boolean" || clean === "enabled" || clean === "blocked") return "true";
  if (type === "number" || type === "integer") {
    if (clean.includes("scale") || clean.includes("mult")) return "1.5";
    if (clean.includes("ms")) return "1000";
    if (clean.includes("sec")) return "0.5";
    return "1";
  }
  if (type.startsWith("string") || type === "CdalIdName") {
    return `"${clean}"`;
  }
  return clean;
}

export function buildUsageExample(fn: BsxApiEntry): string {
  const curated = CURATED_EXAMPLES[fn.name];
  if (curated) return curated;

  const args = fn.params
    .filter((p) => !p.name.endsWith("?"))
    .map((p) => sampleArg(p.name, p.type))
    .join(", ");

  const call = fn.name.startsWith(":")
    ? `panel${fn.name}(${args})`
    : `${fn.name}(${args})`;

  if (!fn.returns.length) return call;
  const r0 = fn.returns[0];
  const r1 = fn.returns[1];
  const v0 = r0.name || (r0.type.startsWith("boolean") ? "ok" : "val");
  if (r1 && r1.type.startsWith("string") && (!r1.name || r1.name === "err" || r1.name === "reason")) {
    return `local ${v0}, err = ${call}\nif not ${v0} then bsx.log(tostring(err)) end`;
  }
  if (fn.returns.length >= 2) {
    const names = fn.returns.map((r, i) => r.name || `v${i + 1}`).join(", ");
    return `local ${names} = ${call}`;
  }
  return `local ${v0} = ${call}`;
}
