# Repeated-sleep mapping (IDs 580-582)

**Checked offline:** the cooldown comparison can be isolated on all five builds.
**Not established:** a ready, safe Lua equivalent of LET ME SLEEP. The public
`game.sleep.allow_repeated(enabled)` policy must remain unavailable until the
ordinary-sleep context, local controlled actor and calling threads pass the checks
below. This change adds database entries and research only; it changes no BSX host.

The 2976 lead `0x17E6A60`, reported as `CheckCanTimeWrapCore`, returns **bool in AL**,
not a refusal enum. Two different causes return false. A condition caller converts
that bool into a three-valued byte, but still combines the two causes. Therefore
neither `false -> true` at the function return nor `1 -> 0` at the condition return
is an acceptable policy. A mid-hook after the deadline comparison can distinguish
the cooldown path without bypassing the earlier field-time requirement.

## Evidence and address convention

All addresses below are **RVAs**, checked against the supplied image of that row.
Each image has preferred base `0x140000000`; add the actual loaded module base at
runtime. These are static witnesses, not permission to call native functions.
The terms **checked**, **inferred** and **unknown** distinguish instruction evidence,
interpretation and missing evidence. Names not supplied by RTTI are descriptive.

| Build | Image | SHA-256 |
|---|---|---|
| 2976 | `2976.cddump` | `c2543079f48acf02cc51cf6e165482d379592bc51927a49a06dc813ec3921a9a` |
| 3392 | `1.0.0.3392.cddump` | `fc69f3a905f6739700aecf373ef8a6f732c59ec5befdc81b5df1d239cf21a709` |
| 3424 | `1.0.0.3424.exe` | `d4855c08998638f07fa8fae08bd6249261f10c8fec2215effc29cb339e7fa525` |
| 3446 | `1.0.0.3446.exe` | `fec07be1b725a46624d31fcd74bf3730ea809765226cea6bde01607ab2d79f66` |
| 3460 | `1.0.0.3460.exe` | `4e38ce1d8fe98eee7be0e26026a1d24ea6a17e80aa88e906b5f3ed553af11f63` |

The 3392 executable was not available; its memory dump was used. No process was opened, game started, dump taken or game file changed. The disassembly, caller searches and resolver checks ran outside the repository; the tables and contracts here are the record.

**Checked mod evidence:** the supplied Nexus 355 v1.2 `LETMESLEEP.asi` contains the
core's entry signature. Its detour at ASI RVA `0x18C0` calls its saved original,
tests AL and, in its enabled bypass path, changes zero to one (`0x1920`). The log
string at `0x66B0` calls this `CheckCanTimeWrapCore`. That implementation does not
distinguish the two native false causes. Its behavior is evidence for the lead,
not a safety contract to reproduce.

## Checked sites on every build

The core bodies have the same instruction/control-flow shape, apart from call
relocations and the deadline displacement. All three new signatures have exactly
one executable-section match per image, and CDAL's resolver returns the sites
below. Values are stored as `resolved`; no in-game verification is implied.

| Build | 580 `TimeWrap::CheckCanTimeWrapCore` | 581 `TimeWrap::CooldownDecision` | 582 `TimeWrap::ConditionCheckReturn` | Deadline member |
|---|---|---|---|---|
| 2976 | `0x17E6A60` | `0x17E6AF9` | `0x22A0698` | `+0x1A8` |
| 3392 | `0x191CF90` | `0x191D029` | `0x246F408` | `+0x1F8` |
| 3424 | `0x191E1F0` | `0x191E289` | `0x2470698` | `+0x1F8` |
| 3446 | `0x191EDC0` | `0x191EE59` | `0x2471848` | `+0x1F8` |
| 3460 | `0x1921ED0` | `0x1921F69` | `0x2474FC8` | `+0x1F8` |

Only 580 has `prototype` metadata: Win64 `bool(component*)`, one RCX argument,
AL result, zero stack arguments. IDs 581/582 are code sites, not callable
functions. **583-589 are unallocated.** No offset, setter or native mutation API
is added.

## Complete core result paths

**Checked on all five builds**, with `C` denoting the corresponding core entry:

| Test / path | Instruction witness | Result and meaning |
|---|---|---|
| Field-time helper returns zero | call `C+0x45`; `test al,al` at `C+0x4A`; branch at `C+0x4C` | AL=0 at `C+0xA8`; deadline comparison is not reached. This is a separate native prerequisite. |
| Field-time helper returns one, current seconds below deadline | `cmp rdx,[rbx+deadline]` at `C+0x92`; `jae` at `C+0xA3` is not taken | Unlock at `C+0xA5`, then AL=0 at `C+0xA8`. This is the cooldown/repeat restriction. |
| Field-time helper returns one, current seconds equal to or above deadline | same unsigned comparison, `jae` taken | Unlock at `C+0xB5`, then AL=1 at `C+0xB8`. |

