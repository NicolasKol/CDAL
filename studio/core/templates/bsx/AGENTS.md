# For AI coding agents

This C BSX plugin ("{{NAME}}") is built on CDAL and BSX (`bsx/include/bsx/bsx.h`). Before changing it, read `AGENTS.md` and `bsx/README.md` in the CDAL SDK (or https://github.com/cdal-dev/CDAL/blob/main/bsx/README.md):

- BSX checks the game process, calls `cdal::init()`, and loads this plugin only if every ID in `needs[]` (using `CDAL_ID_<Area>_<Name>` from `cdal/ids.h`) resolves on the running game build.
- Keep `bsx_plugin_query()` and `bsx_plugin_load()` in `src/plugin.c`, use `bsx->log(...)` for status/errors, and handle optional `bsx->subscribe(...)` or `cdal/hooks.h` failures gracefully without crashing.
- Never hardcode game addresses, RVAs, or byte patterns; look up CDAL IDs in `docs/reference/ids.md` and hook game code only through CDAL (`cdal/hooks.h` with owner `"{{NAME}}"`).
- Check your work with `cdal-studio check .`.
