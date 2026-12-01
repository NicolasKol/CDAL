<script lang="ts">
  import Icon from "./Icon.svelte";
  import { copy } from "./api";
  import { t } from "./i18n.svelte";
  let { text, label, small = true }: { text: string | (() => string); label?: string; small?: boolean } = $props();
  let done = $state(false);
  async function go() {
    await copy(typeof text === "function" ? text() : text);
    done = true;
    setTimeout(() => (done = false), 1200);
  }
</script>

<button class:small onclick={go} title={t("Copy to the clipboard")}>
  <Icon name={done ? "ok" : "copy"} size={14} />{done ? t("Copied") : label ?? t("Copy")}
</button>
