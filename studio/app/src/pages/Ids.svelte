<script lang="ts">
  import Icon from "../lib/Icon.svelte";
  import CopyButton from "../lib/CopyButton.svelte";
  import { api, type IdRow } from "../lib/api";
  import { store } from "../lib/store.svelte";
  import { t, tn } from "../lib/i18n.svelte";

  let query = $state(store.idsQuery);
  let kind = $state("");
  let area = $state("");
  let onLatest = $state(false);
  let retired = $state(false);
  let rows = $state<IdRow[]>([]);
  let total = $state(0);
  let micros = $state(0);
  let selected = $state<number | null>(store.focusId);
  let detail = $state<any>(null);
  let searchEl: HTMLInputElement | undefined = $state();

  // An ID opened from another page stays selected until the author searches for something else.
  let pinned = store.focusId !== null;
  let lastQuery = store.idsQuery;
  let seq = 0;
  $effect(() => {
    const f = { kind: kind || null, area: area || null, has_value_on: onLatest ? (store.catalog?.latest ?? null) : null, include_retired: retired };
    const q = query;
    store.idsQuery = q;
    if (q !== lastQuery) pinned = false;
    lastQuery = q;
    const mine = ++seq;
    api.search(q, f, 300).then((r) => {
      if (mine !== seq) return; // a newer search already answered
      rows = r.rows;
      total = r.total;
      micros = r.micros;
      // A new search shows its best match; keep the selection only while it is still in the results.
      if (!pinned && r.rows.length && (selected === null || !r.rows.some((x) => x.id === selected))) selected = r.rows[0].id;
    }).catch(() => {});
  });
  let detailSeq = 0;
  $effect(() => {
    if (selected === null) return;
    const mine = ++detailSeq;
    const id = selected;
    api.getId(id).then((d) => { if (mine === detailSeq) detail = d; }).catch(() => (detail = null));
    // Keep the selected row in view when it moves with the arrow keys.
    queueMicrotask(() => document.querySelector(`[data-id="${id}"]`)?.scrollIntoView({ block: "nearest" }));
  });
  $effect(() => {
    if (store.focusId !== null) {
      selected = store.focusId;
      pinned = true;
      store.focusId = null;
    }
  });

  function keys(e: KeyboardEvent) {
    const i = rows.findIndex((r) => r.id === selected);
    if (e.key === "ArrowDown" && i < rows.length - 1) { selected = rows[i + 1].id; e.preventDefault(); }
    if (e.key === "ArrowUp" && i > 0) { selected = rows[i - 1].id; e.preventDefault(); }
  }
  const st = (s?: string | null) => (s === "verified" || s === "resolved" ? "ok" : "warn");
  const proto = $derived(detail?.cpp_signature ? `${detail.cpp_signature.ret} (*)(${detail.cpp_signature.args.map((a: string[]) => `${a[0]} ${a[1]}`).join(", ")})` : "");
</script>

<svelte:window onkeydown={(e) => { if ((e.ctrlKey && e.key === "k") || (e.key === "/" && document.activeElement?.tagName !== "INPUT")) { searchEl?.focus(); e.preventDefault(); } }} />