There are no other normal return values, reason fields or output pointers in
this function. It does not check combat, danger, quests, location, actor identity
or a sleep action kind. Pointer faults are not a refusal result; native callers
must supply live objects.

**Checked data flow:** RCX is a component; `component+8` is its owner. The field
helper receives `[[owner+0x68]+0x1A0]` and a stack-local 32-byte snapshot. On the
accepted path, the core acquires the owner's native read lock through `[owner+8]`
using existing ID 319. It computes seconds from snapshot dwords at `+0,+4,+8,+0xC`
and compares against the component's 64-bit deadline. For normalized fields this
is `((day*24 + hour)*60 + minute)*60 + second`; the initial `day*24` uses 32-bit
arithmetic. The comparison is unsigned. Do not duplicate this calculation or
read the deadline from a later callback. Both comparison outcomes release the
same lock through vfunc `+0x20`, DL=1.

**Checked helper distinction:** the field-time helper can fill the snapshot and
still return false. Its vfunc `+0x140` constructs a scope; only a valid scope
selects the path that returns true. Invalid-scope fallback paths copy a configured
snapshot or extrapolate the component's clock and return false. Thus "a timestamp
was obtained" does not justify overriding that refusal. Specific gameplay causes
of invalid scope are **unknown**, not automatically loading, combat or location.

| Build | Field-time helper (bool, RCX component / RDX 32-byte output) | Native read-lock acquire (319) | Deadline setter (RCX component / EDX duration) | Controlled scope getter |
|---|---|---|---|---|
| 2976 | `0x21A1DA0` | `0x393DF0` | `0x17E6B30` | `0x17EE020` |
| 3392 | `0x2367470` | `0x3E3540` | `0x191D060` | `0x19264A0` |
| 3424 | `0x2368700` | `0x3E3640` | `0x191E2C0` | `0x1927700` |
| 3446 | `0x23698B0` | `0x3E3680` | `0x191EE90` | `0x19282D0` |
| 3460 | `0x236CFE0` | `0x3E3B00` | `0x1921FA0` | `0x192B490` |

**Checked repeat-restriction evidence:** the setter uses the same field-time
prerequisite, takes a native write scope and writes current seconds plus the
zero-extended 32-bit duration into that exact deadline member (store at
setter `+0xA3`). Its server caller has RTTI
`pa::TrocTrSetTimeWrapCoolTimeReq`. The comparison is therefore a time-wrap
cooldown, rather than an unrelated eligibility flag. Calling it "slept recently"
for ordinary beds is **inferred** from the supplied mod and package brief; UI
message identity, default duration and all time-wrap uses need live/data evidence.

## Callers, widths and controlled identity

**Checked:** each executable-section direct CALL/JMP search finds these three
core callers, all CALLs. This is not proof against computed/indirect references.
The full native caller bodies and their relevant scope/cleanup paths were
disassembled in every image.

| Build | Condition evaluator / core call | Cooldown requester / core call | Server receiver / core call |
|---|---|---|---|
| 2976 | `0x22A0660` / `0x22A0693` | `0x50B090` / `0x50B0E8` | `0x29CFD00` / `0x29CFE36` |
| 3392 | `0x246F3D0` / `0x246F403` | `0x5BF7B0` / `0x5BF808` | `0x2C471F0` / `0x2C4732E` |
| 3424 | `0x2470660` / `0x2470693` | `0x5C0040` / `0x5C0098` | `0x2C48980` / `0x2C48ABE` |
| 3446 | `0x2471810` / `0x2471843` | `0x5C00B0` / `0x5C0108` | `0x2C4A2D0` / `0x2C4A40E` |
| 3460 | `0x2474F90` / `0x2474FC3` | `0x5C0A90` / `0x5C0AE8` | `0x2C4DC10` / `0x2C4DD4E` |

**Checked condition identity:** RTTI places the evaluator in
`pa::ConditionData_CheckCanTimeWrap`, primary vtable slot 21 (`+0xA8`). The body
consumes a context in RDX; RCX is the unused virtual receiver. It reads
`root=[context+0x828]`, `user=[root+0xA0]`, `controlled=[user+0xD0]` through the
scope getter above. The getter checks user/controlled for null, calls the actor's
vfunc `+0xC0` with selectors 4 and `0x10`, and returns a 0x20-byte owning scope
in the caller's RDX output (RAX returns that output). The evaluator requires
scope valid byte `+0x10`, takes the actor at scope `+8`, and calls the core on
`[[actor+0x68]+0x168]`. It releases the scope with existing ID 305.

