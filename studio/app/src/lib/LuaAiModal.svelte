<script lang="ts">
  import CopyButton from "./CopyButton.svelte";
  import Icon from "./Icon.svelte";
  import { api, copy, type Agent } from "./api";
  import { t } from "./i18n.svelte";

  let {
    open,
    folder,
    onClose,
    onLaunched,
  }: {
    open: boolean;
    folder: string | null;
    onClose: () => void;
    onLaunched?: (note: string) => void | Promise<void>;
  } = $props();

  const QUICK_GOALS = [
    "Add an F10 overlay panel with checkbox/slider controls saved cleanly to settings.ini",
    "Add a pinned mini HUD readout that hides automatically on World Map, menus, and cutscenes",
    "Add a configurable hotkey toggle with toast notification and Hot Reload cleanup in on_unload()",
    "Add an automatic low-HP healing check using lib/kit.lua and game.request.use_item",
    "Audit and fix any manifest, API, tier, or file-size check warnings cleanly",
  ];

  let goal = $state("");
  let prompt = $state("");
  let agents = $state<Agent[] | null>(null);
  let busy = $state("");
  let error = $state("");
  let statusMsg = $state("");
  let showPrompt = $state(false);
  let goalInput = $state<HTMLTextAreaElement | null>(null);
  let reqSeq = 0;

  async function refreshPrompt() {
    if (!folder) {
      prompt = "";
      return;
    }
    const seq = ++reqSeq;
    try {
      const p = await api.scripterAgentPrompt(folder, goal);
      if (seq === reqSeq) prompt = p;
    } catch (e) {
      if (seq === reqSeq) error = String(e);
    }
  }

  $effect(() => {
    if (open) {
      error = "";
      statusMsg = "";
      if (agents === null) {
        api.portAgents().then((a) => (agents = a)).catch(() => (agents = []));
      }
      void refreshPrompt();
      queueMicrotask(() => goalInput?.focus());
    }
  });

  $effect(() => {
    if (open && folder) {
      void goal;
      void refreshPrompt();
    }
  });

  async function runAgent(a: Agent | null) {
    if (!folder) return;
    error = "";
    statusMsg = "";
    busy = a?.id ?? "copy";
    try {
      const p = prompt || (await api.scripterAgentPrompt(folder, goal));
      if (!a || !a.terminal) await copy(p);
      const r = await api.scripterWithAgent(folder, goal, a?.id ?? "");
      const msg =
        r.how === "terminal"
          ? t("Started {agent} in its own terminal window with data/cdal-agent-prompt.txt. When it finishes, click Check, Test Offline, or Hot Reload in Scripter.", { agent: r.agent })
          : r.how === "editor"
            ? t("Opened {folder} in {agent}. The prompt is on your clipboard and saved in data/cdal-agent-prompt.txt; paste it into AI chat.", { agent: r.agent, folder: r.folder })
            : r.how === "failed"
              ? `${r.error} (data/cdal-agent-prompt.txt saved + prompt copied).`
              : t("Saved prompt to data/cdal-agent-prompt.txt and copied it to your clipboard.");
      statusMsg = msg;
      await onLaunched?.(msg);
    } catch (e) {
      error = String(e);
    } finally {
      busy = "";
    }
  }
</script>

