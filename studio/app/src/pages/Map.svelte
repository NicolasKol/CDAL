<script lang="ts">
  import Icon from "../lib/Icon.svelte";
  import CopyButton from "../lib/CopyButton.svelte";
  import PortNext from "../lib/PortNext.svelte";
  import PartsAsk from "../lib/PartsAsk.svelte";
  import StateIcon from "../lib/StateIcon.svelte";
  import { api, pickFolder, type IdRow, type Plan, type Rendered } from "../lib/api";
  import { markdown } from "../lib/md";
  import { store, type UiFeature } from "../lib/store.svelte";
  import { t, tn } from "../lib/i18n.svelte";

  let busy = $state(false);
  let error = $state("");
  let all = $state(false);
  // Kept in the store, so the cards survive a visit to another page.
  const features = $derived(store.mapFeatures);
  const findings = $derived(store.mapFindings);
  let rendered = $state<Rendered | null>(null);
  let scannedFor = $state<string | null>(null);
  let tab = $state<"plan" | "cpp" | "agent" | "scan">("plan");
  let chips = $state<Record<string, IdRow | null>>({});

  const byKey = $derived(new Map(findings.map((f) => [f.key, f])));
  const grouped = $derived(new Set(features.flatMap((f) => f.findings)));
  const loose = $derived(findings.filter((f) => !grouped.has(f.key)));

  function idsOf(f: UiFeature): string[] {
    const out: string[] = [];
    for (const k of f.findings) {
      const id = byKey.get(k)?.id;
      if (id && !out.includes(id)) out.push(id);
    }
    for (const x of f.extra) if (!out.includes(x)) out.push(x);
    return out;
  }

  const plan = $derived<Plan>({
    mod_name: store.modName || "My Mod",
    author: store.settings.author ?? "",
    sdk: store.settings.sdk ?? "",
    features: features.map((f) => ({ name: f.name, core: f.core, ids: idsOf(f), findings: [...f.findings] })),
    parts: Object.entries(store.mapParts).map(([name, source]) => ({ name, source })),
  });

  const stats = $derived.by(() => {
    const r = store.scan?.report;
    const pats = findings.filter((f) => f.kind === "pattern");
    return {
      files: r?.files ?? 0,
      mapped: pats.filter((p) => p.id).length,
      unmapped: pats.filter((p) => !p.id).length,
      gone: pats.filter((p) => !p.id && p.retired?.length),
      missing: pats.filter((p) => !p.id && !p.retired?.length),
      values: findings.filter((f) => f.kind === "value").length,
      hooks: findings.filter((f) => f.kind === "hook").length,
      // Every address the mod uses that Studio could read: patterns plus hardcoded addresses (a hardcoded
      // address is only found when it equals a CDAL address, so it always has an ID).
      inCdal: pats.filter((p) => p.id).length + findings.filter((f) => f.kind === "value").length,
      check: r?.game_check ?? false,
      millis: store.scan?.millis ?? 0,
      leftOut: r?.left_out?.length ?? 0,
      copies: r?.copies?.length ?? 0,
    };
  });

  async function runScan() {
    if (!store.project) return;
    scannedFor = store.project; // set first: a failed scan must not retry itself in a loop
    busy = true;
    error = "";
    try {
      const r = await api.scan(store.project, all);
      store.scan = r;
      store.mapFindings = r.findings;
      store.mapFeatures = r.features.length
        ? r.features.map((f) => ({ name: f.name, core: f.core, findings: f.findings, extra: [] }))
        : [{ name: "Main", core: true, findings: [], extra: [] }];
    } catch (e) {
      error = String(e);
    } finally {
      busy = false;
    }
  }

  // Scan as soon as a project is open.
  $effect(() => {
    if (store.project && !store.scan && !busy && scannedFor !== store.project) void runScan();
  });

  async function rescan() {
    const shape = (fs: { name: string; core: boolean; findings: string[] }[], extra: (i: number) => string[]) =>
      JSON.stringify(fs.map((f, i) => [f.name, f.core, f.findings, extra(i)]));
    const orig = store.scan?.features.length ? store.scan.features : [{ name: "Main", core: true, findings: [] }];
    const edited = shape(features, (i) => features[i].extra) !== shape(orig, () => []);
    if (edited && !confirmRescan) {
      confirmRescan = true;
      return;
    }
    confirmRescan = false;
    await runScan();
  }
  let confirmRescan = $state(false);

  // Re-render the plan shortly after every change.
  let timer: ReturnType<typeof setTimeout> | undefined;
  $effect(() => {
    const p = $state.snapshot(plan) as Plan;
    if (!store.scan) return;
    clearTimeout(timer);
    timer = setTimeout(async () => {
      try {
        rendered = await api.renderPlan(p);
        store.plan = p;
        const names = [...new Set(p.features.flatMap((f) => f.ids))].filter((n) => !(n in chips));
        if (names.length) {
          const rows = await api.names(names);
          names.forEach((n, i) => (chips[n] = rows[i]));
        }
      } catch (e) {
        error = String(e);
      }
    }, 200);
  });

  async function choose() {
    const f = await pickFolder(t("Choose your mod's source folder (the one with its .cpp and .h files)"));
    if (f) await store.port(f);
  }

  function moveFinding(key: string, to: number) {
    for (const f of features) f.findings = f.findings.filter((k) => k !== key);
    if (to >= 0) features[to].findings.push(key);
  }
  function addFeature() {
    let n = features.length + 1;
    while (features.some((f) => f.name === `Feature ${n}`)) n++;
    features.push({ name: `Feature ${n}`, core: false, findings: [], extra: [] });
  }
  function removeId(f: UiFeature, id: string) {
    f.extra = f.extra.filter((x) => x !== id);
    // An ID that comes from a finding: unlink the finding's choice so it stops counting.
    for (const k of f.findings) {
      const x = byKey.get(k);
      if (x?.id === id) x.id = null;
    }
  }

  // Add-ID typeahead per feature.
  let addFor = $state<number | null>(null);
  let addQuery = $state("");
  let addHits = $state<IdRow[]>([]);
  $effect(() => {
    const q = addQuery;
    if (addFor === null || q.trim().length < 2) {
      addHits = [];
      return;
    }
    api.search(q, {}, 8).then((r) => (addHits = r.rows)).catch(() => (addHits = []));
  });
  function addId(i: number, row: IdRow) {
    const f = features[i];
    if (!f.extra.includes(row.name)) f.extra.push(row.name);
    chips[row.name] = row;
    addQuery = "";
    addFor = null;
  }

  const outText = $derived(
    !rendered ? "" : tab === "plan" ? rendered.markdown : tab === "cpp" ? rendered.cpp : tab === "agent" ? rendered.agent_prompt : (store.scan?.markdown ?? ""),
  );

  async function saveAll() {
    if (!rendered || !store.project) return;
    try {
      const files: [string, string][] = [
        ["cdal-port-plan.md", rendered.markdown],
        ["cdal-port-features.cpp", rendered.cpp],
        ["cdal-agent-prompt.txt", rendered.agent_prompt],
        ["cdal-port-scan.md", store.scan?.markdown ?? ""],
      ];
      for (const [n, t] of files) await api.writeText(await api.join(store.project, n), t);
      store.toast(t("Saved {n} files into the mod folder. Keep them out of git: they go stale with the next CDAL update.", { n: files.length }));
    } catch (e) {
      store.toast(t("Couldn't save: {error}", { error: String(e) }), "error");
    }
  }

  function statusClass(s: string | null | undefined) {
    return s === "verified" || s === "resolved" ? "ok" : s ? "warn" : "fail";
  }