The pointer chain and reference validation are **checked**. The names
session/user/controlled are **inferred roles** consistent with that native path;
equivalence to the current local client-controlled actor, including possession,
is **not proved by a pointer comparison in this function**. The core itself is
not player-only. Do not substitute a cached FRAME actor pointer or a client
pointer into a server path.

| Evaluator result | Checked producing path | Policy treatment |
|---|---|---|
| byte `0` | Valid controlled scope; core AL=1; XOR with 1 | Preserve. |
| byte `1` | Valid controlled scope; core AL=0; XOR with 1 | Ambiguous: either field-time prerequisite or cooldown. Never override this byte alone. |
| byte `2` | Scope invalid; core not called | Preserve. |

The evaluator zero-extends the byte into EAX on return. It is a three-valued
condition result, **not bool** and not a detailed combat/danger/quest enum. It has
no caller-owned reason output. Its consumed ABI is described here; the complete
inherited virtual signature, including unused slots in all indirect callers, is
not established, so no function prototype/ID is added for it.

**Checked other callers:** the requester consumes RCX actor and EDX 32-bit
duration, performs its own field-time check, then the core check, and sends the
duration by pointer to a native builder. It has no useful success contract
established here. The receiver consumes RCX descriptor, RDX writable 32-bit result
and R8 packet context, and returns the result pointer in RAX. It checks packet
length/parse completion, context actor presence, actor flags and nonzero duration,
then the core, setter and acknowledgement path. Zero output can mean ignored or
refused work; it is not sleep success. These guards, output stores and cleanup
must remain native. Neither caller establishes a local-player comparison.

| Build | Condition vtable / slot address | Receiver vtable / slot address | Request builder |
|---|---|---|---|
| 2976 | `0x594CC30` / `0x594CCD8` | `0x5B23A78` / `0x5B23A88` | `0xB83D90` |
| 3392 | `0x5CE8E48` / `0x5CE8EF0` | `0x5EDBAC8` / `0x5EDBAD8` | `0xC95830` |
| 3424 | `0x5CE7DF8` / `0x5CE7EA0` | `0x5EDDB98` / `0x5EDDBA8` | `0xC96030` |
| 3446 | `0x5CED208` / `0x5CED2B0` | `0x5EE0498` / `0x5EE04A8` | `0xC960F0` |
| 3460 | `0x5CED060` / `0x5CED108` | `0x5EE4098` / `0x5EE40A8` | `0xC97420` |

Receiver RTTI is `pa::TrocTrSetTimeWrapCoolTimeReq`, slot 2 (`+0x10`), on all five.
The requester is cooldown bookkeeping, not a direct "sleep now" API. In the
2976 native path at `0x5CC5C1`, a separate time request precedes the cooldown
request at `0x5CC5F1`; this observation is checked on **2976 only**. No equivalent
ordering on the other four builds is claimed here.

## Thread and refusal boundaries

| Build | Checked thread evidence | Actual calling thread |
|---|---|---|
| 2976 | Synchronous calls from the three sites above; native scopes and locks | Unknown; no trace. |
| 3392 | Same three call roles and native scope/lock flow | Unknown; no trace. |
| 3424 | Same three call roles and native scope/lock flow | Unknown; no trace. |
| 3446 | Same three call roles and native scope/lock flow | Unknown; no trace. |
| 3460 | Same three call roles and native scope/lock flow | Unknown; no trace. |

Main/UI execution for the condition/requester and server dispatch for the
receiver are **inferences**, not verified thread identities. The receiver RTTI
does not prove a particular worker, queue mode or FRAME affinity. No call here
asserts the OS thread ID. A policy executes on whatever thread reaches the native
site; no Lua callback may run there. Existing request-pipeline evidence must not
be used to invent a synchronous server-thread contract for this request.

**Separation verdict:** the two core false causes are separable at ID 581, but
inseparable from the final bool or condition byte. Every normal refusal emitted
by this core and condition wrapper is listed above. There is **no complete,
checked global sleep-refusal enum** in this result. Combat, danger, quest and
location restrictions are outside these bodies, or may affect their inputs;
their complete condition composition and user-facing messages remain unknown.
Keeping those decisions untouched is a required design invariant, not a claim
that their gameplay preservation has already been demonstrated.

## Contract for the later BSX.Lua policy job

This is a **proposed**, default-unavailable backend. It requires the separate
policy framework; it does not add Lua hooks, raw memory access or a time setter.

1. The proposed script input is only `game.sleep.allow_repeated(bool)`, with the
   framework's Changes approval, owner and lifetime rules. No duration, actor,
   return value or arbitrary predicate is supplied by Lua. Initially refuse
   activation with `sleep action ownership and calling context are not verified`.
