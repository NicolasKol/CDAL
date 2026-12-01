# Stamina costs and regeneration: five-build offline contract

**Not safe at one site:** keep `game.rules.stamina_cost_scale(factor)`
unavailable. This is research and IDs only. It adds no BSX Lua
host implementation, policy setting, stat write, request or gameplay claim.

**Checked** means inspected instructions in the specified supplied binary,
including the callers and addresses below. **Inferred** identifies an
interpretation or proposed design requiring further evidence. The checked
paths are witnesses, not an exhaustive inventory of stamina-consuming actions.
Finding an equivalent native function on five builds does not establish that
an old ASI installs or behaves correctly on those builds.

## Inputs and reproduction

Game addresses below are hexadecimal **RVAs**, not VAs. All five images have
preferred base `140000000`; add the actual module base for a runtime address.
Member offsets are marked separately. Mod addresses are RVAs in that ASI.
All input images and mods were read only; no process was opened or launched.

| Build | Authorized image | PE timestamp | SizeOfImage |
|---|---|---|---|
| 2976 | `2976.cddump` | `6AB28F00` | `173AB000` |
| 3392 | `1.0.0.3392.cddump` | `6AE2C6A6` | `1435A000` |
| 3424 | `1.0.0.3424.exe` | `6AE387F2` | `145B9000` |
| 3446 | `1.0.0.3446.exe` | `6AE46DD0` | `14268000` |
| 3460 | `1.0.0.3460.exe` | `6AE58024` | `13EE0000` |

The 3392 executable was not available; its memory dump was used. The mapping scripts, disassembly and address witnesses were produced outside the repository with the repository PE reader and Capstone.

`prove_ids.py` checks all signature variants against each image, rejects
ambiguous successful matches and compares every result with `db/builds`.
The new IDs have **30 checked ID/build pairs**. Short parser signatures also
matched unrelated record readers and were rejected; the final recipes include
the signed amount and following modifier-key reads. No ordinal match selection
or assumed address displacement between builds is used.

CDAL's capability and Lua-gap tables supplied the first leads. Their earlier
title/string-based leads are superseded only where the binary witnesses below supply stronger evidence.

## What the supplied mods actually change

This section is **checked in the named ASI**, with native correspondence in
the later tables. Configuration labels describe mod intent; they do not prove
the game's actor identity, stat-number meaning or thread contract.

