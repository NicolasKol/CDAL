<script lang="ts">
  // The to-do list of a copy Studio set up (Map, "Next: port it"): only what needs the author, one item per
  // hook with the code to paste. Each item ticks itself off when a fresh scan no longer finds its lines.
  import Icon from "./Icon.svelte";
  import CopyButton from "./CopyButton.svelte";
  import { api, type Todo } from "./api";
  import { store } from "./store.svelte";
  import { t } from "./i18n.svelte";

  let { tick }: { tick: number } = $props();

  let list = $state<Todo[] | null>(null);
  let showDone = $state(false);
  let open = $state<Record<number, boolean>>({});

  $effect(() => {
    void tick;
    const p = store.project;
    if (!p) return;
    api.join(p, "cdal-port-plan.json")
      .then(api.exists)
      .then((x) => (x ? api.portTodos(p) : null))
      .then((l) => {
        if (store.project === p) list = l;
      })
      .catch(() => (list = null));
  });

  const yours = $derived((list ?? []).filter((todo) => !todo.done && ["setup", "hook", "address", "cleanup"].includes(todo.group)));
  const waiting = $derived((list ?? []).filter((todo) => todo.group === "missing" && !todo.done));
  const gone = $derived((list ?? []).filter((todo) => todo.group === "gone" && !todo.done));
  const done = $derived((list ?? []).filter((todo) => todo.done));
  const where = (todo: Todo) => (todo.file ? `${todo.file}${todo.line ? `:${todo.line}` : ""}` : "");
</script>