2. Require an exact checked build and IDs 580-582. The native hook owner is
   `BSX.Lua`, priority 0. Hook ID 581 through CDAL `MidHook`; a framework supporting
   only whole-function result replacement cannot safely implement this policy.
   ID 580 is for identity/diagnostics, not a detour that forces success. Check
   hook/byte conflicts and leave the policy off if installation fails.
3. Publish an immutable enabled rule from the approved script's normal execution
   thread. The native site must have an independently proven, bounded native
   ordinary-sleep context token, belonging to the current local controlled actor
   and lifecycle generation. Its production/ownership is **still unmapped**.
   A global enabled flag, event-9 readiness, RTTI, or a recent FRAME snapshot is
   insufficient. Missing/foreign/stale/ambiguous context leaves the flags unchanged.
4. For the initial **condition-only** candidate, also require the native return
   address at `[context.rsp+0x48]` to equal ID 582. The stack offset follows from
   `push rdi; sub rsp,0x40` in the core, checked on every build. This establishes
   the specific native caller; it does not replace the action/identity gate.
   Guard the read. A trampoline or other detour changing that return identity
   must cause refusal, never a guessed stack walk.
5. At ID 581, RBX is the live borrowed component, RDX contains calendar seconds,
   and CF reflects the unsigned comparison. Only if all gates pass and CF=1,
   clear **CF alone**. Leave all other flags, registers, memory, stack and the
   resume address unchanged. Do not call any helper or reacquire the held actor
   lock. The native `mov rcx,[rsp+0x50]; mov dl,1; mov rax,[rcx]; jae` then takes
   the existing unlock-and-true path. The field-time-false path never reaches
   this hook. The native core executes once; no synthetic retry is needed.
6. Preserve scope acquisition/release, condition result 2, all other condition
   evaluators and their ordering. Leave both cooldown bookkeeping callers and
   the deadline setter untouched. Do not write the deadline, forge packets,
   alter time/calendar, clear combat, or suppress quest/location checks. Since
   the two bookkeeping callers still test the core, they may decline a cooldown
   update during repeated sleep; whether this narrow candidate preserves the
   intended saved cooldown/calendar behavior is **unverified**. If it does not,
   keep the policy unavailable pending a separate owned-context mapping, rather
   than broadening the bypass to server/foreign calls.
7. Remove the rule before reload, disable, script fault, approval loss or world/
   actor replacement. Do not retain borrowed component/scope pointers, invoke
   Lua under native locks, or log synchronously there. Use bounded scalar trace
   records for later FRAME processing. Preserve the framework's owner-conflict
   rules and fail closed on ambiguous concurrent ownership.

## Required validation before activation

The observation-only Sleep trace (`bsx/examples/bsx_selftest/TRACE.md`) now supplies the opt-in caller/thread, CF/result and sampled provenance probe using these existing IDs. Follow its bed/camp, immediate-repeat, combat, reload and character-switch steps. The trace does not implement a native action token or change any policy activation requirement below.

**Not run by this mapping job.** The implementation job needs fake native
control-flow tests with the real hook adapter: field-time false never overridden;
below/equal/above deadline; all three condition bytes; CF-only edits; original
arguments, unrelated flags/registers and cleanup counts retained; one native
execution; non-sleep/foreign actor/unknown caller/token untouched; nested calls,
concurrent rule replacement, reload/fault/owner conflict and guarded-read failure.
Check actual mid-hook relocation on these instruction boundaries. Do not treat
tests that merely replace a bool in a mock as this proof.

Then use an opt-in observation trace, separately on each supported build:

- Record OS thread IDs, caller continuation, lifecycle generation, actor realm
  and scoped identity, action source, field-time prerequisite and comparison
  outcome. Establish the relationship to FRAME and trace reentrancy. Do not infer
  MAIN from the mod's initialization worker or from another feature's trace.
- Identify an ordinary bed/camp sleep versus other `CheckCanTimeWrap` uses.
  Exercise initial sleep, immediate repeated sleep, deadline equality/expiry,
  daytime changes and all playable-character/possession transitions.
- Exercise combat, nearby danger, quest restrictions and disallowed locations
  both with and without the cooldown active. Confirm native refusal and UI text
  remain correct, including multiple simultaneous restrictions. Unknown message
  or condition mappings prevent activation.
- Exercise title/loading, save replacement, actor destruction, disable/reload
  and an existing sleep mod. Confirm no old token survives, no lock/scope leaks,
  and off/conflict/fault paths are native.
- Check both client/server cooldown bookkeeping, acknowledgement and calendar
  progression after repeated sleep, then save/reload and disable the policy.
  Preserve native deadlines; prove the narrow condition-only change does not
  leave invalid progression or persistent state before calling it equivalent.

Until those gates pass, the outcome is a checked hook-placement and refusal map,
with an unavailable policy rather than a shipped Lua sleep bypass.