| Mod / inspected file | Checked stamina-related mechanism | Boundary |
|---|---|---|
| Stamina Master 3549 / file 16863, `StaminaMaster.asi` | ASI `6520-6751` walks skill rows and both lists at `A8`/`C8`; selects entries by u16 `+2`; reads signed amount `+8` and rate flag `+4`. Negative entries use the configured use, continuous or mount percentage; positive entries are changed only for its mount-classified rows, using the mount-regeneration percentage. Integer multiply/divide by 100 truncates toward zero at `66CC-66EF`; `66FD` calls the guarded write helper. | Global definition writes, not a controlled-player hook. The byte `SkillInfo+34 == 1` is the mod's mount selector; the 2976 parser names that member `_applyType`. That byte is not an actor ownership test. The mod's old row layout must not be transplanted to later builds. |
| Player Status Modifier 2356 / file 15811, `player-status-modifier.asi` | Installer `F5D0` installs a paired native reader-rate / immediate-delta group. Callbacks `10390` and `10330` replace saved R11 and RBX respectively. `11A90`, especially `11CAF-11D35`, selects consumption versus healing multiplier by sign, checks finite/nonnegative multiplier, multiplies in double and converts to signed i64 with endpoint bounds. Mount helper `1B7F0` can replace a selected negative amount with zero. | Reader-rate adjustment is inside 157; immediate cost adjustment is inside 223. It changes an evaluated net rate as well as immediate deltas, not a single classified cost operand. Discovery/role caches and mount checks are mod heuristics, not proof that a native target is the currently controlled player. Other health/stat-write fallback hooks remain separate. |
| Player Status Modifier 52 / file 5042, `player-status-modifier.asi` | Stat-write helper `BAD0` computes requested-current, applies configured consumption/heal scaling and bounds the replacement current. Its `6F10` stamina-net callback reaches `B960`; at `BA57-BA65` the selected mount's negative rate delta is **negated**, not merely zeroed. It assumes numeric type `11` hex. | This older variant is not equivalent to 2356's paired rate/cost implementation. Final-current replacement sees recovery and materialization as well as spending; negating a contribution is not a safe cost-scale policy. |
| Real infinite Horse Stamina 2365 / files 16274 and 16275 | The ASIs validate fixed old-build bytes at `E68B5C` and install a breakpoint at `E68F09`. VEH `1580` reads Windows CONTEXT R12 (`+D8`) and R14 (`+E8`), requires their difference `230`, and checks a numeric record fingerprint. The all-stats variant accepts byte `record+26` in `0F..12` with u16 `+28 == byte+20`, maximum 5000, zero at `+10`, 1000 at `+18`, kind byte `+25 == 3`, and current no greater than maximum. It writes `record+0 = maximum` and CONTEXT RDX (`+88`) = maximum at `1662/1665`. Speed-only narrows the type/key to `0F/2F`, writing at `1660/1663`. | The native enclosing function reads actor values into a separate presentation record and invokes a virtual notification. These writes are **not** to the stat container or StatEntry. Actual infinite native stamina and horse ownership are unproved; the title is not evidence. The corresponding later comparison uses different registers and a different notification ABI. |
| Be Hungry 806 / file 16185, `hunger_system.asi` | Installer `31D0` installs stat discovery, immediate-delta (`C6F0`) and stat-write (`CEA0`) observers. It explicitly leaves the stamina-net hook disabled. Its worker `7320` tracks observed stamina decreases with reload/entry-change baseline resets. Fatigue maximum adjustment `4920` saves the observed maximum, writes entry `+18` at `49E0`, clamps `+8` when needed, and briefly changes/restores current at `49FF-4A0C`. | Hunger/fatigue accumulation, maximum changes, healing-item heuristics and the mod's own save files are different operations from scaling native costs. A decrease alone does not identify a cost or prove that it happened to the controlled actor. The matrix's file 15912 is an older sample; this inspection used 16185. |
| Crimson Survival 3442 / file 16235, `ShengCunHeLengQue.asi` | Installer `1FD70` targets 47 at `17ADCC0`, the 157 epilogue at `17B4193`, and the 79 protected body at `C7EFDEB`. Discovery callback `20EE0` caches guarded identity/entry information. `21260` overwrites the evaluated value output; `21890` substitutes the pending SetCurrent value. Their helper `21390` rechecks a copied entry range; `21D40` selects enabled types `0/16/17` hex and, after range/overflow checks, returns maximum plus bonus (`+18 + +20` of the native entry). | Refilling an evaluated/pending value is not changing just a cost. The supplied mod uses type `16` hex for its stamina setting, unlike 52's `11`; neither is a universal stamina enum. Guarded reads and cached identities do not provide native lifetime ownership. Horse matching is an additional heuristic. |

**Checked in Stamina Master:** its StatusInfo search compares u32 `row+54`
with `C08A2354` at ASI `6479`, then takes u16 `row+14` at `64AD` for resource
matching. That establishes the mod's selector mechanism on its expected
layout, not the contents of every live definition table. Startup/retry and
verification run on its own worker; there is no controlled-actor comparison
around the definition writes. Its supplied guide requires restart for changed
settings. Safe definition restoration, foreign-writer handling and cache
generation are not established by this inspection.

**Calling threads:** ASI installation workers and a VEH are visible mechanisms;
the hooks execute on whichever thread reaches the native site. No supplied
offline image establishes the runtime thread ID, FRAME affinity, reentrancy
or cross-thread ordering. Those properties remain **unverified on all five**.

## Existing IDs reused

No existing name was duplicated. Reuse 10/17/47/77/79/89/157/223/283/290 and
297-299; their full contracts remain in [the catalog](../reference/ids.md) and
[stat-system map](STAT_SYSTEM.md). In particular, 77's stamina-specific name
is historical: it adds a signed **rate delta** for a selected stat. It is not
an instantaneous stamina-cost function. ID 17 is inside 77, not a new site.
Retired 13 and old-build-only 139 are not promoted back to portable hooks.

