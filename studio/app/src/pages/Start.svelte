<script lang="ts">
  import Icon from "../lib/Icon.svelte";
  import { api, pickFile, pickFolder, type Created, type Flavor } from "../lib/api";
  import { store } from "../lib/store.svelte";
  import { t } from "../lib/i18n.svelte";

  let flavor = $state<Flavor>("cpp");
  let luaTemplate = $state<"basic" | "panel" | "gameplay" | "tweak_pack" | "visual_flow">("basic");
  let bsxTemplate = $state<"basic" | "hud">("basic");
  let name = $state("");
  let author = $state(store.settings.author ?? "");
  let parent = $state<string | null>(null);
  let created = $state<Created | null>(null);
  let busy = $state(false);
  let error = $state("");

  const flavors: { id: Flavor; title: string; body: string; needs: string }[] = $derived([
    { id: "cpp", title: t("C++ mod (.asi)"), body: t("Hooks and reads through CDAL. The most common kind of Crimson Desert mod."), needs: t("Visual Studio 2022, CMake, the CDAL SDK") },
    { id: "bsx", title: t("BSX plugin (C)"), body: t("BSX loads it, checks its IDs first and sends it game events (frame, save load, equip)."), needs: t("Visual Studio 2022, CMake, the CDAL SDK; players need BSX") },
    { id: "lua", title: t("BSX Lua script"), body: t("No compiler. A folder with script.json and main.lua that BSX Lua runs in a sandbox."), needs: t("A text editor; players need BSX and BSX Lua") },
  ]);

  async function port() {
    const f = await pickFolder(t("Choose your mod's source folder (the one with its .cpp and .h files)"));
    if (f) await store.port(f);
  }

  async function chooseAsi() {
    const f = await pickFile(t("Choose a built mod (.asi or .dll)"), ["asi", "dll"], store.game);
    if (f) await store.inspect(f);
  }
  const statusClass = (s?: string | null) => (s === "verified" || s === "resolved" ? "ok" : s ? "info" : "warn");

  async function create() {
    error = "";
    if (!name.trim()) return (error = t("Give the mod a name first."));
    if (!parent) {
      parent = await pickFolder(t("Choose where to make the project (a folder is made inside it)"));
      if (!parent) return;
    }
    busy = true;
    try {
      created = await api.scaffoldCreate({
        flavor,
        name,
        author,
        parent,
        sdk: store.settings.sdk ?? null,
        template: flavor === "lua" ? luaTemplate : flavor === "bsx" ? bsxTemplate : null,
      });
      if (author && author !== store.settings.author) {
        store.settings.author = author;
        await store.saveSettings();
      }
      await store.openProject(created.folder, name.trim());
      store.toast(t("Made {folder}", { folder: created.folder }));
      if (flavor !== "lua" && !store.settings.sdk)
        store.toast(t("No CDAL SDK folder chosen yet: the build files point at C:/CDAL-SDK. Choose the SDK in Set up, or pass -DCDAL_SDK to cmake."), "error");
    } catch (e) {
      error = String(e);
    } finally {
      busy = false;
    }
  }
</script>

