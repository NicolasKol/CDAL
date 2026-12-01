# On-foot movement scale: offline map and refusal contract

1 November 2026. **Decision, inferred from the checked
code below:** `game.movement.walk_scale(factor)` cannot currently be enabled
safely at any of the examined single sites. The supplied mod edits a late
collision step without establishing controlled, on-foot identity. Earlier
solver inputs preserve collision processing, but their mode, ownership lifetime,
calling phase and repeated-call behavior do not yet meet the requested contract.
This is a bounded negative result for these paths, not proof that no suitable
site exists elsewhere. No BSX Lua host code or API is added.

**Checked** means fresh, read-only binary disassembly, operand checks and unique
signature resolution on each listed image. **Inferred** identifies interpretation
or a proposed design. **Unresolved** means neither static proof nor live evidence
establishes the claim. No game process, installed game directory, dump capture,
mod installation or gameplay run was used.

## Inputs and reproduction

**Checked:** Mobility means Nexus mod **2977**, file **12904-4**. These are
mod/file identifiers, not game builds.
The later Mobility file **15826-2.10** contains the identical ASI and still calls
itself v2.9. Other historical releases are outside this binary comparison.

| ASI | Bytes | SHA-256 |
|---|---:|---|
| `CrimsonMobility.asi`, both selected files | 596480 | `349509a23a0478a742ea0a9f197f8dc46ae4a76e8cfba598eac22b3e819f2d8e` |

**Checked input identity:** 3392 uses the authorized CDDUMP because its EXE is
absent. PE timestamp and image size agree with `db/builds/` on all five.
Game addresses throughout this page are **RVAs**, hexadecimal. Add the actual
loaded module base for a VA; no runtime ASLR base is assumed. ASI RVAs below
belong to the selected ASI, not `CrimsonDesert.exe`.

| Build / image | File bytes | SHA-256 |
|---|---:|---|
| 2976 CDDUMP | 389722112 | `c2543079f48acf02cc51cf6e165482d379592bc51927a49a06dc813ec3921a9a` |
| 3392 CDDUMP | 339058688 | `fc69f3a905f6739700aecf373ef8a6f732c59ec5befdc81b5df1d239cf21a709` |
| 3424 EXE | 336264088 | `d4855c08998638f07fa8fae08bd6249261f10c8fec2215effc29cb339e7fa525` |
| 3446 EXE | 332786072 | `fec07be1b725a46624d31fcd74bf3730ea809765226cea6bde01607ab2d79f66` |
| 3460 EXE, supplied day6/bin copy | 329084312 | `4e38ce1d8fe98eee7be0e26026a1d24ea6a17e80aa88e906b5f3ed553af11f63` |

The reproduction scripts ran outside the repository, using the repository's PE/signature reader and Capstone. They check all new resolutions against instructions, native CALL targets, component RTTI and the controlled-scope getter. Integrator inspection spans its adjacent unwind fragments; its first `.pdata` entry alone contains only part of the prologue.

**Framework source checked:** the policy framework in
[`bsx/lua/POLICIES.md`](../../bsx/lua/POLICIES.md). Its compiled adapters, eight-byte
publication, per-policy opt-in, Changes approval, ownership and cancellation
rules inform the proposed contract below.
The [client request contract](REQUEST_PIPELINE.md) was also read: this movement
map establishes no new request builder, server scheduler or confirmation token.

## What the mods actually change

**Checked in Mobility's ASI:** scanner code at `2EC0` uses the byte/mask arrays
at `2C420/2C438`. The configurable hook offset defaults to 22, read at `2F67`;
its callback is `1DC0`. At offset 22 it reads the position through the saved
R13, reconstructs delta as saved XMM0 minus that position, and writes
`position + factor * delta` back into the saved XMM register. The default lane
mask is 5: X and Z. Arithmetic at `225F..22A8` checks each selected lane.
The alternate offset 17 acts before the native position addition.