| Existing native entry / ID | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| ApplyStatDelta / 10 | `17AE080` | `18E06D0` | `18E1930` | `18E2500` | `18E5610` |
| GetStatEntry / 47 | `17ADCC0` | `18E0320` | `18E1580` | `18E2150` | `18E5260` |
| ApplyStaminaNet / 77 | `17B3300` | `18E5C70` | `18E6ED0` | `18E7AA0` | `18EABB0` |
| Rate lookup mid-site / 17 | `17B333E` | `18E5CAE` | `18E6F0E` | `18E7ADE` | `18EABEE` |
| GetValueAt / 157 | `17B4040` | `18E6A30` | `18E7C90` | `18E8860` | `18EB970` |
| SetCurrent / 79 published entry | `17B41B0` | `18E6BA0` | `18E7E00` | `18E89D0` | `18EBAE0` |
| SetCurrent / 79 protected body | `C7EFDE0` | `B7A2880` | `B8E0190` | `B764900` | `B5B3350` |
| ApplyDelta / 223 | `C7E7960` | `B79BBF0` | `B8DBDD0` | `B763F80` | `B5B0C60` |
| GetValueByKey / 283 | `17AD670` | `18DFD70` | `18E0FD0` | `18E1BA0` | `18E4CB0` |
| StatusInfo lookup / 290 | `5835F0` | `3DCE80` | `3DCF80` | `3DCFC0` | `3DD440` |

**Checked, all five:** 77 gets the selected entry through 47, materializes its
current value through 157/79 when required, updates its rate and refreshes the
deadline. 157 evaluates elapsed native time, signed rate, held state and
clamping. Preserve its remainder/output pointers, rate/deadline/hold fields,
and 77's required snapshot. A final-current or net-rate interception cannot
distinguish every spending cause from regeneration, buffs or materialization.

## New IDs and shared definition data

Only **670-675** are allocated; **676-679 remain unallocated**. All five builds
have checked values. Function 670 intentionally has **no prototype metadata**:
the observed inputs below do not establish a general callable ABI or a useful
return contract. No function pointer is exposed to Lua.

| ID | Name | Kind / value |
|---|---|---|
| 670 | `StatusComponent::ApplySkillResources` | Function; entries in the consumer table below |
| 671 | `SkillInfo::UseResourceStatList` | Embedded header offset `A8`, all five |
| 672 | `SkillInfo::UseDriverResourceStatList` | Embedded header offset `C8`, all five |
| 673 | `UseResourceStat::StatusInfo` | u16 selector offset `2`, all five |
| 674 | `UseResourceStat::IsRegen` | byte offset `4`, all five |
| 675 | `UseResourceStat::VaryStatAmount` | signed i64 offset `8`, all five |

**Checked, all five:** the named SkillInfo parser calls the same vector reader
for `_useResourceStatList` and `_useDriverResourceStatList`. Headers contain
pointer `+0`, u32 count `+8`, u32 capacity `+C`; records are `18` hex bytes.
The element parser names `_statType` at `+0`, `_statusInfo` at `+2`, `_isRegen`
at `+4`, `_varyStatAmount` at `+8`, and `_increaseStatusInfo` /
`_decreaseStatusInfo` at `+10/+12`. The latter are native modifier selectors,
not actor identities. Constructors initialize selectors to `FFFF`, rate flag
and amount to zero. The key reader maps serialized input to a native compact
selector; a serialized key, cached row ordinal and this selector are not
interchangeable. See guarded definition reads (`bsx/lua/READS_CONTRACT.md`).

| Build | SkillInfo parser | Calls vector reader: owner / driver | Vector reader | UseResourceStat parser | Amount read instruction |
|---|---|---|---|---|---|
| 2976 | `15187B0` | `15189EF` / `1518A2D` | `15278D0` | `15186A0` | `1518756` |
| 3392 | `171FCE0` | `1720079` / `17200B7` | `1730D30` | `171FBA0` | `171FC3F` |
| 3424 | `1720E10` | `17211A9` / `17211E7` | `1731E60` | `1720CD0` | `1720D6F` |
| 3446 | `17219C0` | `1721D59` / `1721D97` | `1732A10` | `1721880` | `172191F` |
| 3460 | `1724AD0` | `1724E69` / `1724EA7` | `1735B20` | `1724990` | `1724A2F` |

