<script lang="ts">
  import Icon from "../lib/Icon.svelte";
  import CopyButton from "../lib/CopyButton.svelte";
  import WhatsLeft from "../lib/WhatsLeft.svelte";
  import { api, copy, pickSave, saveZipFile, type Enrollment, type ExportOutcome, type Mod } from "../lib/api";
  import { store, DISCORD_INVITE, ENROLL_FORM, UPDATES_DOC } from "../lib/store.svelte";
  import { around, t } from "../lib/i18n.svelte";

  // The source first: once the mod is ported, its require() calls are the features. load() falls back to the
  // Map plan, and says so, while the source has none yet. (Basic mode has no switch between the two.)
  let from = $state<"source" | "plan">("source");
  let mod = $state<Mod | null>(null);
  let result = $state<Enrollment | null>(null);
  let error = $state("");
  let loadedFor = $state("");
  let luaExport = $state<ExportOutcome | null>(null);
  let luaExporting = $state(false);
  async function exportLuaNexusZip() {
    if (!store.project) return;
    const baseName = store.project.replace(/[\\/]+$/, "").split(/[\\/]/).pop() || "bsx-mod";
    const outPath = await saveZipFile(t("Export Vortex / MO2 .zip"), `${baseName}.zip`);
    if (!outPath) return;
    luaExporting = true;
    try {
      luaExport = await api.scripterExportZip(store.project, outPath, "bin64_root");
      store.toast(t("Exported {file} ({count} files)", { file: luaExport.zip_path, count: luaExport.files_packed }));
    } catch (e) {
      store.toast(String(e), "error");
    } finally {
      luaExporting = false;
    }
  }
  // A partly ported mod ships only once the author ticks that they know what's off.
  let known = $state(false);
  $effect(() => { void store.project; known = false; });
  const partly = $derived(store.check?.verdict === "partly");
  const hasOff = $derived(!!store.check?.left.some((l) => l.feature || l.kind === "part" || l.kind === "pack" || l.mod_page_note));
  const blocked = $derived(partly && !known);
  $effect(() => {
    // Ship shows Check's verdict: check now if Check hasn't run on this folder.
    const p = store.project;
    if (p && store.checkFor !== p) {
      store.checkFor = p;
      api.check(p).then((r) => { if (store.project === p) store.check = r; }).catch(() => {});
    }
  });

  async function load() {
    error = "";
    loadedFor = `${from}:${store.project}`; // set first: a failure must not retry itself in a loop
    try {
      if (from === "plan" && store.plan) {
        const p = store.plan;
        mod = { name: store.modName || p.mod_name, author: store.settings.author ?? "", nexus: "", discord: "", features: p.features.filter((f) => f.ids.length).map((f) => ({ name: f.name, ids: f.ids, core: f.core })) };
      } else if (store.project) {
        const e = await api.enrollFromSource(store.project, store.modName, store.settings.author ?? "");
        mod = { ...e.mod, nexus: e.mod.nexus ?? "", discord: e.mod.discord ?? "" };
        // Nothing ported yet, but Map has a plan: use it, and say so.
        if (!e.mod.features.length && store.plan && from === "source") {
          from = "plan";
          store.toast(t("No require() calls in the source yet, so this uses the features from {tab}.", { tab }));
          return;
        }
      }
      // The links typed earlier in this session come back.
      if (mod && store.shipLinks.project === store.project) {
        mod.nexus = store.shipLinks.nexus;
        mod.discord = store.shipLinks.discord;
      }
    } catch (e) {
      error = String(e);
    }
  }
  $effect(() => {
    if (store.project && loadedFor !== `${from}:${store.project}`) void load();
  });

  $effect(() => {
    if (mod && store.project) store.shipLinks = { project: store.project, nexus: mod.nexus ?? "", discord: mod.discord ?? "" };
  });

  // Re-check the file after every edit (only the newest answer counts).
  let seq = 0;
  $effect(() => {
    const m = mod ? ($state.snapshot(mod) as Mod) : null;
    if (!m) return;
    const mine = ++seq;
    api.enrollRender(m).then((r) => { if (mine === seq) result = r; }).catch((e) => (error = String(e)));
  });

  async function saveFile() {
    if (blocked) return;
    if (!result) return;
    const p = await pickSave(t("Save the enrollment file"), `${result.key}.json`, "json");
    if (!p) return;
    try {
      await api.writeText(p, result.text);
      store.toast(t("Saved {file}", { file: p }));
    } catch (e) {
      store.toast(t("Couldn't save: {error}", { error: String(e) }), "error");
    }
  }
  // Opens the Enroll a mod form with the file filled in, and puts the file on the clipboard too in case
  // the browser drops a long link.
  async function sendWithForm() {
    if (blocked) return;
    if (!result || !mod) return;
    const q = (k: string, v: string) => (v ? `&${k}=${encodeURIComponent(v)}` : "");
    let url = `${ENROLL_FORM}${q("nexus", mod.nexus ?? "")}${q("discord", mod.discord ?? "")}`;
    if (url.length + result.text.length * 3 < 7000) url += q("file", result.text);
    try {
      await copy(result.text);
      await api.openUrl(url);
      store.toast(t("The form is open in your browser, and the file is on your clipboard: if \"Your mod's file\" is empty, paste it there. Then press Submit."));
    } catch (e) {
      store.toast(t("Couldn't open the form: {error}", { error: String(e) }), "error");
    }
  }
  // The usual way: the one-line code on the clipboard, pasted into the "Enroll my mod" form in #mod-status.
  async function sendWithDiscord() {
    if (blocked) return;
    if (!result?.code) return;
    try {
      await copy(result.code);
      await api.openUrl(DISCORD_INVITE);
      store.toast(t("The enrollment code is on your clipboard. In #mod-status, click Enroll my mod and paste it into the form."));
    } catch (e) {
      store.toast(t("Couldn't open Discord: {error}", { error: String(e) }), "error");
    }
  }
  // Basic mode shows the current game build only; Advanced every build CDAL knows.
  const tab = $derived(store.advanced ? t("Map") : t("Port"));
  const statuses = $derived(!result ? [] : store.advanced ? result.statuses : result.statuses.slice(-1));
  const pill = (s: string) => (s === "ok" ? "ok" : s === "partly" ? "warn" : "fail");
  const words: Record<string, string> = $derived({ ok: t("keeps working"), partly: t("some features off"), broken: t("broken") });
  // The how-to for the optional Discord user ID is a tooltip, not a paragraph.
  const discordHelp = $derived(t("Discord, User Settings, Advanced, turn on Developer Mode; then right-click your name and Copy User ID."));
  const discordLabel = $derived(t("Discord user ID, for a mention when the status changes (optional)"));