**Checked:** the callback selects the walk/sprint multiplier at `2115..2132` and
can raise it for the dodge window. The shipped INI selects walk 1, sprint 1.5,
dodge 1.5. `1F76..1F95` implements the optional horizontal-delta cap; it is off
by default. `2187..2253` keeps a 16-entry position-pointer/direction/time cache
and skips recent direction reversals. It does not compare against the native
controlled actor. Its jump/double-jump and soft-landing path (`22C9..2487`)
also edits the selected vertical lane, using magnitude and elapsed-time
heuristics; those changes are outside walk_scale. The “grounded” reset is mod
state, not a native on-foot predicate. Its configuration and input work runs on
mod-created workers; the mid-hook callback runs on whichever native caller
reaches the site. The actual OS thread identity was not observed.

**Checked native sites on all five:** these tables map equivalent vanilla
instructions; they do not claim the ASI was run successfully on those builds.

| Native witness | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Integrator entry (48) | `42820E0` | `4578610` | `4579FD0` | `457B8D0` | `457F400` |
| Native copy step (635) | `4282EAF` | `45793DF` | `457AD9F` | `457C69F` | `45801CF` |
| Native add / Mobility alternate (24) | `4282EB7` | `45793E7` | `457ADA7` | `457C6A7` | `45801D7` |
| Native store / Mobility default (25) | `4282EBC` | `45793EC` | `457ADAC` | `457C6AC` | `45801DC` |
| Later unscaled XMM6 velocity store | `4282F25` | `4579455` | `457AE15` | `457C715` | `4580245` |

**Checked:** at these step sites RBX is the body, R13 points at body+0x90,
and XMM6 holds the native step. The native sequence copies XMM6 to XMM0,
subtracts XMM8's low float from XMM9, adds `[R13]`, and stores XMM0. It then
notifies native callbacks and writes XMM6 to body+0xD0. The surrounding loop
has already performed native contact/collision work and can iterate again.
**Inferred:** XMM9/XMM8 are remaining/consumed step time; units are not established.

**Inferred safety consequence:** scaling only XMM0 here can enlarge a step after
its collision processing and leave the subsequent velocity store inconsistent.
Changing XMM6 too would still change the already checked step. A smaller factor
does not establish native bookkeeping equivalence. None of 24, 25 or 635 is an
approved walk-scale mutation site.

## Earlier native paths and data

**Checked on all five:** 633 receives a movement controller in RCX, float time
step in XMM1, input float3 displacement in R8, output float3 in R9 and a writable
byte pointer at entry RSP+0x28. It divides the input by the time step, constructs
a native 0x40-byte result record, calls 216 with mode/flags zero, then derives
output displacement from the body's changed position. Its separate byte output
is a comparison against a native threshold, not a documented success or
locomotion enum. No prototype metadata is supplied: useful return semantics
and caller assumptions about extra volatile registers remain unestablished.

**Checked:** 216 has the existing seven-argument contract: RCX controller,
XMM1 time step, R8 readable float3, R9B mode, output-record pointer and two byte
flags at entry RSP+0x28/+0x30/+0x38. It validates the input floats, initializes
the result and body+0xC0, calls 48, and continues collision processing. Body+0xC0
and +0xD0 are separate vectors; Position (312) is +0x90. These are body members,
not actor offsets. No ready velocity setter is established.

| Checked path / instruction | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Displacement wrapper (633) | `369F060` | `396B6F0` | `396CD00` | `396E600` | `3972130` |
| Wrapper CALL 216 | `369F1D3` | `396B863` | `396CE73` | `396E773` | `39722A3` |
| Solver entry (216) | `369FFC0` | `396C6C0` | `396DCD0` | `396F5D0` | `3973100` |
| Solver body-member extraction (630) | `36A0036` | `396C736` | `396DD46` | `396F646` | `3973176` |
| Solver body+0xC0 store | `36A0125` | `396C825` | `396DE35` | `396F735` | `3973265` |
| Solver CALL 48 | `36A0258` | `396C958` | `396DF68` | `396F868` | `3973398` |
| Another direct CALL 48 | `36A49AE` | `397115E` | `397276E` | `397406E` | `3977B9E` |

