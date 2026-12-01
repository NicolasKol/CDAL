# For AI coding agents

This mod is built on CDAL. Before changing it, read `AGENTS.md` in the CDAL SDK (or
https://github.com/cdal-dev/CDAL/blob/main/AGENTS.md) and follow its rules: no game addresses or byte patterns
in this code, one `cdal::require()` per feature, hooks only through `cdal/hooks.hpp` with owner "{{NAME}}".
Look IDs up in the SDK's `docs/reference/ids.md`. Check your work with `cdal-studio check .` and report AGENTS.md's
"Done means" checklist.
