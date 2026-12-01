<script lang="ts">
  // Basic mode's first page: the three plain ways onto CDAL, and one line on game updates. Details are tooltips.
  import Icon from "../lib/Icon.svelte";
  import { api, pickFile, pickFolder } from "../lib/api";
  import { store, PORT_FORM, UPDATES_DOC } from "../lib/store.svelte";
  import { t } from "../lib/i18n.svelte";

  // Failed checks, and the warnings about what is where (two game folders, the SDK or Studio inside the game),
  // which send authors down the wrong path when they stay hidden on Set up.
  const PLACE = ["games", "sdk_in_game", "studio_in_game"];
  const problems = $derived((store.doctor?.checks ?? []).filter((c) => c.state === "fail" || (c.state === "warn" && PLACE.includes(c.id))));

  async function portWith(how: "ai" | "studio") {
    const f = await pickFolder(t("Choose your mod's source folder (the one with its .cpp and .h files)"));
    if (!f) return;
    store.portHow = how;
    await store.port(f);
  }

  async function enroll() {
    const f = await pickFolder(t("Choose your mod's source folder (the one that already uses CDAL)"));
    if (f && (await store.openProject(f))) store.page = "ship";
  }

  function askMaintainer() {
    const name = store.project ? store.modName : "";
    void api.openUrl(name ? `${PORT_FORM}&mod=${encodeURIComponent(name)}` : PORT_FORM);
  }

  async function chooseAsi() {
    const f = await pickFile(t("Choose a built mod (.asi or .dll)"), ["asi", "dll"], store.game);
    if (f) await store.inspect(f);
  }
</script>

<div class="page">
  <div class="page-head">
    <h1>{t("Keep your mod working after game updates")}</h1>
    <p class="lead">{t("On CDAL, your mod keeps working when the game patches. Pick one:")}</p>
  </div>

  {#if problems.length}
    <div class="card section problem row">
      <Icon name="warn" size={16} />
      <span class="grow">{problems.length === 1 ? t("One thing to fix on this PC first: {title}.", { title: problems[0].title }) : t("{n} things to fix on this PC first, starting with {title}.", { n: problems.length, title: problems[0].title })}
        {#if store.doctor?.game}<span class="muted small">{t("Studio checked the game at {folder}.", { folder: store.doctor.game.bin64 })}</span>{/if}</span>
      <button onclick={() => (store.page = "setup")}>{t("Show me")}</button>
    </div>
  {/if}

  <div class="choices">
    <div class="card choice" title={t("Studio reads your source, matches every address to CDAL, and starts Claude Code, Codex, Cursor or VS Code in a copy of your mod with a plan and CDAL's rules.")}>
      <div class="num">1</div>
      <div class="grow">
        <h2>{t("Port it with my AI agent")}</h2>
        <p class="muted">{t("Studio plans the port and starts your AI in a copy of your mod.")}</p>
      </div>
      <button class="primary" onclick={() => portWith("ai")}><Icon name="folder" size={16} />{t("Choose the mod's folder…")}</button>
    </div>

    <div class="card choice" title={t("Share your source (a private link is fine). You get the port back built and tested in game. You stay the author, and nothing is published without your OK. You can also ask on the CDAL Discord server.")}>
      <div class="num">2</div>
      <div class="grow">
        <h2>{t("Ask the CDAL maintainer to port it")}</h2>
        <p class="muted">{t("Share your source in a short form. You get it back tested.")}</p>
      </div>
      <button onclick={askMaintainer}><Icon name="external" size={16} />{t("Open the form")}</button>
    </div>

    <div class="card choice" title={t("After every game patch, the mod status board shows whether your mod still works.")}>
      <div class="num">3</div>
      <div class="grow">
        <h2>{t("Enroll my mod")}</h2>
        <p class="muted">{t("Already on CDAL? The status board then shows it after every patch.")}</p>
      </div>
      <button onclick={enroll}><Icon name="ship" size={16} />{t("Choose the mod's folder…")}</button>
    </div>
  </div>

  <div class="more row wrap">
    <span class="faint">{t("Or:")}</span>
    <button class="link" onclick={() => portWith("studio")}>{t("Port it myself, without AI")}</button>
    <button class="link" onclick={() => (store.page = "scripter")}>{t("Lua & Tweak Packs")}</button>
    <button class="link" onclick={() => (store.page = "start")}>{t("Start a new mod")}</button>
    <button class="link" onclick={chooseAsi}>{t("I only have the .asi")}</button>
  </div>

  {#if store.settings.recent.length}
    <div class="more row wrap">
      <span class="faint">{t("Recent:")}</span>
      {#each store.settings.recent.slice(0, 5) as r}
        <button class="link" title={r} onclick={() => store.port(r)}>{r.split(/[\\/]/).pop()}</button>
      {/each}
    </div>
  {/if}

  <p class="muted small after">{t("After a game update you do nothing; players run")} <span class="mono">Update CDAL.cmd</span>. <button class="link" onclick={() => api.openUrl(UPDATES_DOC)}>{t("The rare exceptions")}</button></p>
</div>

<style>
  .problem { gap: 10px; border-left: 2px solid var(--fail); }
  .problem :global(svg) { color: var(--fail); flex: none; }
  .choices { display: grid; gap: 10px; }
  .choice { display: flex; gap: 14px; align-items: center; padding: 14px 16px; }
  .choice h2 { margin: 0 0 2px; font-size: 14px; }
  .choice p { margin: 0; }
  .choice > button { flex: none; }
  .num { width: 22px; height: 22px; border-radius: var(--radius-sm); border: 1px solid var(--line2); display: grid; place-items: center; font: 500 11px var(--mono); color: var(--muted); flex: none; align-self: flex-start; margin-top: 1px; }
  .more { gap: 14px; font-size: 13px; }
  .after { margin: 4px 0 0; }
  .small { font-size: 12px; }
  @media (max-width: 760px) { .choice { flex-wrap: wrap; } }
</style>