**Checked:** native skill lookups at `3880A0`, `3DD520`, `3DD620`, `3DD660`,
`3DDAE0` respectively use a capacity-bounded cache and can materialize absent
rows. The same row supplies each list to the caller below. ID 89 already names
the SkillInfoManager vtable. **Inferred limitation:** parser completion or a
non-null cached row does not establish exclusive write ownership, a stable
generation, or a safe moment to undo another mod's definition changes.

## Native consumer and controlled identity

**Checked, all five:** the owner caller follows its component's owner actor,
then `actor+68 -> components+20 -> status+18` (reuse 195/197/198). It passes
the resulting stat container, pointer to the skill selector, address of the
owner list, and the apply/remove byte to 670. The driver path separately
acquires a native actor scope, checks validity and passes that actor's
container with the driver list. It releases the scope afterward. These are
different targets; neither branch compares its target with the global
controlled-client chain.

| Build | Enclosing caller | Owner-list call to 670 | Driver-list call to 670 | 670 entry | Rate flag decision |
|---|---|---|---|---|---|
| 2976 | `2BFAD40` | `2BFADA7` | `2BFAE6F` | `17B1790` | `17B1AF3` |
| 3392 | `2E91C30` | `2E91C98` | `2E91D60` | `18E3E10` | `18E41A3` |
| 3424 | `2E93430` | `2E93498` | `2E93560` | `18E5070` | `18E5403` |
| 3446 | `2E94D80` | `2E94DE8` | `2E94EB0` | `18E5C40` | `18E5FD3` |
| 3460 | `2E988D0` | `2E98938` | `2E98A00` | `18E8D50` | `18E90E3` |

**Checked:** 670 observes its owner through `[*container]+8`, copies resource
records and processes native effect overrides. On 2976 the rate decision
tests `[RDI-E]` with RDI at copied entry `+12`; later it tests `[RSI-E]` with
the same relative member. Non-rate entries are applied only when the incoming
apply byte is nonzero. Amount calculation includes the native increase/decrease
selectors before committing a nonzero result. These are shared actor/stat
paths, not a stamina-only hook.

| Build | One-off calculation call -> helper | Computed amount call -> helper | Ordinary application call -> target |
|---|---|---|---|
| 2976 | `17B1B85 -> 17B33E0` | `17B1BA5 -> 17B45C0` | `17B1BFE -> 17AE080` (10) |
| 3392 | `18E4228 -> 18E5D50` | `18E4246 -> 18E6FB0` | `18E42ED -> 18E0AE0` |
| 3424 | `18E5488 -> 18E6FB0` | `18E54A6 -> 18E8210` | `18E554D -> 18E1D40` |
| 3446 | `18E6058 -> 18E7B80` | `18E6076 -> 18E8DE0` | `18E611D -> 18E2910` |
| 3460 | `18E9168 -> 18EAC90` | `18E9186 -> 18EBEF0` | `18E922D -> 18E5A20` |

**Checked, later four:** 670 performs the runtime HP-selector comparison
itself; the HP branch reaches existing 385 and the ordinary branch bypasses
10. Thus hooking 10 does not cover even this one skill path on later builds.
**Unverified on all five:** which ordinary sprint, climb, swim, dodge, glide,
weapon, mount or scripted actions reach this consumer, and which do not.

**Controlled-player requirement for later work:** reuse 1/193/194 for the
current client world/manager/controlled actor and 195/197/198 for its container,
with fresh guarded token reads and native lifetime evidence. Those existing
member identities do not prove that a server/simulation target equals that
client actor. A foreign container must forward unchanged. Full actor key 306,
native scope validity, realm and lifecycle generation must be correlated;
338/339 do not authorize a guessed client-to-server pointer translation.
No such equality or bounded ownership acquisition has been established here.
Thread ID, FRAME phase and teardown safety remain live requirements, not
properties inferred from the presence of a native lock.

## Continuous drain and native regeneration bookkeeping