**Checked:** a native dispatcher reads 634 and distinguishes 0/1/2/default.
The mode-0 routine contains four direct solver calls and a direct integrator
call; mode 1 has three direct solver calls. These are static call sites, not a
claim all execute in one frame. On 2976 mode 2 calls a separate routine containing
a solver call; later builds inline body-vector work and use a virtual callback.
**Unresolved:** which values correspond to walking, swimming, mounts, scripted
movement or correction. Mode zero and a nonzero input vector are insufficient
eligibility checks. The wider solver caller scan also reaches paths outside 633.

| Checked dispatcher path | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Dispatcher entry | `36A12A0` | `396D9A0` | `396EFB0` | `39708B0` | `39743E0` |
| Mode read | `36A1374` | `396DA74` | `396F084` | `3970984` | `39744B4` |
| Mode member (634) | `2ED` | `2EE` | `2EE` | `2EE` | `2EE` |
| Mode-0 target | `36A3850` | `3970000` | `3971610` | `3972F10` | `3976A40` |
| Mode-1 target | `36A4C00` | `39713B0` | `39729C0` | `39742C0` | `3977DF0` |
| Mode-2 CALL site | `36A138F` | `396DB3C` | `396F14C` | `3970A4C` | `397457C` |

## Controlled identity and calling thread

**Checked layout, all five:** the existing native scoped getter uses the actor
manager's +0x50 controlled pointer (194), attempts a reference through actor
vfunc +0xC0 with selectors 4/0x10, and returns actor+8 and validity+0x10 in its
scope. The root caller reads WorldSystem (1), then manager member +0x30 (193).
A raw nonnull pointer is not equivalent to successful reference acquisition.
ClientUserActor's separate +0xD8 path (191) is not substituted for this scope.

**Checked native layout chain:** actor+0x68 (195) → component table+0x40 (604)
→ control component+0x140 (632) → movement controller+0x2C0 (630) → physics body.
The client control constructor writes the existing RTTI vtable (81) and clears
its +0x140 member. The table below gives one native actor-to-wrapper caller;
the +0x140 load is immediately before its CALL. Component naming is supported
by that constructor; arbitrary actors still require type and owner validation.

| Checked identity witness | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| WorldSystem global slot (1) | `6D69190` | `71ACBC0` | `71AEA50` | `71B1A40` | `71B5CA0` |
| Controlled-scope getter | `8B44E0` | `99C1C0` | `99C9F0` | `99CAB0` | `99D600` |
| Getter manager+0x50 read | `8B44FA` | `99C1DA` | `99CA0A` | `99CACA` | `99D61A` |
| Caller actor+0x68 read | `119232C` | `135C0BC` | `135D1AC` | `135DC3C` | `1360D4C` |
| Caller component-table+0x40 read | `1192330` | `135C0C0` | `135D1B0` | `135DC40` | `1360D50` |
| Caller control+0x140 read | `119234F` | `135C0DF` | `135D1CF` | `135DC5F` | `1360D6F` |
| Caller CALL 633 | `1192356` | `135C0E6` | `135D1D6` | `135DC66` | `1360D76` |
| Client control constructor | `85CB00` | `93FE80` | `9406B0` | `9406E0` | `941220` |
| Client control vtable (81) | `55B5460` | `5934850` | `5936838` | `59388D0` | `593C8E0` |

**Inferred candidate attribution:** when native lifetime permits, this chain
can compare an incoming controller/body with the current controlled actor's
controller/body. It does not prove that the body belongs to an unmounted
walking character at that instant. An approved implementation would also need
the owner backlink, exact type, full actor identity/generation and a stable
chain recheck. No FRAME-cached borrowed pointers, last-body heuristic or newly
invented scopes/locks are authorized by these offsets.

