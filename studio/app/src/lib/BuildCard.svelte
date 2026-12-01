<script lang="ts">
  // Build the port and put it into the game: the two steps after Check that authors used to do by hand.
  import Icon from "./Icon.svelte";
  import { api, type BuildResult, type Installed } from "./api";
  import { store } from "./store.svelte";
  import { t } from "./i18n.svelte";

  let { primary = false }: { primary?: boolean } = $props();

  let building = $state(false);
  let installing = $state(false);
  let result = $state<BuildResult | null>(null);
  let installed = $state<Installed | null>(null);
  let error = $state("");
  let showLog = $state(false);
  let builtFor = $state("");

  const bin64 = $derived(store.game);
  const output = $derived(result?.ok ? result.outputs[0] ?? null : null);
  const fileName = (p: string) => p.split(/[\\/]/).pop() ?? p;

  // A result is for one folder: opening another mod starts over.
  $effect(() => {
    if (store.project !== builtFor) {
      result = null;
      installed = null;
      error = "";
    }
  });

  async function buildIt() {
    if (!store.project || building) return;
    const folder = store.project;
    building = true;
    error = "";
    installed = null;
    showLog = false;
    try {
      const r = await api.buildMod(folder);
      if (store.project !== folder) return;
      builtFor = folder;
      result = r;
      if (!r.ok) showLog = !r.errors.length;
      else if (!r.outputs.length) error = t("The build finished but Studio found no .asi or .dll it made. Look in the build folder.");
    } catch (e) {
      builtFor = folder;
      error = String(e);
    } finally {
      building = false;
    }
  }

  async function installIt() {
    if (!output || !bin64 || installing) return;
    installing = true;
    error = "";
    try {
      installed = await api.installMod(output, bin64);
      store.toast(t("{file} is in the game.", { file: fileName(installed.path) }), "ok");
    } catch (e) {
      error = String(e);
    } finally {
      installing = false;
    }
  }
</script>

<div class="card section">
  <div class="section-title">
    <h2 class="grow">{t("Build it and put it in the game")}</h2>
    <button class:primary={primary && !output} onclick={buildIt} disabled={building || !store.project}>
      {#if building}<span class="spin"></span>{t("Building…")}{:else}<Icon name="code" size={16} />{result ? t("Build again") : t("Build")}{/if}
    </button>
  </div>
  <p class="muted">{t("Studio builds the mod (Release, x64) with Visual Studio's CMake or MSBuild, then copies ASI mods to bin64 and BSX plugins to BSX\\plugins. A different file of the same name there is kept in bin64\\CDAL\\backup\\mods.")}</p>

  {#if error}<div class="error"><Icon name="warn" size={16} /><div>{error}</div></div>{/if}

  {#if result && !result.ok}
    <div class="error"><Icon name="warn" size={16} /><div class="grow">
      <strong>{t("The build failed.")}</strong>
      {#if result.errors.length}<ul class="errs">{#each result.errors as e}<li class="mono">{e}</li>{/each}</ul>{/if}
    </div></div>
  {/if}

  {#if output}
    <div class="row wrap built">
      <Icon name="ok" size={16} />
      <span class="grow">{t("Built {file} with {tool}.", { file: fileName(output), tool: result?.tool === "cmake" ? "CMake" : "MSBuild" })}</span>
      {#if bin64}
        <button class="primary" onclick={installIt} disabled={installing}>{#if installing}<span class="spin"></span>{:else}<Icon name="play" size={16} />{/if}{t("Put it in the game")}</button>
      {:else}
        <span class="faint">{t("Studio didn't find the game: choose it on Set up.")}</span>
      {/if}
    </div>
  {/if}

  {#if installed}
    <div class="note">
      <p>{t("In the game as {path}.", { path: installed.path })}{#if installed.backup} {t("The file that was there is kept as {path}.", { path: installed.backup })}{/if}</p>
      <ol>
        <li>{t("If the old version of your mod has another file name, take it out of bin64.")}</li>
        <li>{t("Open the Live log, then start the game from Steam, load a save and use every feature once.")}</li>
      </ol>
      <button onclick={() => (store.page = "log")}><Icon name="log" size={16} />{t("Open the Live log")}</button>
    </div>
  {/if}

  {#if result}
    <div class="row wrap foot">
      <button class="link" onclick={() => (showLog = !showLog)}>{showLog ? t("Hide the build output") : t("Show the build output")}</button>
      {#if output}<button class="link" onclick={() => api.openFolder(output)}>{t("Open the build folder")}</button>{/if}
    </div>
    {#if showLog}<pre class="log">{result.commands.map((c) => "> " + c).join("\n")}{"\n"}{result.log.join("\n")}</pre>{/if}
  {/if}
</div>

<style>
  .error { display: flex; gap: 8px; color: var(--text); background: var(--fail-soft); border-left: 2px solid var(--fail); padding: 8px 12px; border-radius: 2px; overflow-wrap: anywhere; }
  .errs { margin: 6px 0 0; padding-left: 18px; font-size: 12px; display: grid; gap: 2px; }
  .built { gap: 10px; align-items: center; }
  .built > :global(svg) { color: var(--ok); flex: none; }
  .note { border-left: 2px solid var(--ok); padding: 4px 12px; overflow-wrap: anywhere; }
  .note p { margin: 0 0 6px; }
  .note ol { margin: 0 0 10px; padding-left: 20px; display: grid; gap: 2px; }
  .foot { gap: 14px; font-size: 12.5px; }
  .log { max-height: 280px; overflow: auto; font: 11.5px var(--mono); background: var(--surface); padding: 8px 10px; border-radius: var(--radius-sm); white-space: pre-wrap; overflow-wrap: anywhere; margin: 0; }
</style>
