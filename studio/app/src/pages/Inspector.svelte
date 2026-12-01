<script lang="ts">
  import { onDestroy, onMount } from "svelte";
  import Icon from "../lib/Icon.svelte";
  import {
    api,
    type AsiHookOverlapsReport,
    type DevBridgeInspectOutcome,
    type EventSpyEntry,
    type HookConflictChannel,
    type HookConflictEntry,
    type ItemSearchHit,
    type TableRowHit,
  } from "../lib/api";
  import { store } from "../lib/store.svelte";
  import { t } from "../lib/i18n.svelte";

  type SectionTab = "world" | "items" | "tables" | "events" | "conflicts";
  type BrowserTable = "items" | "characters" | "skills" | "buffs" | "quests" | "stores" | "craft_tools" | "recipes" | "audio" | "audio_observed";
  let section = $state<SectionTab>("world");
  let autoPoll = $state(false);
  let busy = $state(false);
  let inspectData = $state<DevBridgeInspectOutcome | null>(null);
  let overlapsData = $state<AsiHookOverlapsReport | null>(null);

  let itemQuery = $state("");
  let itemLimit = $state(50);
  let itemBusy = $state(false);
  let itemError = $state<string | null>(null);
  let itemHits = $state<ItemSearchHit[]>([]);
  let itemSearched = $state(false);

  let tblKind = $state<BrowserTable>("characters");
  let tblQuery = $state("");
  let tblLimit = $state(25);
  let tblCursor = $state(0);
  let tblNextCursor = $state<number | null>(null);
  let tblBusy = $state(false);
  let tblError = $state<string | null>(null);
  let tblHits = $state<TableRowHit[]>([]);
  let tblSearched = $state(false);

  let spyPaused = $state(false);
  let spyFilter = $state("");
  let spyBusy = $state(false);
  let spyError = $state<string | null>(null);
  let spyEvents = $state<EventSpyEntry[]>([]);
  let spySinceSeq = $state(0);

  let timer: ReturnType<typeof setInterval> | null = null;
  let spyTimer: ReturnType<typeof setInterval> | null = null;

  async function refreshAll() {
    if (busy) return;
    busy = true;
    try {
      const [insp, ov] = await Promise.all([
        api.devBridgeInspect().catch((e): DevBridgeInspectOutcome => ({
          connected: false,
          ok: false,
          build: "",
          world_ready: false,
          snapshot_provider: false,
          server_commands: false,
          actors: [],
          scripts: [],
          error: String(e),
        })),
        store.game
          ? api.asiHookOverlaps(store.game).catch(() => null)
          : Promise.resolve(null),
      ]);
      inspectData = insp;
      if (ov) overlapsData = ov;
    } finally {
      busy = false;
    }
  }

  async function runItemSearch() {
    if (itemBusy) return;
    itemBusy = true;
    itemError = null;
    try {
      const res = await api.devBridgeItemSearch(itemQuery, itemLimit);
      itemSearched = true;
      if (!res.connected || !res.ok) {
        itemError = res.error ?? t("Item search failed");
        itemHits = [];
      } else {
        itemHits = res.items;
      }
    } catch (e) {
      itemError = String(e);
    } finally {
      itemBusy = false;
    }
  }

  async function runTableSearch(cursor = 0) {
    if (tblBusy) return;
    tblBusy = true;
    tblError = null;
    try {
      const res = await api.devBridgeTableSearch(tblKind, tblQuery, tblLimit, cursor);
      tblSearched = true;
      tblCursor = cursor;
      if (!res.connected || !res.ok) {
        tblError = res.error ?? t("Table search failed");
        tblHits = [];
        tblNextCursor = null;
      } else {
        tblHits = res.rows;
        tblNextCursor = res.next_cursor ?? null;
      }
    } catch (e) {
      tblError = String(e);
    } finally {
      tblBusy = false;
    }
  }

  function summarizeTableRow(h: TableRowHit): string {
    const parts: string[] = [];
    if (h.event_id != null) parts.push(`event_id=${h.event_id}`);
    if (h.obj_id != null) parts.push(`obj=${h.obj_id}`);
    if (h.count != null) parts.push(`seen=${h.count}`);
    if (h.max_stack != null) parts.push(`stack=${h.max_stack}`);
    if (h.max_durability != null) parts.push(`dur=${h.max_durability}`);
    if (h.cooldown_ms != null) parts.push(`cd=${h.cooldown_ms}ms`);
    if (h.is_farm_animal != null) parts.push(`farm=${h.is_farm_animal}`);
    if (h.status_group_row != null) parts.push(`status_grp=${h.status_group_row}`);
    if (h.apply_type != null) parts.push(`apply=${h.apply_type}`);
    if (h.min_level != null || h.max_level != null) parts.push(`lvl=${h.min_level ?? "?"}..${h.max_level ?? "?"}`);
    if (h.sell_percents != null) parts.push(`sell=${h.sell_percents}%`);
    if (h.buyable_stock_count != null) parts.push(`stock=${h.buyable_stock_count}`);
    if (h.is_blocked != null) parts.push(`blocked=${h.is_blocked}`);
    if (h.fail_item_row != null) parts.push(`fail_item=${h.fail_item_row}`);
    if (h.craft_tool_row != null) parts.push(`tool=${h.craft_tool_row}`);
    if (h.required_knowledge_row != null) parts.push(`knowledge=${h.required_knowledge_row}`);
    if (h.item_consume_type != null) parts.push(`consume=${h.item_consume_type}`);
    if (h.apply_enchant_level != null) parts.push(`enchant=${h.apply_enchant_level}`);
    if (h.fixed_material_count != null) parts.push(`materials=${h.fixed_material_count}`);
    return parts.join(" · ") || "-";
  }

  async function enableBsxSetting(key: string, label: string) {
    if (!store.game) return;
    try {
      await api.bsxConfigSet(store.game, [[key, "1"]]);
      store.toast(t("Enabled {setting}. Restart the game to apply.", { setting: label }));
    } catch (e) {
      store.toast(String(e), "error");
    }
  }

  async function adjustPriority(ch: HookConflictChannel, entry: HookConflictEntry, delta: number) {
    try {
      const nextPrio = Math.max(-1000, Math.min(1000, entry.effective_priority + delta));
      const res = await api.devBridgeHooksOverride({
        channel: ch.channel,
        scriptId: entry.script_id,
        priority: nextPrio,
        clear: false,
      });
      if (!res.connected || !res.ok) {
        store.toast(res.error ?? t("Failed updating priority override"), "error");
        return;
      }
      if (inspectData) inspectData = { ...inspectData, conflicts: res.conflicts ?? null };
    } catch (e) {
      store.toast(String(e), "error");
    }
  }

  async function toggleMute(ch: HookConflictChannel, entry: HookConflictEntry) {
    try {
      const res = await api.devBridgeHooksOverride({
        channel: ch.channel,
        scriptId: entry.script_id,
        muted: !entry.muted,
        clear: false,
      });
      if (!res.connected || !res.ok) {
        store.toast(res.error ?? t("Failed toggling mute override"), "error");
        return;
      }
      if (inspectData) inspectData = { ...inspectData, conflicts: res.conflicts ?? null };
    } catch (e) {
      store.toast(String(e), "error");
    }
  }

  async function clearOverrides() {
    try {
      const res = await api.devBridgeHooksOverride({ clear: true });
      if (!res.connected || !res.ok) {
        store.toast(res.error ?? t("Failed clearing overrides"), "error");
        return;
      }
      if (inspectData) inspectData = { ...inspectData, conflicts: res.conflicts ?? null };
      store.toast(t("Hook overrides reset"));
    } catch (e) {
      store.toast(String(e), "error");
    }
  }

  function copyText(val: string, msg: string) {
    navigator.clipboard?.writeText(val).then(() => store.toast(msg)).catch(() => {});
  }

  function sendCoordsToFlow() {
    const ps = inspectData?.player_state;
    if (!ps || ps.x == null || ps.y == null || ps.z == null) return;
    store.pendingFlowSeed = {
      kind: "teleport",
      label: `Teleport (${ps.x.toFixed(1)}, ${ps.y.toFixed(1)}, ${ps.z.toFixed(1)})`,
      x: Number(ps.x.toFixed(2)),
      y: Number(ps.y.toFixed(2)),
      z: Number(ps.z.toFixed(2)),
      yaw_deg: ps.yaw_deg != null ? Number(ps.yaw_deg.toFixed(1)) : 0,
    };
    store.page = "scripter";
  }

  function sendItemToTweaks(hit: ItemSearchHit) {
    store.pendingTweakItemSeed = {
      row: hit.row,
      internal_name: hit.internal_name,
      display_name: hit.display_name,
      max_stack: hit.max_stack,
      max_durability: hit.max_durability,
    };
    store.page = "scripter";
  }

  function sendItemToFlow(hit: ItemSearchHit) {
    store.pendingFlowSeed = {
      kind: "give_item",
      label: hit.display_name || hit.internal_name || `Item #${hit.row}`,
      itemRow: hit.row,
    };
    store.page = "scripter";
  }

  async function pollEventSpy() {
    if (spyBusy) return;
    spyBusy = true;
    try {
      const res = await api.devBridgeEventSpy(spySinceSeq, 100, spyFilter);
      if (!res.connected || !res.ok) {
        spyError = res.error ?? t("Event spy unavailable");
      } else {
        spyError = null;
        if (res.latest_seq > spySinceSeq) spySinceSeq = res.latest_seq;
        if (res.events.length) {
          const seen = new Set(spyEvents.map((e) => e.seq));
          const merged = [...res.events.filter((e) => !seen.has(e.seq)).reverse(), ...spyEvents];
          spyEvents = merged.slice(0, 200);
        }
      }
    } catch (e) {
      spyError = String(e);
    } finally {
      spyBusy = false;
    }
  }

  function clearEventSpy() {
    spyEvents = [];
    spyError = null;
  }

  function sendEventToFlow(ev: EventSpyEntry) {
    store.pendingFlowSeed = {
      kind: "event_trigger",
      label: `${ev.name}${ev.summary ? ` (${ev.summary})` : ""}`,
      eventName: ev.name,
      eventSummary: ev.summary,
    };
    store.page = "scripter";
  }

  $effect(() => {
    if (timer) {
      clearInterval(timer);
      timer = null;
    }
    if (autoPoll) {
      timer = setInterval(() => {
        void refreshAll();
      }, 1000);
    }
  });

  $effect(() => {
    if (spyTimer) {
      clearInterval(spyTimer);
      spyTimer = null;
    }
    if (section === "events" && !spyPaused) {
      void pollEventSpy();
      spyTimer = setInterval(() => {
        void pollEventSpy();
      }, 750);
    }
  });

  onMount(() => {
    void refreshAll();
  });

  onDestroy(() => {
    if (timer) clearInterval(timer);
    if (spyTimer) clearInterval(spyTimer);
  });

  const channels = $derived(inspectData?.conflicts?.channels ?? []);
  const conflictCount = $derived(channels.filter((c) => c.conflict).length);
