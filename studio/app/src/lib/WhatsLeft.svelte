<script lang="ts">
  // The port's verdict and "What's left", one action per line (check.rs builds the list). Check shows it at the
  // top; Ship shows it again, with ready text for the mod page and a tick box before a partly ported mod ships.
  import Icon from "./Icon.svelte";
  import StateIcon from "./StateIcon.svelte";
  import CopyButton from "./CopyButton.svelte";
  import { api, type CheckReport } from "./api";
  import { t, tn } from "./i18n.svelte";

  let { report, ship = false, known = $bindable(false) }: { report: CheckReport; ship?: boolean; known?: boolean } = $props();

  const title = $derived(
    report.verdict === "fully" ? t("Fully ported")
      : report.verdict === "not" ? t("Not ported yet")
      : tn("Partly ported: {n} things left", report.left.length),
  );
  // For the mod page: which features are off, in words players read.
  const modPage = $derived(
    [t("Known limits in this version:"),
      ...report.left.filter((l) => l.feature).map((l) => `- ${t("{feature} is off until CDAL can find what it needs on the newest game version.", { feature: l.feature })}`),
      ...(report.left.some((l) => l.kind === "part") ? [`- ${t("A part of the mod that isn't ported to CDAL yet is off.")}`] : [])].join("\n"),
  );
</script>

<div class="card section verdict {report.verdict}">
  <div class="section-title">
    <StateIcon state={report.verdict === "fully" ? "ok" : report.verdict === "not" ? "info" : "warn"} />
    <h2 class="grow">{title}</h2>
  </div>
  {#if report.verdict === "not"}
    <p class="muted">{t("Studio finds no CDAL code in this folder yet. Port it from Map, then come back.")}</p>
  {:else if report.left.length}
    <ol>
      {#each report.left as l, i (i)}
        <li>
          <span>{l.text}</span>
          {#if l.url}<button class="link" onclick={() => api.openUrl(l.url)}>{t("Request it")}</button>{/if}
          {#if l.at.length}<span class="ats">{#each l.at.slice(0, 4) as a}<span class="pill plain mono">{a}</span>{/each}</span>{/if}
        </li>
      {/each}
    </ol>
  {:else}
    <p class="muted">{t("Every feature has what it needs on the newest game build. Test it in game, then enroll it.")}</p>
  {/if}
  {#if ship && report.verdict === "partly"}
    <div class="row wrap"><span class="muted grow">{t("For your mod page, so players know what's off:")}</span><CopyButton text={modPage} /></div>
    <pre>{modPage}</pre>
    <label class="tick"><input type="checkbox" bind:checked={known} />{t("I know these parts are off, and I'll say so on the mod page.")}</label>
  {/if}
</div>

<style>
  .verdict { border-left: 2px solid var(--warn); display: grid; gap: 8px; }
  .verdict.fully { border-left-color: var(--ok); }
  .verdict.not { border-left-color: var(--info); }
  ol { margin: 0; padding-left: 22px; display: grid; gap: 6px; }
  .ats { display: inline-flex; flex-wrap: wrap; gap: 6px; margin-left: 6px; }
  .tick { display: flex; gap: 8px; align-items: center; }
  .tick input { width: auto; }
  pre { margin: 0; white-space: pre-wrap; }
</style>