{#if open}
  <div class="modal-backdrop" role="presentation" onclick={onClose}>
    <div
      class="modal card"
      role="dialog"
      aria-modal="true"
      tabindex="-1"
      onclick={(e) => e.stopPropagation()}
      onkeydown={(e) => e.key === "Escape" && onClose()}
    >
      <div class="row between">
        <span class="row">
          <Icon name="robot" size={16} />
          <h3>{t("Build or Edit with AI Agent")}</h3>
        </span>
        <button class="ghost" aria-label={t("Close")} onclick={onClose}><Icon name="x" size={14} /></button>
      </div>

      <p class="small muted">
        {t("Describe what you want in plain English. Studio writes the BSX Lua rules, .luarc.json types, and current folder state into data/cdal-agent-prompt.txt and hands off to your coding agent (with Studio MCP tools ready).")}
      </p>

      <label class="col gap6">
        <span class="small"><strong>{t("What should this mod do?")}</strong></span>
        <textarea
          bind:this={goalInput}
          bind:value={goal}
          rows="4"
          placeholder={t("e.g. Add a hotkey toggle for 2x attack speed in combat and show a subtle corner HUD indicator when active...")}
        ></textarea>
      </label>

      <div class="col gap6">
        <span class="tiny muted">{t("Quick goal presets:")}</span>
        <div class="chip-row">
          {#each QUICK_GOALS as q}
            <button
              type="button"
              class="pill plain tiny"
              onclick={() => (goal = goal.trim() ? `${goal.trim()}\n- ${q}` : q)}
            >+ {q}</button>
          {/each}
        </div>
      </div>

      <div class="row between wrap">
        <button type="button" class="mini-btn" onclick={() => (showPrompt = !showPrompt)}>
          <Icon name="code" size={12} /> {showPrompt ? t("Hide Prompt") : t("Preview Prompt")}
        </button>
        {#if prompt}
          <CopyButton text={prompt} />
        {/if}
      </div>

      {#if showPrompt && prompt}
        <pre class="mono prompt-box">{prompt}</pre>
      {/if}

      {#if error}
        <div class="banner fail small">{error}</div>
      {/if}
      {#if statusMsg}
        <div class="banner ok small">{statusMsg}</div>
      {/if}

      <div class="col gap6">
        <span class="tiny muted">{t("Start AI agent in {folder}:", { folder: folder ?? "" })}</span>
        <div class="row wrap">
          {#if agents}
            {#each agents as a (a.id)}
              <button class="primary" disabled={!!busy || !folder} onclick={() => void runAgent(a)}>
                <Icon name={a.terminal ? "robot" : "code"} size={14} />
                {busy === a.id ? t("Starting…") : a.name}
              </button>
            {/each}
          {/if}
          <button disabled={!!busy || !folder} onclick={() => void runAgent(null)}>
            <Icon name="copy" size={14} />
            {busy === "copy" ? t("Saving…") : t("Save & Copy Prompt Only")}
          </button>
          <button onclick={onClose}>{t("Close")}</button>
        </div>
      </div>
    </div>
  </div>
{/if}

<style>
  .modal-backdrop {
    position: fixed;
    inset: 0;
    background: rgba(0, 0, 0, 0.58);
    z-index: 85;
    display: grid;
    place-items: center;
    padding: 20px;
  }
  .modal {
    width: min(760px, 100%);
    max-height: calc(100vh - 40px);
    overflow: auto;
    display: grid;
    gap: 12px;
    padding: 16px 18px;
  }
  .modal h3 { margin: 0; font-size: 15px; }
  textarea {
    width: 100%;
    resize: vertical;
    font-size: 12.5px;
    line-height: 1.45;
  }
  .chip-row { display: flex; flex-wrap: wrap; gap: 6px; }
  .chip-row .pill { cursor: pointer; text-align: left; }
  .prompt-box {
    max-height: 220px;
    overflow: auto;
    font-size: 11px;
    line-height: 1.42;
    background: var(--bg);
    border: 1px solid var(--line);
    border-radius: var(--radius-sm);
    padding: 8px 10px;
    margin: 0;
    white-space: pre-wrap;
    word-break: break-word;
  }
  .banner {
    padding: 8px 10px;
    border-radius: var(--radius-sm);
    border: 1px solid var(--line);
    background: var(--surface);
  }
  .banner.ok { border-color: var(--ok); }
  .banner.fail { border-color: var(--fail); color: var(--fail); }
  .col { display: grid; }
  .gap6 { gap: 6px; }
</style>
