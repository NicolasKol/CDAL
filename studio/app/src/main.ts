import { mount } from "svelte";
// The brand fonts, bundled (SIL OFL 1.1), never loaded from the network. Same imports as the Command Center.
import "@fontsource/hanken-grotesk/400.css";
import "@fontsource/hanken-grotesk/500.css";
import "@fontsource/hanken-grotesk/600.css";
import "@fontsource/martian-mono/400.css";
import "@fontsource/martian-mono/500.css";
import "./app.css";
import App from "./App.svelte";
import { logEvent } from "./lib/api";

// Anything that goes wrong in the window ends up in studio.log too (Settings, Studio log).
window.addEventListener("error", (e) => logEvent("error", `window: ${e.message} at ${e.filename}:${e.lineno}`));
window.addEventListener("unhandledrejection", (e) => logEvent("error", `unhandled: ${e.reason instanceof Error ? e.reason.message : String(e.reason)}`));

export default mount(App, { target: document.getElementById("app")! });
