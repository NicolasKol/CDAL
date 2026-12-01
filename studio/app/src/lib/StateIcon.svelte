<script lang="ts">
  import Icon from "./Icon.svelte";
  import type { State } from "./api";
  let { state }: { state: State } = $props();
</script>

<span class="si {state}" title={state}><Icon name={state} size={14} stroke={2.6} /></span>

<style>
  .si { width: 18px; height: 18px; display: inline-grid; place-items: center; flex: none; }
  .ok { color: var(--ok); }
  .warn { color: var(--warn); }
  .fail { color: var(--fail); }
  .info { color: var(--info); }
</style>
