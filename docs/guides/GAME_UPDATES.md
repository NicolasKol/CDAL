# What happens when the game updates

**Players update CDAL's data; mod authors on CDAL do nothing.**

Mods ask CDAL for permanent IDs (such as `WorldSystem::sInstance`) instead of hardcoding addresses. After a game patch, CDAL's database updates once and every mod keeps working.

## For players

1. Install CDAL once ([Install CDAL](QUICKSTART.md#install-cdal)); never per mod.
2. Right after a patch, mods still load: missing features switch off safely while the rest keep working.
3. Close the game and run `bin64\CDAL\Update CDAL.cmd` ([details](QUICKSTART.md#after-a-game-patch)).
4. If data isn't ready yet, it shows the stage (checking, publishing, or not started); #updates on Discord announces releases ([messages](QUICKSTART.md#when-theres-no-data-for-your-game-version-yet)).
5. No mod or CDAL reinstall needed.

For hands-free checks every two hours, run `bin64\CDAL\Keep CDAL updated.cmd` once ([automatic updates](QUICKSTART.md#automatic-updates)).

CDAL ships exact data for the newest three builds and scans older ones at startup (slightly slower, some extra features off). Only upgrade CDAL itself when a mod page requires it (`Update CDAL.cmd` prompts before installing, [how](QUICKSTART.md#installing-a-newer-cdal-release)).

Check mod and patch progress on [CDAL & BSX Hub](https://cdal-dev.github.io/status/), Discord `#mod-status`, or [mods.md](../reference/mods.md). The Hub's **Enrolled Mods** tab shows per-feature build compatibility and active update status.

## What to expect on Patch Day

Patch Day prioritizes safety over speed, so updates often arrive in stages:

1. **Initial update:** Automated matching resolves most IDs quickly and ships once reviewed, restoring most mod features via `Update CDAL.cmd`.
2. **Quarantined (`none`) IDs take longer:** If a patch rewrites a function, shifts struct layouts, changes calling conventions, or alters protected code, broken IDs stay quarantined (`none`) instead of being guessed, keeping mods stable while disabling only that feature.
3. **Follow-up updates & BSX checks:** Remaining IDs return as maintainers and contributors verify them, and BSX events stay gated until checked on the new build. Re-run `Update CDAL.cmd` (or use `Keep CDAL updated.cmd`) for follow-ups.
4. **Retired IDs:** Rarely, removed or repurposed sites (`changed meaning`) are retired and given a replacement.

Want to help? See [Helping on Patch Day](../../CONTRIBUTING.md#helping-on-patch-day).

## For mod authors

### What you do: nothing

If your mod resolves game addresses through CDAL IDs:

1. Do not rebuild, re-upload, or edit code. IDs stay constant; CDAL's database provides the new addresses.
2. Immediately after a patch, CDAL signature-scans most addresses at startup and cleanly disables only unfound features, logging why.
3. Once the automated patch check is reviewed and published, players run `Update CDAL.cmd` and disabled features come back.
4. [Enrolled](ENROLL.md) mods update automatically on the status board and mention you on Discord if you provided your user ID. (Unenrolled CDAL mods still keep working identically.)

### When you do have something to do

| Case | What you do |
|---|---|
| Your mod uses a [site pack](PACKS.md) | Re-run the pack tool on the new build and ship updated pack files ([step 6](PACKS.md#6-after-every-game-update)); CDAL scans them in the meantime. |
| The game removed a feature's code | Rare: CDAL retires that ID and names the replacement. Update that feature (CDAL Studio's Check step shows how). |
| Custom data files or unindexed struct offsets | Not covered by CDAL; verify manually as before. |
| Adopting newer CDAL features | Bump "Requires CDAL" on your mod page ([What to ship](MOD_AUTHORS.md#what-to-ship)). |

### Not on CDAL yet?

Follow [Moving your .asi mod onto CDAL](PORTING_GUIDE.md):

- **AI coding agent:** [Using an AI coding agent](MOD_AUTHORS.md#using-an-ai-coding-agent) or [CDAL Studio](STUDIO.md).
- **Maintainer port:** [We can port it for you](MOD_AUTHORS.md#we-can-port-it-for-you).
- **Manual port:** [docs/agents/PORTING.md](../agents/PORTING.md) plus CDAL Studio setup.

Then [enroll it](ENROLL.md).