<div class="page">
  <div class="page-head">
    <h1>{t("Start")}</h1>
    <p class="lead">{t("Bring an existing ASI mod over to CDAL, or start a new mod that follows CDAL's rules from the first line.")}</p>
  </div>

  {#if store.inspectBusy}
    <div class="card section"><div class="row"><span class="spin"></span><span class="muted">{t("Reading the mod…")}</span></div></div>
  {:else if store.inspection}
    {@const r = store.inspection}
    <div class="card section inspect">
      <div class="section-title">
        <Icon name={r.uses_cdal ? "ok" : "search"} />
        <h2 class="grow">{r.file}</h2>
        <button class="ghost small" onclick={chooseAsi}>{t("Another .asi…")}</button>
        <button class="ghost small" aria-label={t("Close")} onclick={() => (store.inspection = null)}><Icon name="x" size={14} /></button>
      </div>
      <p class="verdict" class:good={r.uses_cdal}>{r.verdict}</p>
      <div class="facts">
        <span class="faint">{t("Uses CDAL")}</span><span>{r.uses_cdal ? t("Yes, it loads cdal.dll") : t("No")}</span>
        <span class="faint">{t("Hooks with")}</span><span>{r.hook_libraries.length ? r.hook_libraries.join(", ") : r.uses_cdal ? "CDAL" : t("No hook library found by name")}</span>
        <span class="faint">{t("Process check")}</span><span>{r.process_check ? t("Probably: it names CrimsonDesert.exe") : t("No sign of one")}</span>
        <span class="faint">{t("File")}</span><span>{t("{n} KB", { n: Math.max(1, Math.round(r.size / 1024)) })}{r.version ? t(", version {version}", { version: r.version }) : ""}{r.x64 ? "" : t(", 32-bit (the game is 64-bit, so it can't load this)")}{r.pdb ? t(", built as {name}", { name: r.pdb.replace(/\.pdb$/i, "") }) : ""}</span>
        {#if r.imports.length}<span class="faint">{t("Loads")}</span><span class="mono small">{r.imports.join(", ")}</span>{/if}
      </div>
      {#if r.scan.patterns.length}
        <h3>{t("Byte patterns inside ({n})", { n: r.scan.patterns.length })}</h3>
        <div class="pats">
          {#each r.scan.patterns as p}
            <div class="pat">
              <code class="mono small">{p.pattern}</code>
              <div class="row wrap">
                {#if p.matches.length}
                  {#each p.matches.slice(0, 3) as m}
                    <button class="link mono small" title={t("Show this ID")} onclick={() => store.showId(m.id)}>{m.cpp.replace(/^cdal::ids::/, "")}</button>
                    <span class="pill {statusClass(m.status)}">{m.status ?? t("none on {build}", { build: r.scan.latest_build ?? t("this build") })}</span>
                  {/each}
                {:else}
                  <span class="pill plain">{t("no CDAL ID: request one or use a site pack")}</span>
                {/if}
              </div>
            </div>
          {/each}
        </div>
      {/if}
      {#if !r.uses_cdal && r.links.some((l) => /github\.com\/[^/]+\/[^/]+/i.test(l))}
        {@const gh = r.links.find((l) => /github\.com\/[^/]+\/[^/]+/i.test(l))!}
        <div class="row wrap getsrc">
          <button onclick={() => store.fetchAndPort(gh)} disabled={store.fetchBusy}>
            {#if store.fetchBusy}<span class="spin"></span>{t("Downloading…")}{:else}<Icon name="map" size={16} />{t("Get the source and port it")}{/if}
          </button>
          <span class="muted small">{t("Downloads {url} into Documents\\CDAL Studio\\sources and opens it on Map.", { url: gh.replace(/^https?:\/\/(www\.)?/, "") })}</span>
        </div>
      {/if}
      {#if r.links.length}
        <div class="row wrap">
          {#each r.links as l}<button class="small" onclick={() => api.openUrl(l).catch((e) => store.toast(String(e), "error"))}><Icon name="external" size={14} />{l.replace(/^https?:\/\/(www\.)?/, "")}</button>{/each}
        </div>
      {/if}
      {#if r.next_steps.length}
        <h3>{t("What to do next")}</h3>
        <ol>{#each r.next_steps as s}<li>{s}</li>{/each}</ol>
      {/if}
    </div>
  {/if}

  <div class="two">
    <div class="card section door">
      <div class="badge"><Icon name="map" size={22} /></div>
      <h2>{t("Port my existing mod")}</h2>
      <p class="muted">{t("Studio reads your source (nothing is changed), finds every byte pattern, hardcoded address and hook, and matches them to CDAL IDs. You get a plan, code for each feature, and a prompt for your AI coding agent.")}</p>
      <ul class="muted">
        <li>{t("No game files or Python needed.")}</li>
        <li>{t("Works on C++, C, Rust, C# and Lua sources.")}</li>
        <li>{t("Tip: drag the folder onto this window.")}</li>
      </ul>
      <div class="row wrap">
        <button class="primary" onclick={port}><Icon name="folder" size={16} />{t("Choose the mod's source folder…")}</button>
        <button onclick={chooseAsi} title={t("See what a built mod uses, and where its source may be")}><Icon name="search" size={16} />{t("Only have the .asi?")}</button>
      </div>
      {#if store.settings.recent.length}
        <div class="recent">
          <span class="faint">{t("Recent:")}</span>
          {#each store.settings.recent.slice(0, 6) as r}
            <button class="link" title={r} onclick={() => store.port(r)}>{r.split(/[\\/]/).pop()}</button>
          {/each}
        </div>
      {/if}
    </div>

    <div class="card section door">
      <div class="badge"><Icon name="wand" size={22} /></div>
      <h2>{t("Make a new mod")}</h2>
      <div class="flavors">
        {#each flavors as f}
          <button class="flavor" class:on={flavor === f.id} onclick={() => (flavor = f.id)}>
            <strong>{f.title}</strong>
            <span class="muted">{f.body}</span>
            <span class="faint needs">{t("Needs: {list}", { list: f.needs })}</span>
          </button>
        {/each}
      </div>
      {#if flavor === "bsx"}
        <div class="row">
          <span class="muted small">{t("Template")}</span>
          <button class="pill" class:ok={bsxTemplate === "basic"} class:plain={bsxTemplate !== "basic"} onclick={() => (bsxTemplate = "basic")}>{t("Basic")}</button>
          <button class="pill" class:ok={bsxTemplate === "hud"} class:plain={bsxTemplate !== "hud"} onclick={() => (bsxTemplate = "hud")}>{t("Overlay HUD")}</button>
        </div>
      {/if}
      {#if flavor === "lua"}
        <div class="row wrap">
          <span class="muted small">{t("Template")}</span>
          <button class="pill" class:ok={luaTemplate === "basic"} class:plain={luaTemplate !== "basic"} onclick={() => (luaTemplate = "basic")}>{t("Basic")}</button>
          <button class="pill" class:ok={luaTemplate === "panel"} class:plain={luaTemplate !== "panel"} onclick={() => (luaTemplate = "panel")}>{t("Overlay panel")}</button>
          <button class="pill" class:ok={luaTemplate === "gameplay"} class:plain={luaTemplate !== "gameplay"} onclick={() => (luaTemplate = "gameplay")}>{t("Gameplay tweaks")}</button>
          <button class="pill" class:ok={luaTemplate === "tweak_pack"} class:plain={luaTemplate !== "tweak_pack"} onclick={() => (luaTemplate = "tweak_pack")}>{t("Tweak pack (no code)")}</button>
          <button class="pill" class:ok={luaTemplate === "visual_flow"} class:plain={luaTemplate !== "visual_flow"} onclick={() => (luaTemplate = "visual_flow")}>{t("Visual Flow")}</button>
        </div>
        <span class="faint small">
          {luaTemplate === "tweak_pack"
            ? t("Sliders and toggles in tweaks.json; no Lua needed.")
            : luaTemplate === "visual_flow"
              ? t("Visual rules that generate main.lua.")
              : t("Starter main.lua to edit in Scripter.")}
        </span>
      {/if}
      <div class="row wrap">
        <label class="grow">{t("Mod name")}<input bind:value={name} placeholder={t("Fast Travel Anywhere")} onkeydown={(e) => e.key === "Enter" && create()} /></label>
        <label class="grow">{t("Your name or handle")}<input bind:value={author} placeholder={t("as on Nexus Mods")} /></label>
      </div>
      <div class="row wrap">
        <span class="muted grow small" class:mono={!!parent}>{parent ? parent : t("You'll choose where the project goes when you press Create.")}</span>
        <button class="ghost small" onclick={async () => (parent = await pickFolder(t("Choose where to make the project")))}>{t("Change…")}</button>
      </div>
      {#if error}<div class="error"><Icon name="warn" size={16} />{error}</div>{/if}
      <div><button onclick={create} disabled={busy}>{#if busy}<span class="spin"></span>{/if}{t("Create project")}</button></div>
    </div>
  </div>

  {#if created}
    <div class="card section">
      <div class="row wrap"><Icon name="ok" /><h2 class="grow">{t("Made {folder}", { folder: created.folder })}</h2>
        <button onclick={() => api.openFolder(created!.folder).catch((e) => store.toast(String(e), "error"))}><Icon name="folder" size={16} />{t("Open folder")}</button>
        {#if flavor === "lua"}<button class="primary" onclick={() => (store.page = "scripter")}><Icon name="code" size={16} />{t("Edit in Scripter")}</button>{/if}
        <button onclick={() => (store.page = "check")}>{t("Check it")}</button>
      </div>
      <div class="row wrap">{#each created.files as f}<span class="pill plain mono">{f}</span>{/each}</div>
      <ol>{#each created.next_steps as s}<li>{s}</li>{/each}</ol>
    </div>
  {/if}
</div>

<style>
  .inspect h3 { margin: 6px 0 0; font-size: 14px; }
  .verdict { margin: 0; font-size: 14px; }
  .verdict.good { color: var(--ok); }
  .facts { display: grid; grid-template-columns: max-content 1fr; gap: 4px 16px; align-items: baseline; }
  .facts > span { min-width: 0; overflow-wrap: anywhere; }
  .pats { display: grid; gap: 8px; }
  .pat { display: grid; gap: 4px; padding: 8px 10px; border: 1px solid var(--line); border-radius: 2px; background: var(--side); }
  .pat code { overflow-wrap: anywhere; }
  .two { display: grid; grid-template-columns: 1fr 1fr; gap: 18px; }
  @media (max-width: 1100px) { .two { grid-template-columns: 1fr; } }
  .door { align-content: start; padding: 16px 18px; }
  .door ul { margin: 0; padding-left: 18px; }
  .badge { display: flex; color: var(--muted); }
  .flavors { display: grid; gap: 8px; }
  .flavor { display: grid; gap: 2px; text-align: left; padding: 8px 12px; border-radius: 2px; background: var(--panel); border-left: 2px solid transparent; }
  .flavor.on { border-color: var(--line2); border-left-color: var(--text); background: var(--sel); }
  .needs { font-size: 12px; }
  .recent { display: flex; gap: 10px; flex-wrap: wrap; font-size: 13px; }
  .small { font-size: 12px; }
  .error { display: flex; gap: 8px; align-items: flex-start; color: var(--text); background: var(--fail-soft); border-left: 2px solid var(--fail); padding: 8px 12px; border-radius: 2px; }
  ol { margin: 0; padding-left: 20px; }
</style>