**Checked thread-related code:** the integrator consults `GS:[0x58]` and native
thread-local allocation/profiling state. An upstream native update copies
transform state under a native actor read lock, releases it, and later reaches
the controller update after multiplying the incoming time step by a value from
an actor-taking call. The meaning of that adjustment is **inferred**. The
controller update calls the mode dispatcher inside a counted loop on all five
builds; that repeated-call structure is **checked**, while its live iteration
counts are not. These are native call paths, not a scheduler for plugins.

| Checked thread witness / unresolved fact | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Upstream CALL read-lock acquire (319) | `87E1B8` | `964018` | `964848` | `964878` | `9653B8` |
| Upstream lock release vcall +0x20 | `87E24E` | `9640AE` | `9648DE` | `96490E` | `96544E` |
| Upstream CALL controller update | `87E4AB` | `96430B` | `964B3B` | `964B6B` | `9656AB` |
| Controller update target | `36A9770` | `3975A50` | `3977060` | `3978960` | `397C490` |
| Controller CALL dispatcher inside counted loop | `36A9BC0` | `3975FA0` | `39775B0` | `3978EB0` | `397C9E0` |
| Integrator TLS read | `4282103` | `4578633` | `4579FF3` | `457B8F3` | `457F423` |
| BSX FRAME anchor (33) | `3DCCAF0` | `40BE0D0` | `40BFA90` | `40C1390` | `40C4EC0` |
| Actual movement caller thread / equality with FRAME | unresolved | unresolved | unresolved | unresolved | unresolved |

**Unresolved on every build:** worker participation, concurrency/reentrancy,
lock phase, teardown synchronization and equality with FRAME. The supplied
equipment MAIN-thread evidence in REQUEST_PIPELINE does not establish movement
thread safety. A later native adapter must run on the existing movement caller;
Lua may only publish a bounded scalar on FRAME. No movement/physics function
may be called from Lua to manufacture an update, and no server request or TLS
substitution follows from this map.

## IDs and exact boundary for a later job

**Checked:** only IDs **630, 632–635** are allocated; each signature resolves once
to the checked extraction/site on every image. Stored status is `resolved`,
not an in-game verification claim. Existing IDs are unchanged. **636–639 remain
unallocated.** These six IDs support observation and ownership research, not
an immediately callable Lua implementation.

| ID | Name / kind | Value or purpose |
|---|---|---|
| 630 | `CharacterMovement::PhysicsBody`, offset | `2C0`, all five; controller-to-body edge |
| 632 | `ClientCharacterControlActorComponent::MovementController`, offset | `140`, all five; component-to-controller edge |
| 633 | `CharacterMovement::IntegrateDisplacement`, function | Earlier native wrapper, addresses above; no prototype metadata |
| 634 | `CharacterMovement::DispatchMode`, offset | `2ED` / `2EE`; unknown mode semantics |
| 635 | `PhysicsBody::IntegratePosition_CopyStep`, code | Late step-copy site, addresses above |

**Required design decision now:** keep walk_scale unavailable with the reason
`controlled on-foot movement site and calling context are not verified`.
Do not install a movement policy hook on the strength of these IDs. No new INI
key, manifest capability, worker or refusal stub is added by this research job.

**Conditional design, inferred and not authorized for implementation yet:**

1. Find one native consumption of the controlled actor's intended horizontal
   locomotion input, before collision/range/correction processing, after native
   on-foot eligibility, and once per logical update. 216's R8 input is the
   closest examined alternative; 633 proves a displacement-to-input route but
   does not cover the other direct calls. Prove call coverage and repeated
   solver/substep behavior before selecting either. There is currently **no
   approved single site**.
