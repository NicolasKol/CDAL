<script lang="ts">
  // "Next: port it": the two ways from a mapped mod to a ported one. Both work in a copy next to the mod
  // (<name>-cdal), so the author's folder never changes.
  import Icon from "./Icon.svelte";
  import { api, copy, pickFolder, type Agent, type Plan, type Rendered } from "./api";
  import { store, PORT_FORM } from "./store.svelte";
  import { t, tn } from "./i18n.svelte";

  let { plan, rendered }: { plan: Plan; rendered: Rendered | null } = $props();

  // Home's choice picks the way this opens on; the author can switch here.
  const how = $derived(store.portHow);
  let agents = $state<Agent[] | null>(null);
  let busy = $state("");
  let error = $state("");
  // A copy Studio made already (it has cdal-port-plan.json): nothing to start, the to-do list is on Check.
  let isCopy = $state<boolean | null>(null);
  let copyFor = "";

  $effect(() => {
    if (agents === null) api.portAgents().then((a) => (agents = a)).catch(() => (agents = []));
  });
  $effect(() => {
    const p = store.project;
    if (!p || p === copyFor) return;
    copyFor = p;
    isCopy = null;
    api.join(p, "cdal-port-plan.json").then(api.exists).then((x) => (isCopy = x)).catch(() => (isCopy = false));
  });

  const sdk = $derived(store.settings.sdk ?? "");
  const source = $derived(store.project ?? "");

  async function chooseSdk() {
    const f = await pickFolder(t("Choose the unzipped CDAL SDK folder"), store.settings.sdk);
    if (!f) return;
    store.settings.sdk = f;
    await store.saveSettings();
  }

  // Check follows the copy from here on, and shows what happened at the top.
  async function openCopy(folder: string, note: string, agentWindow: string | null = null) {
    store.portNote = note;
    if (await store.openProject(folder, store.modName)) {
      store.agentWindow = agentWindow;
      store.page = "check";
    }
  }

  function skippedNote(skipped?: string[]): string {
    if (!skipped?.length) return "";
    const items = skipped.length > 5 ? `${skipped.slice(0, 5).join(", ")}…` : skipped.join(", ");
    return t("Skipped {n} symlink or unreadable item(s) when copying: {items}.", { n: skipped.length, items });
  }

  async function withAgent(a: Agent | null) {
    error = "";
    busy = a?.id ?? "copy";
    try {
      // An editor gets the prompt on the clipboard, ready to paste into its AI chat.
      if (rendered && (!a || !a.terminal)) await copy(rendered.agent_prompt);
      const r = await api.portWithAgent(source, plan, a?.id ?? "");
      const next =
        r.how === "terminal" ? t("{agent} started in its own window, titled \"CDAL port\" (look for it on the taskbar). The port happens there: answer the agent's questions in that window. It can take a while. Studio's part is done; Check only follows the copy.", { agent: r.agent })
        : r.how === "editor" ? t("{agent} opened the copy. Paste the prompt (it's on your clipboard) into its AI chat in agent mode.", { agent: r.agent })
        : r.how === "missing" ? t("{agent} isn't installed on this PC: open the copy in your AI tool and give it the prompt.", { agent: r.agent })
        : r.how === "failed" ? t("{error}. Open the copy in your AI tool and give it the prompt.", { error: r.error })
        : t("Open the copy in your AI tool and give it the prompt (it's in cdal-agent-prompt.txt).");
      const warn = skippedNote(r.skipped);
      await openCopy(r.folder, [t("Made a copy to port in: {folder} ({n} files).", { folder: r.folder, n: r.files }), next, warn].filter(Boolean).join(" "), r.how === "terminal" ? r.agent : null);
    } catch (e) {
      error = String(e);
    } finally {
      busy = "";
    }
  }

  async function letStudio() {
    error = "";
    busy = "studio";
    try {
      const r = await api.portSetup(source, plan);
      const did = r.steps.filter((x) => x.done).map((x) => x.title);
      const todo = r.steps.filter((x) => !x.done).length;
      const warn = skippedNote(r.skipped);
      await openCopy(r.folder, [t("Studio set up a copy to port in: {folder}. Done: {steps}.", { folder: r.folder, steps: did.join("; ") }),
        todo ? tn("{n} set-up steps it couldn't do are first in the list.", todo) : "", t("Your original folder is unchanged."), warn].filter(Boolean).join(" "));
    } catch (e) {
      error = String(e);
    } finally {
      busy = "";
    }
  }

  const first = $derived(agents?.find((a) => a.terminal) ?? null);
</script>