**Checked, all five:** nonzero `IsRegen` means an ongoing rate contribution.
Its amount may be negative. The wrapper below acquires native ownership,
calculates native modifiers, updates a contribution collection and passes the
resulting **change in aggregate rate** to 77. Later builds aggregate rate
records in 670 before invoking the wrapper; 2976 processes them in its
resource loop. Native positive regeneration and negative drain can coexist.

| Build | Rate wrapper | Calls to 77 | Contribution updater entry / body | Removal compares stored amount |
|---|---|---|---|---|
| 2976 | `17AFB10` | `17AFDD2`, `17AFF41` | `17B34E0 / C7E1380` | `C7E156B` |
| 3392 | `18E2130` | `18E23D9`, `18E2536` | `18E5E60` | `18E6054` |
| 3424 | `18E3390` | `18E3639`, `18E3796` | `18E70C0` | `18E72B4` |
| 3446 | `18E3F60` | `18E4209`, `18E4366` | `18E7C90` | `18E7E84` |
| 3460 | `18E7070` | `18E7319`, `18E7476` | `18EADA0` | `18EAF94` |

**Checked, all five:** the updater uses native `30`-hex-byte contribution
records in container `+D8` with count `+E0`. Applying appends a descriptor.
Removing searches by selector, stored amount `+8`, and modifier selector
`+10`, removes the matching record, recomputes the aggregate and returns
after-minus-before. On 2976 the protected body was inspected, not assumed
equivalent from its entry jump.

**Inferred consequence from that checked matching rule:** replacing a raw
cost with `-50` at activation and passing `-100` at removal after reset can
leave the `-50` record unmatched. Scaling only a negative delta at 77 also
breaks the symmetry between native aggregate installation and removal.
A positive removal delta is not necessarily regeneration that can simply be
left untouched after its matching installation was modified. Scaling the
net rate in 157 instead changes a combination of native recovery and drain.
None of these substitutions implements the requested semantics.

## Horse display correspondence

**Checked, all five:** the caller below invokes the corresponding native
value-display routine. It reads the supplied actor's components/stat values,
stores separate current/maximum fields at display object `+230/+238`,
compares old/new values, performs native scaling and calls a virtual
notification. The 2365 ASI's old-build breakpoint is the comparison load.

| Build | Caller witness -> routine | Comparison load | Following notification |
|---|---|---|---|
| 2976 | `E5EC58 -> E68410` | `E68F09` | `E68F93`, slot `518` |
| 3392 | `100B4C8 -> 1010930` | `1010B4B` | `1010BDE`, slot `538` |
| 3424 | `100C668 -> 1011AD0` | `1011CEB` | `1011D7E`, slot `538` |
| 3446 | `100CE08 -> 1012270` | `101248B` | `101251E`, slot `538` |
| 3460 | `100E4B8 -> 1013920` | `1013B3B` | `1013BCE`, slot `538` |

**Checked difference:** 2976 compares old current in RDX and uses R12 for the
embedded record. Later builds use RCX and R15 respectively, while R14 remains
the display object. The old ASI's exact breakpoint bytes do not match these
later sites. The later notification also has an extra stack flag. No ID is
allocated for this display write: it cannot supply native cost ownership or
the claimed gameplay effect.

## Read, request or policy

**Design decision:** the requested operation belongs to a compiled typed
policy, if a safe consumer contract is subsequently established. It is not a
read: changing 157's returned value changes native decisions and does not
identify just a cost. It is not a periodic refill or a generic stat request.

