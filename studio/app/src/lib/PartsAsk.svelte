<script lang="ts">
  // "Your mod loads X. Where is its source?": a mod that carries or loads another program is two mods. With the
  // other program's source, Studio copies it into the port's copy (parts/<name>) and the agent ports both in one
  // job; without it, that part stays off and Check says so (PORTING.md recipe 12).
  import Icon from "./Icon.svelte";
  import { pickFolder, type BinaryHit } from "./api";
  import { store } from "./store.svelte";
  import { t } from "./i18n.svelte";

  const programs = $derived.by(() => {
    const out = new Map<string, { name: string; at: string[] }>();
    for (const b of (store.scan?.report.binaries ?? []) as BinaryHit[]) {
      if (b.kind === "pin" || b.kind === "other_mod" || !b.name) continue;
      const k = b.name.toLowerCase();
      const at = b.line ? `${b.file}:${b.line}` : b.file;
      const e = out.get(k);
      if (e) e.at.push(at);
      else out.set(k, { name: b.name, at: [at] });
    }
    return [...out.values()];
  });
  const pins = $derived((store.scan?.report.binaries ?? []).filter((b) => b.kind === "pin" || b.kind === "other_mod"));

  async function choose(name: string) {
    const f = await pickFolder(t("Choose the folder with the source of {name}", { name }));
    if (f) store.mapParts = { ...store.mapParts, [name]: f };
  }
</script>

{#if programs.length || pins.length}
<div class="card section parts">
  <h2>{t("Your mod has more than one part")}</h2>
  <p class="muted">{t("Another program that ships with your mod is a mod of its own. It needs porting too, from its own source, or it stays off. Studio can't port a built file.")}</p>
  {#each programs as p (p.name)}
    {@const src = store.mapParts[p.name]}
    <div class="part">
      <div><strong class="mono">{p.name}</strong> <span class="faint small">{p.at.slice(0, 3).join(", ")}</span></div>
      <div class="row wrap">
        <span class="grow muted">{src === undefined ? t("Where is its source?") : src ? t("Source: {folder}. The port copies it into parts/ and ports both.", { folder: src }) : t("No source: this part stays off, and Check lists it.")}</span>
        <button onclick={() => choose(p.name)}><Icon name="folder" size={15} />{t("Choose folder…")}</button>
        <button class:on={src === ""} onclick={() => (store.mapParts = { ...store.mapParts, [p.name]: "" })}>{t("I don't have it")}</button>
      </div>
    </div>
  {/each}
  {#if pins.length}
    <p class="muted"><Icon name="warn" size={14} /> {t("The mod also checks the game exe's version or writes into another mod. The port removes that; it would stop on every game update.")}</p>
  {/if}
</div>
{/if}

<style>
  .parts { display: grid; gap: 10px; border-left: 2px solid var(--warn); }
  .part { display: grid; gap: 6px; padding-top: 8px; border-top: 1px solid var(--line); }
  .small { font-size: 12px; }
  button.on { background: var(--sel); }
</style>