{#if isCopy}
<div class="card section portnext">
  <h2>{t("This is the copy Studio made to port in")}</h2>
  <p class="muted">{t("Its to-do list and the Done-means checks are on Check, which looks again each time you save.")}</p>
  <div class="row"><button class="primary" onclick={() => (store.page = "check")}>{t("Go to Check")} <Icon name="start" size={15} /></button></div>
</div>
{:else}
<div class="card section portnext">
  <div class="section-title">
    <h2 class="grow">{t("Next: port it")}</h2>
    <div class="seg" role="tablist">
      <button class:on={how === "ai"} onclick={() => (store.portHow = "ai")}><Icon name="robot" size={15} />{t("With an AI agent")}</button>
      <button class:on={how === "studio"} onclick={() => (store.portHow = "studio")}><Icon name="file" size={15} />{t("Without one")}</button>
      <button class:on={how === "ask"} onclick={() => (store.portHow = "ask")}><Icon name="external" size={15} />{t("Ask the maintainer")}</button>
    </div>
  </div>
  {#if how !== "ask"}
  <p class="muted">{t("Studio works in a copy next to your mod, {folder}, so your own folder doesn't change. Check then follows the copy.", { folder: `${source.split(/[\\/]/).pop()}-cdal` })}</p>
  {/if}

  {#if !sdk && how !== "ask"}
    <div class="sdk row wrap">
      <Icon name="warn" size={16} />
      <span class="grow">{how === "ai" ? t("Choose the CDAL SDK folder first: the prompt tells the agent where AGENTS.md and the headers are.") : t("Choose the CDAL SDK folder first: the build needs its include and lib folders.")} {t("Download CDAL-SDK-<version>.zip from the CDAL releases and unzip it.")}</span>
      <button onclick={chooseSdk}><Icon name="folder" size={15} />{t("Choose SDK folder…")}</button>
    </div>
  {/if}

  {#if how === "ask"}
    <p>{t("The CDAL maintainer ports it for you: fill in the short form and share your source (a private link is fine). You get the port back as a pull request or a zip, built and tested in game, with the CDAL version it needs. You stay the author, and nothing is published without your OK.")}</p>
    <div class="row wrap">
      <button class="primary" onclick={() => api.openUrl(`${PORT_FORM}&mod=${encodeURIComponent(store.modName || "")}`)}><Icon name="external" size={15} />{t("Open the Port my mod form")}</button>
      <span class="muted small">{t("Not on GitHub? Ask on the CDAL Discord server instead.")}</span>
    </div>
  {:else if how === "ai"}
    <p>{t("The agent reads the plan and the rules, ports every feature, builds it and tells you what's left. You answer its questions and test in the game.")}</p>
    {#if agents === null}
      <p class="muted"><span class="spin"></span> {t("Looking for AI agents on this PC…")}</p>
    {:else}
      <div class="row wrap">
        {#each agents as a (a.id)}
          <button class:primary={a === first} disabled={!!busy || !rendered} onclick={() => withAgent(a)} title={a.terminal ? t("Starts {agent} in a new window in the copy, with the prompt", { agent: a.name }) : t("Opens the copy in {agent} and puts the prompt on your clipboard", { agent: a.name })}>
            {#if busy === a.id}<span class="spin"></span>{:else}<Icon name="robot" size={15} />{/if}{a.terminal ? t("Port it with {agent}", { agent: a.name }) : t("Open in {agent}", { agent: a.name })}
          </button>
        {/each}
        <button disabled={!!busy || !rendered} onclick={() => withAgent(null)} title={t("Makes the copy with the plan and the prompt in it, and copies the prompt")}>
          {#if busy === "copy"}<span class="spin"></span>{:else}<Icon name="copy" size={15} />{/if}{t("Another AI: make the copy and copy the prompt")}
        </button>
      </div>
      {#if !agents.length}
        <p class="muted small">{t("No Claude Code, Codex, Cursor or VS Code found on this PC. Any AI that can edit files works: make the copy, open it in your tool and paste the prompt.")} <button class="link" onclick={() => api.openUrl("https://code.claude.com/docs/en/setup")}>{t("Install Claude Code")}</button></p>
      {:else}
        <p class="muted small">{t("Claude Code and Codex start in a new window with the prompt. Cursor and VS Code open the copy with the prompt on your clipboard: paste it into their AI chat in agent mode. Other AIs: use the last button.")}</p>
      {/if}
    {/if}
  {:else}
    <p>{t("Studio does the parts that have one right answer, then lists only what needs you:")}</p>
    <ul class="did">
      <li>{t("Adds cdal_port.cpp: the process check, cdal::init(), a require() that logs why a feature is off, and a log file.")}</li>
      <li>{t("Makes the process check the first line of DllMain.")}</li>
      <li>{t("Adds CDAL to the build (CMake or Visual Studio).")}</li>
      <li>{t("Finds which pattern each hook gets its address from, and writes the CDAL code for that hook.")}</li>
    </ul>
    <p class="muted">{t("What's left is moving each hook: paste the code Studio gives you in place of the old call and delete the old pattern. The list ticks itself off as you save.")}</p>
    <div class="row wrap">
      <button class="primary" disabled={!!busy || !sdk} onclick={letStudio}>{#if busy === "studio"}<span class="spin"></span>{:else}<Icon name="start" size={15} />{/if}{t("Set it up for me")}</button>
    </div>
  {/if}
  {#if error}<div class="error"><Icon name="warn" size={16} /><div>{error}</div></div>{/if}
</div>
{/if}

<style>
  .portnext { display: grid; gap: 10px; }
  .seg { display: inline-flex; border: 1px solid var(--line2); border-radius: var(--radius-sm); overflow: hidden; }
  .seg button { border: none; border-radius: 0; background: transparent; }
  .seg button + button { border-left: 1px solid var(--line2); }
  .seg button.on { background: var(--sel); color: var(--text); }
  .sdk { gap: 10px; padding: 8px 12px; border-left: 2px solid var(--warn); background: var(--surface); }
  .did { margin: 0; padding-left: 20px; display: grid; gap: 3px; }
  .small { font-size: 12px; }
  .error { display: flex; gap: 8px; color: var(--text); border-left: 2px solid var(--fail); padding: 8px 12px; background: var(--surface); }
</style>