</script>

<div class="page">
  <div class="page-head">
    <h1>{store.advanced ? t("Ship") : t("Enroll")}</h1>
    {#if store.advanced}
    <p class="lead">{t("Enroll the mod so players see its status after every game patch: on the CDAL mod status board, in the repository's mods.md and, if you add your Discord user ID, with a mention when your mod's status changes. Then test it in game.")}</p>
    {:else}
    <p class="lead">{t("Enroll once. After every game patch, the status board shows whether your mod still works.")}</p>
    {/if}
  </div>

  {#if !store.project}
    <div class="card empty">
      {t("Open a mod first.")}
      <button class="link" onclick={() => (store.page = store.advanced ? "start" : "home")}>{store.advanced ? t("Start") : t("Home")}</button>
    </div>
  {:else}
    {#if store.check && (store.check.verdict !== "fully" || (store.check.notes?.length ?? 0) > 0)}<WhatsLeft report={store.check} ship bind:known />{/if}
    <div class="card section">
      <div class="section-title">
        <h2 class="grow">{t("1. The enrollment file")}</h2>
        {#if store.advanced}<div class="seg">
          <button class:on={from === "source"} onclick={() => (from = "source")} title={t("Read the require() calls in your source, as the enroll tool does")}>{t("From the source")}</button>
          <button class:on={from === "plan"} onclick={() => (from = "plan")} disabled={!store.plan} title={store.plan ? t("Use the features from Map") : t("Map the mod first")}>{t("From the Map plan")}</button>
        </div>{/if}
      </div>
      {#if error}<div class="error"><Icon name="warn" size={16} /><div>{error}{#if from === "source"}<br /><span class="muted">{t("No require() calls yet? Port the mod first, or use the {tab} plan.", { tab })}</span>{/if}</div></div>{/if}
      {#if mod}
        <div class="grid">
          <label>{t("Mod name, as players know it")}<input bind:value={mod.name} /></label>
          <label>{t("Your name or handle, as on Nexus Mods")}<input bind:value={mod.author} /></label>
          <label>{t("Nexus Mods page (optional)")}<input bind:value={mod.nexus} placeholder="https://www.nexusmods.com/crimsondesert/mods/1234" /></label>
          {#if store.advanced}<label title={discordHelp}>{discordLabel}<input bind:value={mod.discord} placeholder={t("17 to 20 digits")} /></label>{/if}
        </div>
        {#if !store.advanced}
          <details class="more-options">
            <summary>{t("More options")}</summary>
            <label title={discordHelp}>{discordLabel}<input bind:value={mod.discord} placeholder={t("17 to 20 digits")} /></label>
          </details>
        {/if}
        {#if !mod.features.length}
          <div class="error"><Icon name="warn" size={16} /><div>{from === "source"
            ? t("No features in the source yet. Studio looks for cdal::require({...}) calls and CDAL_ID_ arrays, the same as the enroll tool. Port the code first, or use the {tab} plan.", { tab })
            : t("No feature in the {tab} plan has an ID yet. Add IDs to the features on {tab}.", { tab })}</div></div>
        {/if}
        <div class="tbl-wrap">
          <table>
            <thead><tr><th>{t("Feature (shown to players)")}</th><th>{t("Core")}</th><th>{t("CDAL IDs")}</th></tr></thead>
            <tbody>
              {#each mod.features as f}
                <tr>
                  <td><input bind:value={f.name} /></td>
                  <td><input type="checkbox" style="width:auto" bind:checked={f.core} title={t("The mod is pointless without it")} /></td>
                  <td class="mono small">{f.ids.join(", ")}</td>
                </tr>
              {/each}
            </tbody>
          </table>
        </div>
      {/if}
    </div>

    {#if result}
      <div class="card section">
        <h2>{store.advanced ? t("2. Status on every game build") : t("2. Status on the current game build")}</h2>
        <div class="builds">
          {#each statuses as s}
            <div class="b">
              <span class="pill {pill(s.status)}">{words[s.status]}</span>
              <span class="mono small">{s.build}</span>
              {#if s.off.length}<span class="faint small">{t("off: {features}", { features: s.off.map((o) => o.feature).join(", ") })}</span>{/if}
            </div>
          {/each}
        </div>
      </div>

      <div class="card section">
        <div class="section-title">
          <h2 class="grow">{t("3. Send it")}</h2>
          {#if store.advanced}<CopyButton text={result.text} label={t("Copy JSON")} />{/if}
          <button class:primary={store.advanced || !result.code} onclick={saveFile} disabled={result.errors.length > 0 || blocked}><Icon name="file" size={16} />{t("Save {file}…", { file: `${result.key}.json` })}</button>
          {#if store.check?.flavor === "lua"}
            <button onclick={exportLuaNexusZip} disabled={luaExporting}><Icon name="ship" size={16} />{t("Export Nexus .zip")}</button>
          {/if}
          {#if store.advanced && result.code && !blocked}<CopyButton text={result.code} label={t("Copy enrollment code")} />{/if}
          {#if !store.advanced && result.code}<button class="primary" disabled={blocked} onclick={sendWithDiscord}><Icon name="external" size={16} />{t("Copy the enrollment code and open Discord")}</button>{/if}
        </div>
        {#if blocked}<p class="muted"><Icon name="warn" size={14} /> {hasOff ? t("Some parts of this mod are off: tick the box at the top first.") : t("Some checks still need attention: tick the box at the top first.")}</p>{/if}
        {#if result.errors.length}
          <div class="error"><Icon name="warn" size={16} /><div><strong>{t("Fix these first:")}</strong><ul>{#each result.errors as e}<li>{e}</li>{/each}</ul></div></div>
        {/if}
        {#if store.advanced}
        {@const [a, b] = around(t("Paste the enrollment code into Enroll my mod in #mod-status on Discord, send the file with the {form}, or add it to the CDAL repository as {file} in a pull request. Enroll again whenever a feature's IDs change."), "form")}
        {@const [b1, b2] = around(b, "file")}
        <pre>{result.text}</pre>
        <p class="muted">{a}<button class="link" onclick={sendWithForm}>{t("Enroll a mod form")}</button>{b1}<code>{result.file}</code>{b2}</p>
        {:else}
        {#if result.code}
        {@const [a, b] = around(t("In #mod-status, click Enroll my mod and paste the code. Or {link}."), "link")}
        <p class="muted">{a}<button class="link" onclick={sendWithForm}>{t("use the GitHub form")}</button>{b}</p>
        {:else if !result.errors.length}
        {@const [a, b] = around(t("This mod is too big for the Discord form. Save the file and paste it into the {link}, or send it to the maintainer in #porting-help."), "link")}
        <p class="muted">{a}<button class="link" onclick={sendWithForm}>{t("Enroll a mod form on GitHub")}</button>{b}</p>
        {/if}
        {/if}
      </div>
    {/if}

    {#if store.advanced}
    {@const [live1, live2] = around(t("Open the {link} here, then start the game from Steam."), "link")}
    {@const [upd1, upd2] = around(t("You only do something if your mod has its own site pack, or the game deleted code it uses: {link}."), "link")}
    <div class="card section">
      <h2>{t("4. Test in game")}</h2>
      <ol>
        <li>{t("Build the mod and copy it into the game ({where}).", { where: store.plan || store.project ? t("bin64 for an .asi, BSX\\plugins for a BSX plugin, BSX\\scripts for a Lua script") : "bin64" })}</li>
        <li>{live1}<button class="link" onclick={() => (store.page = "log")}>{t("Live log")}</button>{live2}</li>
        <li>{t("Load a save and use every feature once. Each hook should show with owner \"{owner}\"; a red \"refused\" line names the reason, or the other mod on a conflict.", { owner: mod?.name || store.modName || t("your mod") })}</li>
        <li>{t("Check your mod's own log says every feature is on. A feature that's off names the missing ID: that's expected on a build where the ID has no value.")}</li>
      </ol>
    </div>
    <div class="card section">
      <h2>{t("After a game update")}</h2>
      <ul class="after">
        <li><strong>{t("You:")}</strong> {t("nothing. CDAL is updated for the new game version, and your mod uses it as it is. No rebuild, no new upload.")}</li>
        <li><strong>{t("Players:")}</strong> {t("keep CDAL installed, and after a game patch run Update CDAL.cmd in bin64\\CDAL.")}</li>
        <li><strong>{t("The status board")}</strong> {t("shows your mod's status on the new build as soon as CDAL has checked it, and messages you if it changes.")}</li>
      </ul>
      <p class="muted small">{upd1}<button class="link" onclick={() => api.openUrl(UPDATES_DOC)}>{t("What happens when the game updates")}</button>{upd2}</p>
    </div>
    {/if}

  {/if}
</div>

<style>
  .grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(min(260px, 100%), 1fr)); gap: 12px; }
  .small { font-size: 12px; }
  .builds { display: grid; gap: 6px; }
  .b { display: flex; flex-wrap: wrap; gap: 12px; align-items: center; }
  .error { display: flex; gap: 8px; color: var(--text); background: var(--fail-soft); border-left: 2px solid var(--fail); padding: 8px 12px; border-radius: 2px; }
  .error ul { margin: 4px 0 0; padding-left: 18px; }
  .more-options { margin-top: 10px; }
  .more-options summary { cursor: pointer; color: var(--muted); font-size: 12px; }
  .more-options label { display: block; margin-top: 8px; max-width: min(420px, 100%); }
  .after { margin: 0; padding-left: 18px; display: grid; gap: 4px; }
  ol { margin: 0; padding-left: 20px; display: grid; gap: 5px; }
  td input { padding: 4px 8px; min-width: 140px; }
  td input[type="checkbox"] { min-width: 0; }
</style>
