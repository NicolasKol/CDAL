<script lang="ts">
  import Icon from "./Icon.svelte";
  import { api, type TableRowHit } from "./api";
  import { t } from "./i18n.svelte";

  export type PickerTable =
    | "items"
    | "characters"
    | "skills"
    | "buffs"
    | "quests"
    | "stores"
    | "craft_tools"
    | "recipes"
    | "audio"
    | "audio_observed";

  let {
    open,
    table,
    title = "",
    onSelect,
    onClose,
  }: {
    open: boolean;
    table: PickerTable;
    title?: string;
    onSelect: (hit: TableRowHit) => void;
    onClose: () => void;
  } = $props();

  let query = $state("");
  let busy = $state(false);
  let err = $state("");
  let rows = $state<TableRowHit[]>([]);
  let searchEl = $state<HTMLInputElement | null>(null);

  async function runSearch() {
    if (busy) return;
    busy = true;
    err = "";
    try {
      const res = await api.devBridgeTableSearch(table, query, 25);
      if (!res.connected) {
        err = t("Game DevBridge offline. Enable [Lua] DevMode=1 and launch the game first.");
        rows = [];
      } else if (!res.ok) {
        err = res.error ?? t("Table search failed");
        rows = [];
      } else {
        rows = res.rows;
      }
    } catch (e) {
      err = String(e);
      rows = [];
    } finally {
      busy = false;
    }
  }

  $effect(() => {
    if (open) {
      query = "";
      err = "";
      rows = [];
      void runSearch();
      queueMicrotask(() => searchEl?.focus());
    }
  });
</script>

{#if open}
  <div class="modal-backdrop" role="presentation" onclick={onClose}>
    <div
      class="modal card"
      role="dialog"
      aria-modal="true"
      tabindex="-1"
      onclick={(e) => e.stopPropagation()}
      onkeydown={(e) => e.key === "Escape" && onClose()}
    >
      <div class="row between">
        <span class="row">
          <Icon name="search" size={15} />
          <h3>{title || t("Pick from Running Game")} ({table})</h3>
        </span>
        <button class="ghost" aria-label={t("Close")} onclick={onClose}><Icon name="x" size={14} /></button>
      </div>

      <div class="row">
        <input
          bind:this={searchEl}
          class="grow"
          bind:value={query}
          placeholder={t("Search by name or row ID...")}
          onkeydown={(e) => e.key === "Enter" && void runSearch()}
        />
        <button class="primary" disabled={busy} onclick={() => void runSearch()}>
          {busy ? t("Searching…") : t("Search")}
        </button>
      </div>

      {#if err}
        <div class="pick-err small">{err}</div>
      {/if}

      <div class="pick-list">
        {#if !rows.length && !busy && !err}
          <div class="muted small">{t("No matching entries found.")}</div>
        {:else}
          {#each rows as hit}
            <button
              type="button"
              class="pick-row"
              onclick={() => {
                onSelect(hit);
                onClose();
              }}
            >
              <div class="row between">
                <strong>{hit.display_name || hit.internal_name || `#${hit.row}`}</strong>
                <span class="mono tiny muted">
                  {#if table === "audio" || table === "audio_observed"}
                    event_id={hit.event_id ?? hit.key}
                  {:else}
                    row={hit.row} · key={hit.key}
                  {/if}
                </span>
              </div>
              {#if hit.internal_name && hit.internal_name !== hit.display_name}
                <span class="mono tiny faint">{hit.internal_name}</span>
              {/if}
            </button>
          {/each}
        {/if}
      </div>
    </div>
  </div>
{/if}

<style>
  .modal-backdrop {
    position: fixed;
    inset: 0;
    background: rgba(0, 0, 0, 0.55);
    z-index: 90;
    display: grid;
    place-items: center;
    padding: 20px;
  }
  .modal {
    width: min(620px, 100%);
    max-height: calc(100vh - 48px);
    display: grid;
    gap: 10px;
    padding: 14px 16px;
  }
  .modal h3 { margin: 0; font-size: 14.5px; }
  .pick-err {
    padding: 7px 10px;
    border-radius: var(--radius-sm);
    border: 1px solid var(--fail);
    color: var(--fail);
  }
  .pick-list {
    max-height: 360px;
    overflow: auto;
    display: grid;
    gap: 5px;
    padding-right: 2px;
  }
  .pick-row {
    display: grid;
    gap: 2px;
    text-align: left;
    padding: 7px 10px;
    border-radius: var(--radius-sm);
    border: 1px solid var(--line);
    background: var(--surface);
    cursor: pointer;
  }
  .pick-row:hover {
    border-color: var(--accent);
    background: var(--side);
  }
</style>