**Checked correspondence:** the existing accumulated-input builder 415 reaches
sender 335; receiver 348 reaches the ordinary mutator also used by the later
670 path, bypassing 10. The [request pipeline](REQUEST_PIPELINE.md) and
[client-stat follow-up](STAT_SYSTEM.md#client-stat-request-follow-up)
record all-five-build addresses and the `NormalMovementMethod` caller.
That route transmits a native scalar input; it does not establish an enduring
cost multiplier, permission to inject on FRAME, or an applied-cost response.
Keep `game.stats.add` refused. Reusing sender 335 alone does not create the
builder/confirmation contract that `game.request.equip` has.

## Exact contract for a later implementation job

The later job must initially retain a refusal with the reason that a
controlled-player, single-consumer cost contract is unestablished. Do not
implement a reduced-coverage policy under the full requested name.

1. **Public shape, proposed:** one finite numeric `factor` in inclusive
   `0..1`, exactly one argument, no coercion or clamping. A successful setter
   would return `true`; unavailable/conflicting/invalid context returns
   `nil, reason`. Factor 1 is an identity calculation but still owns the
   policy until reset. Neither a new method nor an INI key is added here.
2. **Framework:** use the compiled per-name registry, default-off gate,
   API-3 Changes folder/hash approval, declared IDs, exact builds, one owner
   and FRAME-only scalar publication from [POLICIES.md](../../bsx/lua/POLICIES.md).
   The candidate native anchor is **670**, on its original caller thread,
   owner `BSX.Lua`, priority 0. No Lua, dynamic allocation, waiting, logging
   or borrowed script pointer belongs on that thread. This map does not
   establish a safe detour ABI, wrapper or insertion point within 670.
3. **Required adjusted quantity:** only a proved, negative, effective stamina
   **cost contribution** for the current controlled target, after native
   modifiers, with magnitude multiplied by the factor and rounded toward
   zero. Positive recovery, zero, all other stats/actors, HP-special paths,
   eligibility, notifications, caps, remainder, hold/deadline and time
   calculations remain native. Always forward the chain once. Do not skip a
   call to simulate a zero cost, edit shared vectors, replace the final
   current/max value, or reinterpret every negative stat delta as spending.
4. **Blocking design result:** 670 is the narrowest checked shared list
   consumer, but it has distinct one-off and stateful rate paths. No single
   scalar operand here has been shown to cover both while preserving
   regeneration. The native rate collection matches the installed amount on
   removal; a changing policy/reset cannot safely rewrite the supplied
   descriptor. A one-off-only adapter would be a different, incomplete API.
   A new activation ledger, multiple hooks or definition patching is outside
   this design. Establish a native consumer with separable effective cost
   and balanced lifetime semantics before enabling the requested policy.
5. **Cleanup and persistence:** follow the framework's pre-unload/error/
   removal/reload revocation and process-lifetime forwarding binding. No
   cached actor, entry or definition pointer may be restored after a world,
   possession or save change. A pure per-call cost policy would not need to
   serialize its factor into a game save; the resulting legitimate stamina
   state may still persist under native saving. Whether active rate
   contributions survive or are rebuilt during save/load is **unverified**.
   Reset must not try to repair them with a refund, rate write or cached
   definition restore. That missing cleanup contract is a release blocker.

## Required live acceptance

These checks require a separately authorized in-game session and a reviewed
native observer; none has been run.

- Trace ordinary idle recovery, sprint, dodge, climb, swim, glide, weapon
  skills and mount actions separately on each supported build. Record
  bounded scalar sequences, drop counts, thread/realm, skill and stat
  selectors, target key/generation, apply/remove and computed amounts. No
  sampled absence is evidence of complete coverage.
- Correlate native scoped target with the currently controlled client across
  character swaps, mounting/dismounting, possession, companions and NPCs.
  Prove the actual loaded stamina selector; reject unknown aliases and
  other stat families. Observe ownership acquisition/release and reentrancy
  without acquiring unbounded new locks from FRAME or a policy hook.
- Witness the native contribution collection at activation and removal,
  overlapping identical skills, interruption, exhaustion, death/revive,
  actor replacement, world transition and save/reload. Establish exact
  cancellation and restoration semantics before considering a mutable factor.
- Only after the blocker is resolved, compare factors 1, 0.5 and 0 on
  effective costs, native positive regeneration and unrelated actors. Change
  factor mid-action, reset, stop/error/remove/reload the owner and test a
  conflicting CDAL hook. Costs may round toward zero; recovery, matching
  removal, eligibility and all output/argument registers must remain native.
- Check native save/reload, held/blocked regeneration, regen delay, buffs,
  item recovery and the named ASIs both alone and in combinations. Preserve
  original fault propagation. Offline signatures/tests prove neither mod
  coexistence nor gameplay safety.

Until these pass, the deliverable is the checked map and refusal above, not a
callable Lua feature or a claim of infinite stamina.