<div class="ids">
  <div class="left">
    <div class="bar">
      <div class="search">
        <Icon name="search" size={16} />
        <!-- svelte-ignore a11y_autofocus -->
        <input bind:this={searchEl} autofocus bind:value={query} onkeydown={keys} placeholder={t("Search {n} IDs: stamina, save load, ApplyStatDelta, 41…", { n: store.catalog?.count ?? "" })} />
      </div>
      <div class="row wrap filters">
        <select bind:value={kind} aria-label={t("Kind")}>
          <option value="">{t("Every kind")}</option>
          {#each store.catalog?.kinds ?? [] as [k, n]}<option value={k}>{k} ({n})</option>{/each}
        </select>
        <select bind:value={area} aria-label={t("Area")}>
          <option value="">{t("Every area")}</option>
          {#each store.catalog?.areas ?? [] as [a, n]}<option value={a}>{a} ({n})</option>{/each}
        </select>
        <label class="chk"><input type="checkbox" bind:checked={onLatest} />{t("Has a value on {build}", { build: store.catalog?.latest ?? "" })}</label>
        <label class="chk"><input type="checkbox" bind:checked={retired} />{t("Retired too")}</label>
      </div>
      <div class="faint small">{tn("{n} matches", total)} · {(micros / 1000).toFixed(1)} ms{total > rows.length ? ` · ${t("showing {n}", { n: rows.length })}` : ""}</div>
    </div>
    <div class="list" role="listbox" aria-label={t("IDs")}>
      {#each rows as r (r.id)}
        <button class="r" data-id={r.id} class:sel={r.id === selected} role="option" aria-selected={r.id === selected} onclick={() => (selected = r.id)}>
          <span class="idn mono">{r.id}</span>
          <span class="grow txt">
            <span class="nm">{r.name}{#if r.retired}<span class="pill fail" style="margin-left:6px">{t("retired")}</span>{/if}</span>
            <span class="sm muted">{r.summary}</span>
          </span>
          <span class="kind {r.kind}">{r.kind}</span>
          <span class="dot {st(r.status)}" title={r.status ?? t("no value on the newest build")}></span>
        </button>
      {/each}
      {#if !rows.length}<div class="empty">{t("No ID matches. Try fewer words, or what the game does there (\"durability\", \"fast travel\").")}</div>{/if}
    </div>
  </div>

  <div class="right">
    {#if detail}
      <div class="head">
        <div class="row"><span class="kind {detail.kind}">{detail.kind}</span><span class="faint">{t("ID {id} · area {area}", { id: detail.id, area: detail.area })}</span>{#if detail.retired}<span class="pill fail">{t("retired")}</span>{/if}</div>
        <h1 class="mono">{detail.name}</h1>
        <div class="row wrap">
          <CopyButton text={detail.cpp} label="C++" />
          <CopyButton text={detail.c} label="C" />
          <CopyButton text={`"${detail.name}"`} label="script.json" />
          <CopyButton text={`ids::${detail.short}`} label="ids::…" />
        </div>
      </div>
      <div class="body">
        <section><h3>{t("What it is")}</h3><p class="desc">{detail.description}</p></section>
        {#if detail.prototype}
          <section>
            <h3>{t("Checked prototype")}</h3>
            <pre>{proto}</pre>
            <div class="tbl-wrap">
              <table class="small">
                <thead><tr><th>#</th><th>{t("Argument")}</th><th>{t("Type")}</th></tr></thead>
                <tbody>{#each detail.prototype.arguments as a, i}<tr><td>{i}</td><td class="mono">{a.name}</td><td class="mono">{a.type}</td></tr>{/each}</tbody>
              </table>
            </div>
            <p class="faint small">{t("Returns {type}. Checked on {builds}; forward every argument.", { type: detail.prototype.return_type, builds: detail.prototype.checked_builds?.join(", ") ?? "" })}</p>
          </section>
        {/if}
        <section>
          <h3>{t("On each game build")}</h3>
          <div class="tbl-wrap">
            <table class="small">
              <thead><tr><th>{t("Build")}</th><th>{detail.kind === "offset" ? t("Value") : "RVA"}</th><th>{t("Status")}</th></tr></thead>
              <tbody>
                {#each detail.build_values as b}
                  <tr><td class="mono">{b.build}</td><td class="mono">{b.value ?? "–"}</td>
                    <td>{#if b.status}<span class="pill {b.status === 'verified' ? 'ok' : 'info'}">{b.status === "resolved" ? t("found") : b.status === "verified" ? t("verified") : b.status}</span>{:else}<span class="pill warn">{t("none")}</span>{/if}</td></tr>
                {/each}
              </tbody>
            </table>
          </div>
          <p class="faint small">{t("verified: confirmed in game or by a released mod. found: its signature matched exactly once. none: no stored value; require() still tries a scan at run time.")}</p>
        </section>
        {#if detail.signatures?.length}
          <section>
            <h3>{t("Signatures")}</h3>
            {#each detail.signatures as g}<pre class="sig">{g.pattern}{g.ops.length ? `\n→ ${g.ops.join(" ; ")}` : ""}</pre>{/each}
          </section>
        {/if}
      </div>
    {:else}
      <div class="empty">{t("Pick an ID on the left.")}</div>
    {/if}
  </div>
</div>

<style>
  .ids { display: grid; grid-template-columns: minmax(min(300px, 42%), 44%) minmax(0, 1fr); height: 100%; min-height: 0; container-type: inline-size; }
  .left { border-right: 1px solid var(--line); display: grid; grid-template-rows: auto 1fr; min-height: 0; min-width: 0; }
  .bar { padding: 16px 16px 10px; display: grid; gap: 10px; border-bottom: 1px solid var(--line); min-width: 0; }
  .search { display: flex; align-items: center; gap: 8px; border: 1px solid var(--line); border-radius: 2px; padding: 0 10px; background: var(--panel); min-width: 0; }
  .search:focus-within { border-color: var(--muted); }
  .search input { border: none; box-shadow: none !important; padding: 6px 0; font-size: 13px; background: transparent; }
  .filters select { width: auto; max-width: 100%; min-width: 0; padding: 4px 8px; font-size: 13px; }
  .chk { display: inline-flex; flex-direction: row; align-items: center; gap: 6px; color: var(--text); font-weight: 400; }
  .chk input { width: auto; }
  .small { font-size: 12px; }
  .list { overflow: auto; padding: 6px; }
  .r { all: unset; display: flex; align-items: center; gap: 10px; padding: 4px 10px; border-radius: 0; cursor: pointer; width: 100%; box-sizing: border-box; }
  .r:hover { background: var(--panel-2); }
  .r.sel { background: var(--sel); }
  .idn { width: 40px; text-align: right; color: var(--muted); font-size: 12px; flex: none; }
  .txt { display: grid; min-width: 0; }
  .nm { font-weight: 600; font-family: var(--mono); font-size: 13px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .sm { font-size: 12px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .dot { width: 7px; height: 7px; border-radius: 50%; flex: none; }
  .dot.ok { background: var(--ok); } .dot.warn { background: var(--warn); }
  .right { overflow: auto; min-height: 0; min-width: 0; }
  .head { padding: 22px 28px 16px; display: grid; gap: 10px; border-bottom: 1px solid var(--line); position: sticky; top: 0; background: var(--bg); z-index: 1; }
  .head h1 { font-size: 20px; word-break: break-all; }
  .body { padding: 18px 28px 40px; display: grid; gap: 22px; min-width: 0; }
  section { display: grid; gap: 8px; min-width: 0; }
  h3 { color: var(--muted); font-size: 12px; text-transform: uppercase; letter-spacing: .06em; }
  .desc { white-space: pre-wrap; line-height: 1.6; }
  .sig { white-space: pre-wrap; word-break: break-all; }
  @container (max-width: 720px) {
    .ids { grid-template-columns: 1fr; grid-template-rows: minmax(220px, 42%) minmax(0, 1fr); }
    .left { border-right: none; border-bottom: 1px solid var(--line); }
    .head { padding: 14px 18px; }
    .body { padding: 14px 18px 28px; }
  }
</style>