{#if list}
  <div class="card section">
    <div class="section-title">
      <h2 class="grow">{yours.length ? t("Left to port: {n}", { n: yours.length }) : t("Nothing left to port by hand")}</h2>
      <span class="muted">{t("{done} of {total} done", { done: done.length, total: list.length })}</span>
    </div>
    <p class="muted">{t("Studio did the setup. Each item is one place in your code: replace the old call with the code shown, delete the old pattern, save. The item ticks itself off when Studio no longer finds the old lines.")}</p>

    {#each yours as todo, i (todo.group + todo.file + todo.text + todo.title)}
      <div class="todo">
        <span class="box"></span>
        <div class="grow">
          <button class="head" onclick={() => (open[i] = !open[i])}>
            <strong>{todo.title}</strong>{#if todo.feature}<span class="pill plain">{todo.feature}</span>{/if}
          </button>
          {#if where(todo)}<div class="mono small">{where(todo)}{#each todo.also as a}<span class="muted">, {a}</span>{/each}</div>{/if}
          {#if open[i] || i === 0}
            <div class="muted">{todo.detail}</div>
            {#if todo.text}<div class="old mono small" title={t("The line now")}>{todo.text}</div>{/if}
            {#if todo.code}
              <div class="code"><pre>{todo.code}</pre><div class="copy"><CopyButton text={todo.code} /></div></div>
            {/if}
            {#if todo.ids.length}
              <div class="row wrap">{#each todo.ids as id}<button class="small" onclick={async () => { const r = await api.names([id]); if (r[0]) store.showId(r[0].id); }}>{id}</button>{/each}</div>
            {/if}
          {/if}
        </div>
      </div>
    {/each}

    {#if waiting.length}
      <h3>{t("Waiting on CDAL ({n})", { n: waiting.length })}</h3>
      <p class="muted">{t("CDAL has no ID for these yet. Keep the old code until it has one, or put the address in your site pack.")} <button class="link" onclick={() => api.openUrl("https://github.com/cdal-dev/CDAL/blob/main/docs/guides/REQUEST_IDS.md")}>{t("Request an ID")}</button></p>
      {#each waiting as todo}<div class="line"><Icon name="warn" size={14} /><span class="grow">{todo.title}</span><span class="mono small muted">{where(todo)}</span></div>{/each}
    {/if}
    {#if gone.length}
      <h3>{t("Gone from the game ({n})", { n: gone.length })}</h3>
      <p class="muted">{t("The game no longer has the code these parts used, so they already don't work on the current game, ported or not. Each item says how to fix it: move it to the ID CDAL names instead, or, where CDAL has none yet, send the ID request Studio filled in so the place gets mapped again.")}</p>
      {#each gone as todo}
        <div class="gone">
          <div class="line"><Icon name="x" size={14} /><strong class="grow">{todo.title}</strong><span class="pill plain">{todo.fix === "replace" ? t("Use {id}", { id: todo.ids[1] }) : t("Needs mapping again")}</span></div>
          {#if where(todo)}<div class="mono small">{where(todo)}{#each todo.also as a}<span class="muted">, {a}</span>{/each}</div>{/if}
          {#if todo.text}<div class="old mono small" title={t("The line now")}>{todo.text}</div>{/if}
          <div class="muted">{todo.detail}</div>
          {#if todo.note}<div class="note"><span class="muted small">{t("CDAL's note on {id}:", { id: todo.ids[0] })}</span> {todo.note}</div>{/if}
          {#if todo.code}
            <div class="code"><pre>{todo.code}</pre><div class="copy"><CopyButton text={todo.code} /></div></div>
          {/if}
          <div class="row wrap">
            {#each todo.ids.slice(1) as id}<button class="small" onclick={async () => { const r = await api.names([id]); if (r[0]) store.showId(r[0].id); }}>{id}</button>{/each}
            {#if todo.url}<button class="small" class:primary={todo.fix === "request"} onclick={() => api.openUrl(todo.url)} title={t("Opens CDAL's Request an ID form on GitHub, filled in with what the old code did and the mod's old pattern")}>{todo.fix === "request" ? t("Request a new place") : t("None fits? Request a new place")}</button>{/if}
            <button class="small" onclick={async () => { const r = await api.names([todo.ids[0]]); if (r[0]) store.showId(r[0].id); }}>{t("{id} (retired)", { id: todo.ids[0] })}</button>
          </div>
        </div>
      {/each}
    {/if}
    {#if done.length}
      <button class="link" onclick={() => (showDone = !showDone)}>{showDone ? t("Hide {n} done", { n: done.length }) : t("Show {n} done", { n: done.length })}</button>
      {#if showDone}{#each done as todo}<div class="line done"><Icon name="ok" size={14} /><span class="grow">{todo.title}</span>{#if todo.feature}<span class="muted small">{todo.feature}</span>{/if}</div>{/each}{/if}
    {/if}
  </div>
{/if}

<style>
  .todo { display: flex; gap: 12px; padding: 10px 2px; border-top: 1px solid var(--line); }
  .box { width: 13px; height: 13px; border: 1px solid var(--line2); border-radius: 2px; margin-top: 3px; flex: none; }
  .head { all: unset; cursor: pointer; display: flex; gap: 8px; align-items: center; flex-wrap: wrap; }
  .grow { display: grid; grid-template-columns: minmax(0, 1fr); gap: 6px; min-width: 0; }
  .todo, .line { min-width: 0; }
  .mono { overflow-wrap: anywhere; }
  .small { font-size: 12px; }
  .old { color: var(--muted); border-left: 2px solid var(--line2); padding: 2px 8px; white-space: pre-wrap; word-break: break-all; }
  .code { position: relative; }
  .code pre { margin: 0; padding: 10px 12px; background: var(--code-bg); border: 1px solid var(--line); border-radius: var(--radius-sm); overflow: auto; font: 12px/1.5 var(--mono); }
  .copy { position: absolute; top: 6px; right: 6px; }
  h3 { margin-top: 14px; }
  .line { display: flex; gap: 8px; align-items: center; padding: 4px 2px; }
  .line.done { color: var(--muted); }
  .gone { display: grid; grid-template-columns: minmax(0, 1fr); gap: 6px; padding: 8px 2px; border-top: 1px solid var(--line); min-width: 0; }
  .note { border-left: 2px solid var(--fail); padding: 4px 10px; background: var(--surface); overflow-wrap: anywhere; }
</style>