</script>

<div class="page">
  <div class="head">
    <div>
      <h1>{t("Live Game Inspector")}</h1>
      <p class="muted">{t("Inspect live player state, nearby actors, item rows, BSX Lua hook conflicts, and .asi hook chains.")}</p>
    </div>
    <div class="row">
      <span class="pill {inspectData?.connected ? 'ok' : 'plain'}">
        {inspectData?.connected ? t("Live") : t("Offline")}
      </span>
      <label class="toggle-chip">
        <input type="checkbox" bind:checked={autoPoll} />
        {t("Auto-refresh (1s)")}
      </label>
      <button onclick={() => void refreshAll()} disabled={busy}>
        <Icon name="refresh" size={14} /> {t("Refresh")}
      </button>
    </div>
  </div>

  {#if inspectData && !inspectData.connected}
    <div class="card notice row">
      <div class="grow">
        <strong>{t("Game Dev Bridge offline")}</strong>
        <p class="muted">{inspectData.error ?? t("Launch Crimson Desert with [Lua] DevMode=1 in BSX/plugins/BSX.Lua.dll.ini to inspect live state.")}</p>
      </div>
      {#if store.game}
        <button class="small primary" onclick={() => void enableBsxSetting("Lua.DevMode", "[Lua] DevMode=1")}>{t("Enable DevMode=1")}</button>
      {/if}
    </div>
  {/if}

  <div class="tab-bar">
    <button class="tab-btn" class:active={section === "world"} onclick={() => (section = "world")}>
      {t("Player & World")}
    </button>
    <button class="tab-btn" class:active={section === "items"} onclick={() => (section = "items")}>
      {t("Item Search")}
    </button>
    <button class="tab-btn" class:active={section === "tables"} onclick={() => (section = "tables")}>
      {t("Tables")}
    </button>
    <button class="tab-btn" class:active={section === "events"} onclick={() => (section = "events")}>
      {t("Event Spy")}
    </button>
    <button class="tab-btn" class:active={section === "conflicts"} onclick={() => (section = "conflicts")}>
      {t("Hooks & Conflicts")}
      {#if conflictCount > 0}
        <span class="pill warn">{conflictCount}</span>
      {/if}
    </button>
  </div>

  {#if section === "world"}
    <div class="grid2">
      <div class="card">
        <div class="card-head">
          <h2>{t("Player State")}</h2>
          {#if inspectData?.player_state?.x != null}
            <div class="row">
              <button class="mini-btn" onclick={() => copyText(`${inspectData!.player_state!.x!.toFixed(2)}, ${inspectData!.player_state!.y!.toFixed(2)}, ${inspectData!.player_state!.z!.toFixed(2)}`, t("Coordinates copied"))}>
                <Icon name="copy" size={12} /> {t("Copy XYZ")}
              </button>
              <button class="mini-btn" onclick={sendCoordsToFlow}>
                <Icon name="wand" size={12} /> {t("Send to Flow Builder")}
              </button>
            </div>
          {/if}
        </div>
        {#if !inspectData?.connected}
          <p class="muted">{t("Connect to the running game to see live coordinates and flags.")}</p>
        {:else if !inspectData.world_ready}
          <p class="muted">{t("Waiting for world load...")}</p>
        {:else}
          {@const ps = inspectData.player_state}
          <div class="kv-grid">
            <span class="k">{t("Controlled Key")}</span><span class="mono">{ps?.controlled_key ?? "-"}</span>
            <span class="k">{t("In Battle")}</span><span>{ps?.in_battle == null ? "-" : ps.in_battle ? t("Yes") : t("No")}</span>
            <span class="k">{t("Weapon Out")}</span><span>{ps?.weapon_out == null ? "-" : ps.weapon_out ? t("Yes") : t("No")}</span>
            <span class="k">{t("In CC State")}</span><span>{ps?.in_cc_state == null ? "-" : ps.in_cc_state ? t("Yes") : t("No")}</span>
            <span class="k">{t("Weight Level")}</span><span class="mono">{ps?.weight_level ?? "-"}</span>
            <span class="k">{t("Safe Zone / Town")}</span>
            <span>
              {ps?.in_safe_zone ? t("Safe Zone") : t("Field")} / {ps?.in_town ? t("Town") : t("Outside")}
            </span>
            <span class="k">{t("Position")}</span>
            <span class="mono">
              {#if ps?.x != null}
                {`${ps.x.toFixed(2)}, ${ps.y?.toFixed(2)}, ${ps.z?.toFixed(2)}`}
              {:else if store.game}
                <button class="link mono" onclick={() => void enableBsxSetting("Lua.SnapshotProvider", "[Lua] SnapshotProvider=1")}>{t("Enable SnapshotProvider=1")}</button>
              {:else}
                {t("Enable SnapshotProvider=1")}
              {/if}
            </span>
            <span class="k">{t("Yaw")}</span><span class="mono">{ps?.yaw_deg != null ? `${ps.yaw_deg.toFixed(1)} deg` : "-"}</span>
          </div>
        {/if}
      </div>

      <div class="card">
        <h2>{t("Camera & Input Gate")}</h2>
        {#if !inspectData?.connected}
          <p class="muted">{t("Offline.")}</p>
        {:else}
          {@const cam = inspectData.camera_pose}
          {@const inp = inspectData.input_block_flags}
          {@const uis = inspectData.ui_state}
          <div class="kv-grid">
            <span class="k">{t("Camera XYZ")}</span>
            <span class="mono">{cam ? `${cam.x.toFixed(2)}, ${cam.y.toFixed(2)}, ${cam.z.toFixed(2)}` : "-"}</span>
            <span class="k">{t("FOV / Roll")}</span>
            <span class="mono">{cam ? `${cam.fov.toFixed(1)} deg / ${cam.roll_deg.toFixed(1)} deg` : "-"}</span>
            <span class="k">{t("Input Blocked")}</span>
            <span class="mono">{inp ? `${inp.move_blocked} (mode=${inp.mode})` : "-"}</span>
            <span class="k">{t("Script Capture")}</span>
            <span class="mono">
              {inp ? `kb=${inp.capture_keyboard ? 1 : 0} mouse=${inp.capture_mouse ? 1 : 0} cam=${inp.capture_camera ? 1 : 0}` : "-"}
            </span>
            <span class="k" title={t("Live UI menu/map flags from game.ui.state() (Lua API 8)")}>{t("UI State")}</span>
            <span class="mono">
              {uis?.available
                ? `map=${uis.world_map_open ? 1 : 0} main=${uis.main_menu_open ? 1 : 0} menu=${uis.menu_open ? 1 : 0} scale=${uis.menu_time_scale.toFixed(2)} ctrls=${uis.active_control_count}`
                : "-"}
            </span>
          </div>
        {/if}
      </div>
    </div>

    <div class="card">
      <div class="card-head">
        <h2>{t("Nearby Actors")} ({inspectData?.actors?.length ?? 0})</h2>
        {#if inspectData?.connected && !inspectData.snapshot_provider && store.game}
          <button class="mini-btn" onclick={() => void enableBsxSetting("Lua.SnapshotProvider", "[Lua] SnapshotProvider=1")}>{t("Enable SnapshotProvider=1")}</button>
        {/if}
      </div>
      {#if !inspectData?.actors?.length}
        <p class="muted">{inspectData?.snapshot_provider ? t("No actor rows reported in current snapshot.") : t("Enable [Lua] SnapshotProvider=1 (or 1-click consent in Overlay) to inspect nearby actors.")}</p>
      {:else}
        <div class="tbl-wrap">
          <table class="tbl">
            <thead>
              <tr>
                <th>{t("Key")}</th>
                <th>{t("Name")}</th>
                <th>{t("Distance")}</th>
                <th>{t("Coordinates")}</th>
              </tr>
            </thead>
            <tbody>
              {#each inspectData.actors as a}
                <tr>
                  <td class="mono">{a.key}{a.controlled ? " ★" : ""}</td>
                  <td>{a.name || "-"}</td>
                  <td class="mono">{a.distance.toFixed(1)}m</td>
                  <td class="mono">{a.x != null ? `${a.x.toFixed(1)}, ${a.y?.toFixed(1)}, ${a.z?.toFixed(1)}` : "-"}</td>
                </tr>
              {/each}
            </tbody>
          </table>
        </div>
      {/if}
    </div>
  {:else if section === "items"}
    <div class="card">
      <div class="row">
        <input
          class="grow"
          bind:value={itemQuery}
          placeholder={t("Search by item name, internal key, or row number (e.g. potion, 1980)")}
          onkeydown={(e) => e.key === "Enter" && void runItemSearch()}
        />
        <select bind:value={itemLimit}>
          <option value={25}>25</option>
          <option value={50}>50</option>
          <option value={100}>100</option>
        </select>
        <button class="primary" onclick={() => void runItemSearch()} disabled={itemBusy || !inspectData?.connected}>
          <Icon name="search" size={14} /> {t("Search Items")}
        </button>
      </div>
      {#if itemError}
        <p class="err">{itemError}</p>
      {/if}
      {#if itemHits.length}
        <div class="tbl-wrap" style="margin-top: 12px">
          <table class="tbl">
            <thead>
              <tr>
                <th>{t("Row")}</th>
                <th>{t("Display Name")}</th>
                <th>{t("Internal Name")}</th>
                <th>{t("Stack")}</th>
                <th>{t("Dur")}</th>
                <th>{t("Dye")}</th>
                <th>{t("Actions")}</th>
              </tr>
            </thead>
            <tbody>
              {#each itemHits as hit}
                <tr>
                  <td class="mono">{hit.row}</td>
                  <td>{hit.display_name || "-"}</td>
                  <td class="mono small">{hit.internal_name || "-"}</td>
                  <td class="mono">{hit.max_stack}</td>
                  <td class="mono">{hit.max_durability}</td>
                  <td>{hit.dyeable ? t("Yes") : t("No")}</td>
                  <td class="row">
                    <button class="mini-btn" onclick={() => copyText(String(hit.row), t("Row ID copied"))}>{t("Copy ID")}</button>
                    <button class="mini-btn" onclick={() => sendItemToTweaks(hit)}>{t("-> Tweak")}</button>
                    <button class="mini-btn" onclick={() => sendItemToFlow(hit)}>{t("-> Flow")}</button>
                  </td>
                </tr>
              {/each}
            </tbody>
          </table>
        </div>
      {:else if itemSearched && !itemError}
        <p class="muted" style="margin-top: 10px">{t("No items matched your search.")}</p>
      {:else}
        <p class="muted" style="margin-top: 10px">{t("Search live loaded ItemInfo definitions in the running game.")}</p>
      {/if}
    </div>
  {:else if section === "tables"}
    <div class="card">
      <div class="row">
        <select class="tbl-sel" bind:value={tblKind} onchange={() => { tblHits = []; tblSearched = false; tblNextCursor = null; tblCursor = 0; }}>
          <option value="items">{t("Items")}</option>
          <option value="characters">{t("Characters")}</option>
          <option value="skills">{t("Skills")}</option>
          <option value="buffs">{t("Buffs")}</option>
          <option value="quests">{t("Quests")}</option>
          <option value="stores">{t("Stores")}</option>
          <option value="craft_tools">{t("Craft Tools")}</option>
          <option value="recipes">{t("Recipes")}</option>
          <option value="audio">{t("Wwise Audio")}</option>
          <option value="audio_observed">{t("Observed Audio")}</option>
        </select>
        <input
          class="grow"
          bind:value={tblQuery}
          placeholder={t("Search table by name, display name, or row/key number...")}
          onkeydown={(e) => e.key === "Enter" && void runTableSearch(0)}
        />
        <select bind:value={tblLimit}>
          <option value={25}>25</option>
          <option value={50}>50</option>
          <option value={100}>100</option>
        </select>
        <button class="primary" onclick={() => void runTableSearch(0)} disabled={tblBusy || !inspectData?.connected}>
          <Icon name="search" size={14} /> {t("Browse Table")}
        </button>
        {#if tblNextCursor}
          <button class="mini-btn" onclick={() => void runTableSearch(tblNextCursor!)} disabled={tblBusy || !inspectData?.connected}>
            {t("Next Page")} (#{tblNextCursor})
          </button>
        {/if}
      </div>
      {#if tblError}
        <p class="err">{tblError}</p>
      {/if}
      {#if tblHits.length}
        <div class="tbl-wrap" style="margin-top: 12px">
          <table class="tbl">
            <thead>
              <tr>
                <th>{t("Row")}</th>
                <th>{t("Key")}</th>
                <th>{t("Internal Name")}</th>
                <th>{t("Display Name")}</th>
                <th>{t("Fields")}</th>
                <th>{t("Actions")}</th>
              </tr>
            </thead>
            <tbody>
              {#each tblHits as rowHit}
                <tr>
                  <td class="mono">{rowHit.row}</td>
                  <td class="mono muted">{rowHit.key}</td>
                  <td class="mono small">{rowHit.internal_name || "-"}</td>
                  <td>{rowHit.display_name || "-"}</td>
                  <td class="mono small">{summarizeTableRow(rowHit)}</td>
                  <td class="row">
                    <button class="mini-btn" onclick={() => copyText(String(rowHit.row), t("Row ID copied"))}>{t("Copy Row")}</button>
                    <button class="mini-btn" onclick={() => copyText(`game.${tblKind}.info(${rowHit.row})`, t("Lua call copied"))}>{t("Copy Lua")}</button>
                  </td>
                </tr>
              {/each}
            </tbody>
          </table>
        </div>
      {:else if tblSearched && !tblError}
        <p class="muted" style="margin-top: 10px">{t("No rows matched your search (cursor={c}).", { c: tblCursor })}</p>
      {:else}
        <p class="muted" style="margin-top: 10px">{t("Browse all 8 live definition tables via BSX Lua Dev Bridge.")}</p>
      {/if}
    </div>
  {:else if section === "events"}
    <div class="card">
      <div class="card-head">
        <h2>{t("Live BSX Event Spy")}</h2>
        <div class="row">
          <input
            type="text"
            class="spy-filter"
            placeholder={t("Filter event or summary...")}
            bind:value={spyFilter}
            onkeydown={(e) => e.key === "Enter" && void pollEventSpy()}
          />
          <button class="mini-btn" onclick={() => (spyPaused = !spyPaused)}>
            {spyPaused ? t("Resume") : t("Pause")}
          </button>
          <button class="mini-btn" onclick={() => void pollEventSpy()} disabled={spyBusy}>
            {t("Poll")}
          </button>
          <button class="mini-btn" onclick={clearEventSpy}>
            {t("Clear")}
          </button>
        </div>
      </div>
      {#if spyError}
        <p class="err">{spyError}</p>
      {/if}
      {#if spyEvents.length}
        <div class="tbl-wrap">
          <table class="tbl">
            <thead>
              <tr>
                <th>#</th>
                <th>{t("Time (ms)")}</th>
                <th>{t("Event")}</th>
                <th>{t("Summary")}</th>
                <th>{t("Subs")}</th>
                <th>{t("Actions")}</th>
              </tr>
            </thead>
            <tbody>
              {#each spyEvents as ev (ev.seq)}
                <tr>
                  <td class="mono">{ev.seq}</td>
                  <td class="mono small muted">{ev.ts_ms}</td>
                  <td class="mono"><strong>{ev.name}</strong></td>
                  <td class="mono small">{ev.summary || "-"}</td>
                  <td class="mono">{ev.subscribers}</td>
                  <td>
                    <button class="mini-btn" onclick={() => sendEventToFlow(ev)}>{t("-> Flow")}</button>
                  </td>
                </tr>
              {/each}
            </tbody>
          </table>
        </div>
      {:else}
        <p class="muted">{t("Listening for non-frame BSX events (requires [Lua] DevMode=1). Trigger actions in-game to see live events.")}</p>
      {/if}
    </div>
  {:else}
    <div class="card">
      <div class="card-head">
        <h2>{t("BSX Lua Hook Channels & Load Order")}</h2>
        <button class="mini-btn" onclick={() => void clearOverrides()} disabled={!inspectData?.connected}>
          {t("Reset All Overrides")}
        </button>
      </div>
      {#if !channels.length}
        <p class="muted">{t("No active Lua shared gameplay hook channels detected.")}</p>
      {:else}
        {#each channels as ch}
          <div class="ch-box">
            <div class="ch-head">
              <strong class="mono">{ch.channel}</strong>
              <span class="pill {ch.conflict ? 'warn' : 'plain'}">
                {ch.conflict ? t("Shared ({n} mods)", { n: ch.entries.length }) : t("Single owner")}
              </span>
              <span class="mono small muted">{t("Effective")}: {ch.effective_value.toFixed(2)} {ch.winner ? `(${t("winner")}: ${ch.winner})` : ""}</span>
            </div>
            <div class="tbl-wrap">
              <table class="tbl">
                <thead>
                  <tr>
                    <th>{t("Script")}</th>
                    <th>{t("Priority")}</th>
                    <th>{t("Mult / Add")}</th>
                    <th>{t("Status")}</th>
                    <th>{t("Controls")}</th>
                  </tr>
                </thead>
                <tbody>
                  {#each ch.entries as e}
                    <tr>
                      <td class="mono">{e.script_id}</td>
                      <td class="mono">{e.effective_priority}{e.has_override ? ` (${t("base")} ${e.priority})` : ""}</td>
                      <td class="mono">x{e.mult.toFixed(2)} + {e.add.toFixed(2)}</td>
                      <td>
                        {#if e.muted}<span class="pill warn">{t("Muted")}</span>
                        {:else if !e.enabled}<span class="pill plain">{t("Disabled")}</span>
                        {:else}<span class="pill ok">{t("Active")}</span>{/if}
                      </td>
                      <td class="row">
                        <button class="mini-btn" onclick={() => void adjustPriority(ch, e, -1)}>-1</button>
                        <button class="mini-btn" onclick={() => void adjustPriority(ch, e, 1)}>+1</button>
                        <button class="mini-btn" onclick={() => void toggleMute(ch, e)}>{e.muted ? t("Unmute") : t("Mute")}</button>
                      </td>
                    </tr>
                  {/each}
                </tbody>
              </table>
            </div>
          </div>
        {/each}
      {/if}
    </div>

    <div class="card">
      <h2>{t("C++ / .asi Hook Overlaps (CDAL/hooks.log)")}</h2>
      {#if !store.game}
        <p class="muted">{t("Set your game bin64 folder in Set up or Settings to scan CDAL/hooks.log.")}</p>
      {:else if !overlapsData?.exists}
        <p class="muted">{t("No CDAL/hooks.log found yet at {path}.", { path: overlapsData?.path ?? "CDAL/hooks.log" })}</p>
      {:else if !overlapsData.overlaps.length}
        <p class="muted">{t("No multi-owner hook chains, foreign patches, or refused hooks logged.")}</p>
      {:else}
        {#each overlapsData.overlaps as ov}
          <div class="ov-row">
            <div class="row">
              <span class="pill {ov.kind === 'refused' ? 'warn' : 'plain'}">{ov.kind}</span>
              <strong class="mono">{ov.site}</strong>
              {#if ov.id != null}<span class="mono small muted">id {ov.id}</span>{/if}
              {#if ov.owners.length}<span class="mono small">[{ov.owners.join(", ")}]</span>{/if}
            </div>
            <p class="mono small" style="margin: 4px 0 0">{ov.detail}</p>
            {#if ov.advice}<p class="muted small" style="margin: 2px 0 0">{ov.advice}</p>{/if}
          </div>
        {/each}
      {/if}
    </div>
  {/if}
</div>

<style>
  .page { padding: 20px 24px 40px; max-width: 1120px; width: 100%; min-width: 0; display: grid; gap: 14px; }
  .head { display: flex; justify-content: space-between; align-items: flex-start; gap: 14px; flex-wrap: wrap; }
  .head h1 { margin: 0 0 4px; font-size: 20px; }
  .head p { margin: 0; font-size: 13px; }
  .row { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; min-width: 0; }
  .grow { flex: 1; min-width: 200px; }
  select { width: auto; min-width: 72px; }
  .tbl-sel { min-width: 130px; }
  .spy-filter { width: min(220px, 100%); flex: 1 1 160px; }
  .card { background: var(--surface); border: 1px solid var(--line); border-radius: var(--radius); padding: 14px 16px; min-width: 0; }
  .card h2 { margin: 0 0 10px; font-size: 14.5px; }
  .card-head { display: flex; justify-content: space-between; align-items: center; gap: 10px; margin-bottom: 10px; flex-wrap: wrap; }
  .card-head h2 { margin: 0; }
  .notice { border-left: 3px solid var(--warn); }
  .grid2 { display: grid; grid-template-columns: repeat(auto-fit, minmax(min(300px, 100%), 1fr)); gap: 12px; }
  .kv-grid { display: grid; grid-template-columns: minmax(110px, 145px) minmax(0, 1fr); gap: 6px 12px; font-size: 12.5px; align-items: baseline; }
  .kv-grid .k { color: var(--muted); }
  .kv-grid > span { min-width: 0; overflow-wrap: anywhere; }
  .tab-bar { display: flex; gap: 6px; border-bottom: 1px solid var(--line); padding-bottom: 6px; flex-wrap: wrap; }
  .tab-btn { all: unset; cursor: pointer; padding: 6px 12px; border-radius: var(--radius-sm); font-size: 13px; color: var(--muted); display: inline-flex; align-items: center; gap: 6px; }
  .tab-btn:hover { background: var(--surface); color: var(--text); }
  .tab-btn.active { background: var(--sel); color: var(--text); font-weight: 600; }
  .toggle-chip { display: inline-flex; align-items: center; gap: 6px; font-size: 12.5px; color: var(--muted); cursor: pointer; }
  .toggle-chip input { width: auto; margin: 0; }
  .mini-btn { padding: 3px 8px; font-size: 11.5px; }
  .tbl { width: 100%; border-collapse: collapse; font-size: 12.5px; }
  .tbl th, .tbl td { text-align: left; padding: 6px 8px; border-bottom: 1px solid var(--line); vertical-align: middle; }
  .tbl th { font-size: 11px; text-transform: uppercase; letter-spacing: .04em; color: var(--muted); font-weight: 600; }
  .small { font-size: 11.5px; }
  .err { color: var(--fail); font-size: 12.5px; margin: 8px 0 0; }
  .ch-box { border: 1px solid var(--line); border-radius: var(--radius-sm); padding: 10px 12px; margin-bottom: 10px; background: var(--bg); }
  .ch-head { display: flex; align-items: center; gap: 10px; margin-bottom: 8px; flex-wrap: wrap; }
  .ov-row { border-top: 1px solid var(--line); padding: 10px 0; }
  .ov-row:first-of-type { border-top: none; padding-top: 0; }
</style>