</script>

<div class="page wide">
  {#if !store.advanced}
  <div class="page-head">
    <h1>{t("Port your mod to CDAL")}</h1>
    <p class="lead">{t("Studio reads your mod's source (it changes nothing in it) and looks up every game address it uses in CDAL. Then choose how to port it.")}</p>
  </div>
  {:else}
  <div class="page-head">
    <h1>{t("Map your mod to CDAL")}</h1>
    <p class="lead">{t("Each feature of your mod gets one cdal::require() with every ID it uses, and switches off on its own when one is missing. Studio grouped the findings by the hook that uses them; rename, regroup and add IDs until each card is one thing a player would notice. Then port it, with an AI agent or without.")}</p>
  </div>
  {/if}

  {#if !store.project}
    <div class="card empty">
      <p>{t("Open your mod's source folder to scan it.")}</p>
      <p style="margin-top:12px"><button class="primary" onclick={choose}><Icon name="folder" size={16} />{t("Choose folder…")}</button></p>
    </div>
  {:else}
    <div class="row wrap">
      <label style="flex:1 1 300px;min-width:260px;max-width:380px" title={t("CDAL writes this name next to every hook in hooks.log, so players and other authors can see whose hook it is")}>{t("Mod name (owner of every hook)")}<input bind:value={store.modName} placeholder="My Mod" /></label>
      {#if store.advanced}<label class="row" style="color:var(--text)" title={t("Also read folders such as minhook/, safetyhook/ or third_party/. Usually off: those are libraries, not your mod")}><input type="checkbox" style="width:auto" bind:checked={all} onchange={() => runScan()} />{t("Include bundled libraries")}</label>{/if}
      <div class="grow"></div>
      <button onclick={choose}><Icon name="folder" size={16} />{t("Other folder…")}</button>
      <button onclick={rescan} disabled={busy} class:danger={confirmRescan} title={t("Reads the source again; your feature cards start over")}>{#if busy}<span class="spin"></span>{:else}<Icon name="refresh" size={16} />{/if}{confirmRescan ? t("Start the cards over?") : t("Scan again")}</button>
      {#if store.advanced}<button onclick={saveAll} disabled={!rendered} title={t("Writes the plan, the per-feature C++, the AI prompt and the scan report into the mod's own folder")}><Icon name="file" size={16} />{t("Save plan to the mod folder")}</button>{/if}
    </div>

    {#if error}<div class="error"><Icon name="warn" size={16} /><div><strong>{t("The scan failed.")}</strong> {error}<br /><span class="muted">{t("Check the folder still exists and that Studio can read it. Details are in Settings, Studio log.")}</span></div></div>{/if}

    {#if store.scan}
      {#if !store.advanced && stats.files > 0 && findings.length}
        {@const total = stats.inCdal + stats.missing.length + stats.gone.length}
        <div class="card section summary">
          <div class="row"><StateIcon state={stats.inCdal === total ? "ok" : "info"} /><span>{tn("{found} of {n} game addresses your mod uses are in CDAL.", total, { found: stats.inCdal })}</span></div>
          {#if stats.missing.length}<div class="row"><StateIcon state="warn" /><span>{tn("{n} aren't in CDAL yet. See below.", stats.missing.length)}</span></div>{/if}
          {#if stats.gone.length}<div class="row"><StateIcon state="fail" /><span>{tn("{n} are gone from the game. See below.", stats.gone.length)}</span></div>{/if}
          {#if stats.hooks}<div class="row"><StateIcon state="info" /><span>{tn("{n} hook or patch calls move onto CDAL's shared hooks in the port.", stats.hooks)}</span></div>{/if}
          {#if stats.leftOut}<div class="row"><StateIcon state="info" /><span>{tn("Left out {n} blocks your CDAL build doesn't compile (#if 0, or code for the build without CDAL).", stats.leftOut)}</span></div>{/if}
          {#if stats.copies}<div class="row"><StateIcon state="info" /><span>{tn("{n} files are exact copies of other files, so each was read once.", stats.copies)}</span></div>{/if}
          <div class="faint small">{t("Read {n} files in {ms} ms.", { n: stats.files, ms: stats.millis })} <button class="link" onclick={() => store.setAdvanced(true)}>{t("Show every finding (Advanced mode)")}</button></div>
        </div>
      {/if}
      {#if store.advanced}
      <div class="stats">
        <div class="card stat"><div class="v">{stats.files}</div><div class="k">{t("files read in {ms} ms", { ms: stats.millis })}</div></div>
        <div class="card stat"><div class="v">{stats.mapped}</div><div class="k">{t("patterns with a CDAL ID")}</div></div>
        <div class="card stat"><div class="v" style="color:{stats.unmapped ? 'var(--warn)' : 'inherit'}">{stats.unmapped}</div><div class="k">{t("patterns without one")}</div></div>
        <div class="card stat"><div class="v">{stats.values}</div><div class="k">{t("hardcoded addresses")}</div></div>
        <div class="card stat"><div class="v">{stats.hooks}</div><div class="k">{t("hook or patch calls")}</div></div>
        <div class="card stat"><div class="v" style="color:{stats.check ? 'var(--ok)' : 'var(--fail)'}">{stats.check ? t("Yes") : t("No")}</div><div class="k">{t("CrimsonDesert.exe check")}</div></div>
      </div>
      {/if}

      {#if stats.files === 0}
        <div class="card section warnbox">
          <h2>{t("No source files in this folder")}</h2>
          <p class="muted">{t("Studio reads source and config files (.cpp .h .c .rs .cs .lua .ini .json …) and skips bundled libraries (minhook, imgui, external…). Choose the folder that holds the mod's own source, not its built .asi.")}</p>
          <p class="muted">{t("Only have the .asi? The ID request tool finds the addresses a built mod uses by running it in the game:")} <button class="link" onclick={() => api.openUrl("https://github.com/cdal-dev/CDAL/blob/main/docs/guides/REQUEST_IDS.md")}>REQUEST_IDS.md</button>.</p>
          <div><button onclick={choose}><Icon name="folder" size={16} />{t("Choose another folder…")}</button></div>
        </div>
      {:else if !findings.length}
        <div class="card section">
          <h2>{t("Nothing to port found")}</h2>
          <p class="muted">{t("No byte patterns, hardcoded addresses or hook calls in {n} source files. If the mod keeps its patterns in byte arrays, macros or a binary, Studio can't see them: add the IDs to a feature by hand with Add ID. Already on CDAL? Go to", { n: stats.files })} <button class="link" onclick={() => (store.page = "check")}>{t("Check")}</button>.</p>
        </div>
      {/if}
      {#if stats.gone.length}
        {@const names = [...new Set(stats.gone.flatMap((p) => p.retired ?? []))]}
        <div class="card section warnbox">
          <h2>{t("Gone from the game ({n})", { n: stats.gone.length })}</h2>
          {#if store.advanced}
          <p class="muted">{t("These patterns match code the current game no longer has, so these parts of the mod already don't work, with or without CDAL. CDAL retired the matching IDs for that reason: {ids}. Don't port these patterns: move each part to what the retired ID's description names instead. After Next: port it, Check lists each one with the code for the replacement ID, or, where CDAL has none yet, a filled-in request to map the place again.", { ids: names.join(", ") })}</p>
          {:else}
          <p class="muted">{t("The current game no longer has this code, so this part of the mod already doesn't work, with or without CDAL. Don't port it as it is: after you port, Check gives the code for what CDAL uses instead, or a filled-in request to map it again.")}</p>
          {/if}
          <div class="where">{#each stats.gone as p (p.key)}<span class="pill plain mono" title={p.text}>{p.file}:{p.line}</span>{/each}</div>
        </div>
      {/if}
      {#if stats.missing.length}
        <div class="card section warnbox">
          <h2>{t("Not in CDAL yet ({n})", { n: stats.missing.length })}</h2>
          {#if store.advanced}
          <p class="muted">{t("The game still has this code, but CDAL has no ID for it. If other mods could use the address (a well-known function, a singleton, a struct field), request an ID: the request tool finds it and fills in the request. If it's only your mod's (a patch site in the middle of a function), put it in your mod's site pack. Until then the feature keeps its old pattern.")}</p>
          {:else}
          <p class="muted">{t("The game still has this code, but CDAL has no ID for it yet. Ask for one if other mods could use it too, or keep it in your mod's own site pack. If you ask the maintainer to port the mod, they sort this out for you.")}</p>
          {/if}
          <div class="where">{#each stats.missing as p (p.key)}<span class="pill plain mono" title={p.text}>{p.file}:{p.line}</span>{/each}</div>
          <div class="row wrap">
            <button title={t("Starts the SDK's request tool in a PowerShell window: it records every game address your mod uses and fills in the request")} onclick={async () => { if (!store.settings.sdk) { store.toast(t("Choose the unzipped CDAL SDK in Settings first: the request tool is in its tools folder."), "error"); return; } try { await api.startRequestTool(store.settings.sdk); store.toast(t("The request tool started in a PowerShell window. Answer its questions there."), "ok"); } catch (e) { store.toast(String(e), "error"); } }}><Icon name="play" size={15} />{t("Find and request IDs")}</button>
            <button onclick={() => api.openUrl("https://github.com/cdal-dev/CDAL/blob/main/docs/guides/REQUEST_IDS.md")}><Icon name="external" size={15} />{t("How to request an ID")}</button>
            <button onclick={() => api.openUrl("https://github.com/cdal-dev/CDAL/blob/main/docs/guides/PACKS.md")}><Icon name="external" size={15} />{t("How to make a site pack")}</button>
          </div>
        </div>
      {/if}

      <PartsAsk />
      <PortNext {plan} {rendered} />

      {#if store.advanced}
      <div class="split">
        <div class="stack">
          {#each features as f, i (i)}
            <div class="card feat">
              <div class="row">
                <input class="fname" bind:value={f.name} aria-label={t("Feature name")} />
                <button class="ghost small" class:core={f.core} title={t("Core: the mod is pointless without it (the status board marks the mod broken when it's off)")} onclick={() => (f.core = !f.core)}><Icon name="star" size={15} />{f.core ? t("Core") : t("Not core")}</button>
                <button class="ghost small" title={t("Remove this feature (its findings go back to the tray)")} onclick={() => features.splice(i, 1)}><Icon name="trash" size={15} /></button>
              </div>
              <div class="chips">
                {#each idsOf(f) as id}
                  {@const c = chips[id]}
                  <span class="chip {statusClass(c?.status)}" title={c ? `${c.summary} (${c.status ?? t("no value on the newest build")})` : id}>
                    <button class="link" onclick={() => c && store.showId(c.id)}>{id}</button>
                    <button class="x" aria-label={t("Remove {id}", { id })} onclick={() => removeId(f, id)}><Icon name="x" size={12} /></button>
                  </span>
                {/each}
                {#if addFor === i}
                  <span class="adder">
                    <!-- svelte-ignore a11y_autofocus -->
                    <input
                      autofocus
                      bind:value={addQuery}
                      placeholder={t("Search IDs, then Enter…")}
                      onkeydown={(e) => { if (e.key === "Escape") addFor = null; if (e.key === "Enter" && addHits.length) addId(i, addHits[0]); }}
                      onblur={() => setTimeout(() => { if (addFor === i) addFor = null; }, 200)}
                    />
                    {#if addHits.length}
                      <div class="pop card">
                        {#each addHits as h}
                          <button class="hit" onclick={() => addId(i, h)}><span class="kind {h.kind}">{h.kind}</span><span class="grow"><strong>{h.name}</strong><span class="muted small">{h.summary}</span></span></button>
                        {/each}
                      </div>
                    {/if}
                  </span>
                {:else}
                  <button class="small ghost" onclick={() => { addFor = i; addQuery = ""; }}><Icon name="plus" size={14} />{t("Add ID")}</button>
                {/if}
              </div>
              {#if f.findings.length}
                <div class="finds">
                  {#each f.findings as k (k)}
                    {@const x = byKey.get(k)}
                    {#if x}
                      <div class="find">
                        <span class="fk {x.kind}">{x.kind}</span>
                        <div class="grow">
                          <div class="row"><span class="mono small">{x.file}:{x.line}</span>
                            {#if x.kind !== "hook"}
                              {#if x.id || x.alternatives.length}
                                <select class="idsel" value={x.id ?? ""} onchange={(e) => (x.id = (e.currentTarget as HTMLSelectElement).value || null)}>
                                  <option value="">{t("(no ID: request or site pack)")}</option>
                                  {#each [x.id, ...x.alternatives].filter(Boolean) as a}<option value={a}>{a}</option>{/each}
                                </select>
                              {:else}<span class="pill warn">{t("no CDAL ID")}</span>{/if}
                            {/if}
                          </div>
                          <div class="muted small ell" title={x.text}>{x.kind === "hook" ? x.action : x.text}</div>
                        </div>
                        <select class="move" aria-label={t("Move to feature")} value={i} onchange={(e) => moveFinding(k, +(e.currentTarget as HTMLSelectElement).value)}>
                          {#each features as g, j}<option value={j}>{g.name}</option>{/each}
                          <option value={-1}>{t("(take out)")}</option>
                        </select>
                      </div>
                    {/if}
                  {/each}
                </div>
              {/if}
            </div>
          {/each}
          <div class="row"><button onclick={addFeature}><Icon name="plus" size={16} />{t("Add feature")}</button></div>

          {#if loose.length}
            <div class="card section tray">
              <h3>{t("Not in a feature ({n})", { n: loose.length })}</h3>
              {#each loose as x (x.key)}
                <div class="find">
                  <span class="fk {x.kind}">{x.kind}</span>
                  <div class="grow"><span class="mono small">{x.file}:{x.line}</span> <span class="muted small">{x.id ?? x.action}</span></div>
                  <select class="move" value={-1} onchange={(e) => moveFinding(x.key, +(e.currentTarget as HTMLSelectElement).value)}>
                    <option value={-1}>{t("Put in…")}</option>
                    {#each features as g, j}<option value={j}>{g.name}</option>{/each}
                  </select>
                </div>
              {/each}
            </div>
          {/if}
        </div>

        <div class="card out">
          <div class="tabs">
            <button class="tab" class:on={tab === "plan"} onclick={() => (tab = "plan")}>{t("Plan")}</button>
            <button class="tab" class:on={tab === "cpp"} onclick={() => (tab = "cpp")}>{t("C++ per feature")}</button>
            <button class="tab" class:on={tab === "agent"} onclick={() => (tab = "agent")}><Icon name="robot" size={15} /> {t("For your AI agent")}</button>
            <button class="tab" class:on={tab === "scan"} onclick={() => (tab = "scan")}>{t("Scan report")}</button>
            <div class="grow"></div>
            {#if outText}<div style="padding:6px"><CopyButton text={outText} /></div>{/if}
          </div>
          <div class="outbody">
            {#if !rendered}<div class="empty"><span class="spin"></span></div>
            {:else if tab === "plan" || tab === "scan"}<div class="md">{@html markdown(outText)}</div>
            {:else if tab === "agent"}
              <p class="muted" style="margin-bottom:10px">{t("Next: port it, below, makes a copy with this prompt and the plan in it and starts your agent there. To use it by hand, save the plan to the mod folder and paste this into your AI tool opened in that folder.")}</p>
              <pre>{outText}</pre>
            {:else}<pre>{outText}</pre>{/if}
            {#if rendered?.enrollment_errors.length && tab === "plan"}
              <div class="note"><strong>{t("Before you enroll:")}</strong> {rendered.enrollment_errors.join("; ")}</div>
            {/if}
          </div>
        </div>
      </div>
      {/if}
    {:else if busy}
      <div class="card empty"><span class="spin"></span> {t("Scanning {folder}…", { folder: store.project })}</div>
    {/if}
  {/if}
</div>

<style>
  .split { display: grid; grid-template-columns: minmax(min(380px, 100%), 1fr) minmax(min(380px, 100%), 1.1fr); gap: 18px; align-items: start; }
  @media (max-width: 1200px) {
    .split { grid-template-columns: 1fr; }
    .out { position: static; max-height: none; }
  }
  .split > * { min-width: 0; }
  .feat { padding: 14px 16px; display: grid; gap: 10px; min-width: 0; }
  .feat { overflow: hidden; }
  .feat > .row { min-width: 0; }
  .feat > .row > .fname { flex: 1; min-width: 0; width: auto; }
  .feat > .row > button { flex: none; }
  .find { min-width: 0; }
  .find .grow { min-width: 0; }
  .find .grow > .row { flex-wrap: wrap; gap: 6px; }
  .find .mono { word-break: break-all; min-width: 0; }
  .fname { font-weight: 600; font-size: 14px; border-color: transparent; background: transparent; padding: 4px 6px; }
  .fname:hover { border-color: var(--line); }
  .core { color: var(--warn); }
  .chips { display: flex; flex-wrap: wrap; gap: 6px; align-items: center; }
  .chip { display: inline-flex; align-items: center; gap: 2px; font: 12.5px var(--mono); padding: 1px 4px 1px 8px; border-radius: 2px; border: 1px solid var(--line); background: var(--panel-2); }
  .chip.ok { border-left: 2px solid var(--ok); }
  .chip.warn, .chip.fail { border-left: 2px solid var(--warn); }
  .chip :global(.link) { color: var(--text); }
  .x { all: unset; cursor: pointer; padding: 2px 4px; border-radius: 2px; display: inline-grid; color: var(--faint); }
  .x:hover { color: var(--fail); background: var(--fail-soft); }
  .adder { position: relative; min-width: min(220px, 100%); max-width: 100%; }
  .adder input { padding: 4px 9px; font-size: 13px; }
  .pop { position: absolute; z-index: 20; top: 34px; left: 0; width: min(460px, 90vw); max-width: 100%; max-height: 340px; overflow: auto; padding: 4px; }
  .hit { width: 100%; border: none; justify-content: flex-start; text-align: left; background: transparent; }
  .hit .grow { display: grid; }
  .finds { display: grid; gap: 2px; border-top: 1px solid var(--line); padding-top: 6px; }
  .find { display: flex; gap: 10px; align-items: center; padding: 5px 2px; }
  .fk { font: 11px/1 var(--mono); padding: 3px 5px; border-radius: 2px; width: 62px; text-align: center; flex: none; border: 1px solid var(--line); color: var(--muted); }
  
  .small { font-size: 12px; }
  .ell { white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .idsel { width: auto; padding: 2px 6px; font-size: 12px; }
  .move { width: auto; min-width: 120px; max-width: min(190px, 100%); padding: 3px 6px; font-size: 12px; flex: none; }
  .tray h3 { color: var(--muted); }
  .out { position: sticky; top: 0; display: grid; grid-template-rows: auto 1fr; max-height: calc(100vh - 130px); }
  .outbody { overflow: auto; padding: 16px 18px; min-width: 0; }
  .note { margin-top: 12px; color: var(--text); background: var(--warn-soft); border-left: 2px solid var(--warn); padding: 6px 12px; border-radius: 2px; }
  .warnbox { border-left: 2px solid var(--warn); }
  .summary { gap: 6px; }
  .where { display: flex; flex-wrap: wrap; gap: 6px; }
  .error { display: flex; gap: 10px; color: var(--text); background: var(--fail-soft); border-left: 2px solid var(--fail); padding: 8px 12px; border-radius: 2px; }
</style>