2. At that one proven site, adjust only input X/Z by a published scalar. Preserve
   input Y and all other arguments, flags, returns, records and caller-live
   registers; let native collision/slopes produce their own resulting Y.
   Use a bounded call-local copy if the input contract permits one; never edit
   persistent position/velocity, time step, collision output or the final
   success/eligibility result. A pre-call input adapter would be a reviewed
   extension to the policy framework's current after-call result adapter.
3. A provisional whitelist is `{0.75, 1.0, 1.25}`; these are **host design
   choices, not checked engine-safe limits**. Reject other/nonfinite values and
   nonfinite or overflowing input calculations. Factor 1 must forward the
   original pointer/arguments exactly. Final limits require live evidence.
4. Keep native input eligibility, actor state, movement mode, collision range,
   obstacles, slopes, gravity, vertical motion and correction rules. Unknown
   identity/mode, other actors, riding, swimming, jumping/falling/gliding,
   cutscenes, scripted travel, loading and teardown must forward unchanged.
   A proven on-foot whitelist is required; velocity magnitude, elapsed time,
   mode zero and the input-control gate alone cannot implement it.
5. Reuse the policy framework's Changes-approved API-3 ownership, declared IDs,
   exact-build checks, separate player-owned default-off policy switch and
   lazy CDAL owner `BSX.Lua`, priority 0. One scalar fits its eight-byte slot.
   Native-only approval and the console grant no access. Never call Lua,
   allocate, log, wait or take a new lock in the native adapter. Preserve native
   fault propagation and the hook chain's one-call forwarding.

**Conditional cleanup/rebuild design:** with call-local input scaling there is
no persistent engine field to restore and no appearance/physics rebuild to
request. Reset relinquishes the scalar owner; stop, error, file change, reload
and removal revoke it before unload code or queued callbacks. Identity/load
replacement must invalidate the eligible context. Keep only resolved immutable
bindings and process-lifetime disabled-forwarding detours, never a retained
actor/body/script. A snapshot already consumed may finish that one call; reset
does not reverse travel already performed or teleport to a saved coordinate.
This lifecycle is a proposal, not proof that physics teardown is safe.

## Required live and implementation checks

These checks are **not performed** and require a separately authorized session.
Start with observation only; do not load these two ASIs as a substitute for
testing the eventual controlled policy.

1. On each claimed build, trace the controlled actor key/generation, component
   vptr/owner, controller, body, 634, caller stack, OS thread and native lock/TLS
   phase at 633/216/48 alongside FRAME. Record all actors reaching the same
   sites. Prove identity through possession, respawn, save replacement and
   component recreation; no borrowed pointer may outlive its native ownership.
2. Exercise idle/walk/sprint/turn/stop, crouch/dodge, stairs/slopes, walls and
   ledges, swimming, mounts, jump/fall/glide, cutscenes and loading. Establish a
   native on-foot predicate and which solver calls consume intended locomotion
   versus correction, support/step resolution or other actors. Record whether
   one logical movement update can apply the factor more than once. If that
   cannot be excluded at one site, keep the feature unavailable.
3. Only after those gates pass, test factor 1, then approved small presets at
   varied frame rates. Compare displacement, native vertical response,
   collision stopping distance, stairs, animations, stamina and authoritative
   correction. Do not disable corrections or range checks to make a test pass.
4. Verify absent gate/stale approval means zero hooks; mixed actors and excluded
   states remain byte-for-byte native; ownership conflicts refuse. Exercise
   reset, callback error, edit/reload/removal, save/possession changes and a
   compatible second shared-hook owner. Confirm no old callback reapplies state.
5. Before enabling a helper, test the actual compiled adapter for exact arguments,
   native registers/flags and fault forwarding, finite/overflow bounds, vertical
   preservation, repeated substeps, cancellation and concurrent publication.
   Fake tests establish adapter behavior only, never on-foot classification,
   native ownership, physical collision correctness or in-game thread safety.
