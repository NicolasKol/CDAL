# Time flow and time skipping: five-build offline contract

**Neither a one-site world-clock policy nor a safe ordinary sleep/wait request
is established.** Keep the proposed `game.time.scale(factor)` and
`game.request.skip_time(hours)` unavailable. This job adds research IDs
650-653 only. It changes no BSX Lua host code, policy registry, setting or
runtime permission. Global simulation timescale is excluded.

**Checked** means inspected instructions in each named supplied binary.
**Inferred** means interpretation or a proposed design, not gameplay evidence.
The tables below contain checked RVAs, hexadecimal, unless explicitly called
offsets. All five image bases are `0x140000000`; add the actual loaded module
base to an RVA. A unique signature proves the checked site, not a safe call,
the executing thread or compatibility of an old mod with a newer build.

## Inputs and reproduction

Existing time IDs were searched before allocating names. CDAL's capability and Lua-gap tables classify these mods as calendar, request or simulation research; they are not runtime proof.

| Build | Read-only image relative to the project | PE timestamp | SizeOfImage |
|---|---|---|---|
| 2976 | `2976.cddump` | `6AB28F00` | `173AB000` |
| 3392 | `1.0.0.3392.cddump` | `6AE2C6A6` | `1435A000` |
| 3424 | `1.0.0.3424.exe` | `6AE387F2` | `145B9000` |
| 3446 | `1.0.0.3446.exe` | `6AE46DD0` | `14268000` |
| 3460 | `1.0.0.3460.exe` | `6AE58024` | `13EE0000` |

The authorized 3392 EXE was absent; its authorized dump was used. Full input
SHA-256 values, in the same order:

```text
2976 c2543079f48acf02cc51cf6e165482d379592bc51927a49a06dc813ec3921a9a
3392 fc69f3a905f6739700aecf373ef8a6f732c59ec5befdc81b5df1d239cf21a709
3424 d4855c08998638f07fa8fae08bd6249261f10c8fec2215effc29cb339e7fa525
3446 fec07be1b725a46624d31fcd74bf3730ea809765226cea6bde01607ab2d79f66
3460 4e38ce1d8fe98eee7be0e26026a1d24ea6a17e80aa88e906b5f3ed553af11f63
```

The evidence scripts ran outside the repository: they load PE/dump sections, disassemble the five-build callers, protected destinations and chained unwind fragments, and record the main addresses below. Candidate byte-scan references were checked as instructions before interpretation.

The shipped resolution recipes are in [time_flow.json](../../db/symbols/time_flow.json).
Every new recipe resolves uniquely to its recorded entry on **all five**
images, including the checked destination of each entry jump. Existing IDs
1/2/136/140-144/158/217/224/225/320-323/325-333/335/336/580-582 were also
resolved against the recorded values. New names do not duplicate existing
IDs. Values use `resolved`, not an in-game `verified` claim. No prototype
metadata is added: consumed slots are documented without inventing complete
caller contracts. IDs 654-659 remain unallocated.

## What the supplied mods actually change

These are **checked ASI instructions**, not source-code or advertised-feature
claims. ASI addresses here are module RVAs, separate from the game tables.
Files were read from `asi-mods/mods` only.

| Mod | Selected package and ASI | Checked intervention |
|---|---|---|
| Longer Days (3897) | file 17873, 0.3.0, `CrimsonDesertLongerDays.asi` | Detour `22C0` calls original ID 158 at `22E7` with unchanged delta, then runs maintenance `1780`. It locates both inline snapshots, clock and client offset; shifts snapshot timestamps through writer `3910`. Optional server synchronization and separate sky-limit writes make this several interventions. |
| TimeSkip Anywhere (3451) | file 15159, 1.5, `TimeSkipAnywhere.asi` | COFF-named `Hooked_QPC` at `1540`, `Hooked_GetTickCount64` at `1600`, `Hooked_GetTickCount` at `1710`, and `Hooked_timeGetTime` at `17A0` scale elapsed OS-clock readings and maintain synthetic counters. This does not invoke the game's sleep/wait action. |
| Timescale (3399) | file 15650, 1.4, `CrimsonDesertTime.asi` | Scanner `68D0` finds a 28-byte block inside ID 136. Installation at `6F54` onward replaces it with relay `EC00`; helper `E280` computes modified calendar progress with shared accumulated/rebase state. OS tick hooks (`8610`, `8720`) also scale elapsed ticks; QPC relay `8700` forwards unchanged. |
| Bullet time or Slow motion (3398) | file 16191, 1.0.6, `BulletTime.asi` | Helper `1740` temporarily changes two native definition floats, calls a native special-mode transition, then restores them. It also has a flight-specific call-site relay. The supplied ASI validates hardcoded 2976 addresses/bytes; its embedded version text differs from the package label. Later native equivalents below do not certify this ASI on those builds. |

Full SHA-256 values for these four ASIs:

```text
3897 66b7d2bf504f6a6eb9864ed94fcf559634d4af1bd61f268d3b18472bbdff6c14
3451 92711ab026a7ab815b2ced181a32b33b7ec1604ebbf2ea19f56615b71ae3bee5
3399 5b47ceceb358cc0ff0d4e82d62423acb82b75640b621378b0b5153ec7279827d
3398 d8099935a0687acd5586ad528f3e964f9ac29fb9a15d3866b560871f6d1a7391
```

**Checked, Longer Days:** its correction includes
`elapsed * (1 - 1 / length_multiplier)` with fractional carry
(`1DD2`-`1DFD`). Writer `3910` uses a timestamp compare/exchange at `39EA` /
`39FE`; an underflow/rebase path rewrites the whole snapshot at `39C5` /
`39C8`. This does not acquire the game's native snapshot ownership. Its sky
synchronization writes two independently discovered fields (`1FD3`, `1FE1`)
and later restores cached bounds only after its own identity check.
**Inferred:** a timestamp-only host policy would still have concurrent
writers, client/server consistency, rebase and lifecycle problems.

**Checked, sky field witnesses used by 3897's discovery pattern:** two native
script-binding setters match, rather than one unique authoritative clock
setter. Each converts a script argument to float and writes the bound object.
The interpretation as sky limits follows the mod's use and is **inferred**;
controlled identity, lifetime and agreement with gameplay time are unproven.

| Build | First / second store RVA | First / second object offset |
|---|---|---|
| 2976 | `3985A11` / `3985A61` | `3B4` / `3B8` |
| 3392 | `3C56261` / `3C562B1` | `3BC` / `3C0` |
| 3424 | `3C57871` / `3C578C1` | `3BC` / `3C0` |
| 3446 | `3C59171` / `3C591C1` | `3BC` / `3C0` |
| 3460 | `3C5CCA1` / `3C5CCF1` | `3BC` / `3C0` |

## Existing calendar and timer IDs are reused

| Existing ID / role | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 136 `FieldTime::GetTime` | `20E55A0` | `22A0B20` | `22A1DA0` | `22A2F50` | `22A63D0` |
| 158 `FieldTime::Tick` | `A384A0` | `B3E190` | `B3E990` | `B3EA50` | `B3F460` |
| 224 inline server snapshot | `6A6D238` | `6E9A9B8` | `6E9C9B8` | `6E9F9B8` | `6EA39B8` |
| 225 inline client snapshot | `6A6D218` | `6E9A998` | `6E9C998` | `6E9F998` | `6EA3998` |
| 320 progress decode | `20D3360` | `228DC50` | `228EED0` | `2290080` | `2293500` |
| 321 progress encode | `20D3460` | `228DD50` | `228EFD0` | `2290180` | `2293600` |
| 322 time-change dispatcher | `A38B00` | `B3E7B0` | `B3EFB0` | `B3F070` | `B3FA80` |
| 333 clock milliseconds | `1416B80` | `15F3870` | `15F49A0` | `15F5550` | `15F8660` |
| Client realm clock-offset storage (no new ID) | `6D69438` | `71ACE68` | `71AECF8` | `71B1CE8` | `71B5F48` |
| 140 frame-timer update | `AD1300` | `BDBAB0` | `BDC2B0` | `BDC370` | `BDD6A0` |
| 217 frame-loop update | `AD2380` | `BDCB70` | `BDD370` | `BDD430` | `BDE760` |
| 323 menu time scale | `35CD990` | `3893470` | `3894A20` | `3896320` | `3899E50` |

**Checked on all five:** 136 consumes a live field object and an output pointer,
calls its `+0x60` virtual for a field key, and may select a field override
instead of either global. Otherwise TLS byte `+0x1EC` (2976) / `+0x1EB`
(later) selects the inline 32-byte snapshot. This is a realm branch, not an
OS-thread identity check. The layout is five uint32 calendar fields at
`+0/+4/+8/+C/+10`, weekday byte `+14`, unknown byte `+15`, uint16 speed `+16`,
and uint64 clock stamp `+18`. Unless field `+17C` suppresses extrapolation,
136 advances a **local copy** by elapsed clock times speed, through 320/321;
the client branch includes a realm offset. It does not publish the result.

**Checked:** 320/321 use 75,600,000 progress units per day. Displayed
00:00-03:00 and 21:00-24:00 advance at twice the daytime rate. Adding
`hours * 3,600,000` encoded units is therefore not a general calendar-hour
skip. A fresh scalar read of 225 remains a raw snapshot, as specified in
`bsx/lua/READS_CONTRACT.md`; it does not authorize calling
136, extrapolating on an arbitrary thread or writing either snapshot.

**Checked:** 158 adds XMM1 to manager `+2C`, threshold-tests/resets that
accumulator for a UI time-of-day event, separately calls 136, and has another
elapsed-clock path using manager `+48`. On 3460 these include `B3F47F`,
`B3F4A8`, `B3F6A1` and `B3F6A7`-`B3F6BA`; the equivalent complete bodies
at the table's entries were checked on all five builds. Zeroing/scaling XMM1
does not establish a calendar freeze/day-length control.

**Checked, Timescale's exact 28-byte replacement:**

| Build | Patch RVA inside 136 |
|---|---|
| 2976 | `20E567A` |
| 3392 | `22A0BF6` |
| 3424 | `22A1E76` |
| 3446 | `22A3026` |
| 3460 | `22A64A6` |

The original instructions form `encoded_base + (now - stamp) * speed`.
The ASI relay replaces this value using helper `E280` and continues to the
native decoder. Its mode-dependent shared rebase/accumulation state is
separate from native field/TLS identity. **Inferred:** scaling this getter's
absolute elapsed term can jump when a factor changes and leaves other
snapshot readers/writers untouched. No unique authoritative day-length site
is demonstrated by this patch.

**Checked:** frame-timer IDs 325-330 already identify the owner pointer,
mode, scale and composed/raw deltas. Their offsets are respectively
`60/50/54/64/6C/68` on 2976 and `68/58/5C/6C/74/70` later. Mode 1 multiplies
deltas, mode 2 zeros them, and mode 3 steps then returns to mode 2; world/UI
and other gameplay adjustments also apply. They are not field-time speed.
**Inferred:** OS timer substitution and these simulation controls would
broaden a day-length API into unrelated timing, so neither is an accepted
implementation fallback.

**Checked OS import anchors:** the game imports QPC and `timeGetTime` at the
IAT slots below. Windows export addresses depend on the loaded OS modules;
there is no fixed game RVA for the process-wide OS routines. The mods also
resolve timer exports dynamically, so this import list is not a complete
consumer list or an ownership boundary. No Windows timer CDAL ID is needed.

| Build | QPC IAT slot | `timeGetTime` IAT slot |
|---|---|---|
| 2976 | `51EB4D0` | `51EC5C8` |
| 3392 | `55864E0` | `55875D0` |
| 3424 | `55884E0` | `55895D0` |
| 3446 | `558A4E0` | `558B5D0` |
| 3460 | `558E4E0` | `558F5D0` |

## Native request chain and new observation IDs

| ID / name | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 650 `FieldTime::RequestTimeOfDay` | `A389B0` | `B3E660` | `B3EE60` | `B3EF20` | `B3F930` |
| 651 `ClientRequest::SetFieldTime` | `B7AFC0` | `C8BF60` | `C8C760` | `C8C820` | `C8DB50` |
| 652 `TrocTrSetFieldTimeReq::Receive` | `29BFD70` | `2C33910` | `2C350A0` | `2C369F0` | `2C3A330` |
| 653 `TrocTrSetFieldTimeAck::Receive` | `B88990` | `C9B020` | `C9B820` | `C9B8E0` | `C9CC10` |
| Existing 335 sender | `35C670` | `3A5470` | `3A5570` | `3A55B0` | `3A5A30` |
| Existing 336 framework slot | `6D69170` | `71ACBA0` | `71AEA30` | `71B1A20` | `71B5C80` |

**Checked protected bodies:** 651 and 652 are entry jumps on every build;
653 is a jump on 2976 only. The following destinations, not just stubs,
were disassembled. RTTI primary-vtable slot 2 identifies each receiver.

| Build | 651 body | 652 body | 653 body |
|---|---|---|---|
| 2976 | `A3DD1E0` | `1049D430` | `A41D560` |
| 3392 | `9F601D0` | `E77CC30` | `C9B020` |
| 3424 | `A0CE790` | `E915850` | `C9B820` |
| 3446 | `9E677D0` | `E7180B0` | `C9B8E0` |
| 3460 | `9DF7AF0` | `E590E70` | `C9CC10` |

**Checked 650 argument consumption:** RCX is the native manager; DL/R8B/R9B
are hour/minute/second. After its `0x88` stack adjustment, reads at current
`RSP+B8` and `RSP+D0` are **entry `RSP+30` (sixth slot)** and
**entry `RSP+48` (ninth slot)**. They are a branch byte and uint32 request
key. Do not collapse these into a five-argument prototype. Slots five,
seven and eight are not consumed here; their wider contract is unproven.

650 gets native current time/speed, supplies zero milliseconds and a fresh
realm clock stamp, and requests the specified time of day. When the target
is at or before current time and the sixth-slot byte is zero it increments
the day, including equality; weekday is day modulo seven. That byte also
becomes 322's **actor-request bypass flag**. 650 always supplies staged=1
and the ninth-slot key to 322. It is not an ordinary-action eligibility
check and supplies no useful success result.

**Checked 322:** it acquires an actor scope through its native manager
dependencies. Depending on scope/flags, it schedules staged work, calls
651, applies manager state, or writes a TLS-selected global without an
actor. No caller may choose the no-actor or bypass branch merely to make a
request succeed. The native callback/staging ownership must remain intact.

**Checked 651:** RCX is the borrowed route actor; EDX is homed but unused;
R8 points to the 32-byte snapshot; R9 points to a flag byte; entry
`RSP+28` points to a uint32 key. Its native serializer emits 31 bytes
(five uint32 fields, weekday, speed, stamp; omits `+15`), followed by flag
and key, giving a 36-byte payload and five-byte header. The packet kind is
`084D` on 2976, `08B3` later. Actor virtual `+168` supplies the route;
`FF` refuses. With framework `+112` enabled the builder calls 335 with
session 4, flag 0 and selector `10`. The builder discards the sender's
result. This is a typed client request, not a direct setter or completion.

| Build | Serializer | 651 call to 335 | 652 call to handler | Native handler |
|---|---|---|---|---|
| 2976 | `20CF330` | `A3DD32B` | `1049D59D` | `2BC8970` |
| 3392 | `2289B10` | `9F6031C` | `E77CDAE` | `2E5F790` |
| 3424 | `228AD90` | `A0CE8E2` | `E9159D6` | `2E60F90` |
| 3446 | `228BF40` | `9E6791B` | `E718228` | `2E628E0` |
| 3460 | `228F3C0` | `9DF7C4A` | `E590FFD` | `2E66430` |

**Checked 652/handler:** descriptor, result pointer and native execution
context arrive in RCX/RDX/R8. Framing, limits, parsing, full consumption and
disabled-descriptor behavior remain native. `context+0` supplies an actor;
its `+68` component list supplies `+1A0`. Missing actor or disabled handling
can return zero without applying time. The handler acquires native scopes
and compares a field-key relation involving actor `+180` and owner `+A0`
then `+60`; this is not a checked equality to the locally controlled player.
It performs native pre/post work, publishes time and builds an ack, with
further flag-dependent native action work. The exact request dispatch mode
and scheduling thread were not established; generic mode-1 behavior in
[REQUEST_PIPELINE.md](REQUEST_PIPELINE.md) is not proof for this descriptor.

**Checked publication:** the setter copies all 32 bytes to component `+450`.
Its native virtual scope and realm/key conditions govern copying to 224 or
225; scope release remains native. This demonstrates another writer beyond
the 136 getter and the 322 manager path.

| Build | Setter entry -> body | Component store | Server / client store | Ack builder |
|---|---|---|---|---|
| 2976 | `21A1CC0` -> `E52E900` | `E52E914` | `E52E970` / `E52E97E` | `299AED0` |
| 3392 | `2367390` -> `CF22300` | `CF22314` | `CF22370` / `CF2237E` | `2C08F80` |
| 3424 | `2368620` -> `CFFF750` | `CFFF764` | `CFFF7C0` / `CFFF7CE` | `2C0A710` |
| 3446 | `23697D0` -> `CE10910` | `CE10924` | `CE10980` / `CE1098E` | `2C0C060` |
| 3460 | `236CF00` -> `CD2F8E0` | `CD2F8F4` | `CD2F950` / `CD2F95E` | `2C0F930` |

**Checked 653:** parses a uint32 actor key and snapshot, reacquires a client
actor scope, conditionally calls its field component virtual `+150`, then
calls 322 with bypass=1, staged=0, key=0. Optional actor lookup failure does
not itself prevent the manager-time call. This packet does **not** echo
651's request key or report cooldown completion. It cannot identify an
ordinary sleep action by itself. Preserve native scopes, parser cleanup,
error results and fault propagation; never synthesize this packet/event.

## Native action ordering, identity and thread limits

**Checked on all five:** a native action function calls a time wrapper and
then a separate cooldown requester. This extends the earlier 2976 ordering
witness in [SLEEP.md](SLEEP.md), without proving that a particular bed/camp
interaction owns the action.

| Build | Action entry | Call to 650 | Companion day-count wrapper | Cooldown call -> requester |
|---|---|---|---|---|
| 2976 | `5CC250` | `5CC5C1` | `A38850` | `5CC5F1` -> `50B090` |
| 3392 | `686410` | `686877` | `B3E500` | `6868AA` -> `5BF7B0` |
| 3424 | `686C90` | `6870F7` | `B3ED00` | `68712A` -> `5C0040` |
| 3446 | `686C80` | `6870E7` | `B3EDC0` | `68711A` -> `5C00B0` |
| 3460 | `687660` | `687AC7` | `B3F7D0` | `687AFA` -> `5C0A90` |

**Checked:** the action tests native mode/handle state, uses a native locked
lookup, derives time and a request key from native action data, and reaches
the owner actor through action `+10`, actor `+68`, component `+1A0`.
Its companion wrapper consumes a day count as well as time of day and calls
322 with bypass=0; it is not an arbitrary buffer setter. Cooldown calculation
and dispatch follow the time request. Existing 580-582 still distinguish
cooldown from field-time refusal. Neither refusal may be forced to success.

A second checked caller of 650 exists at `93EE0D` / `A2B76F` / `A2BF9F` /
`A2C05F` / `A2CBAF` respectively. Its enclosing functions start at `93E660` /
`A2AFA0` / `A2B7D0` / `A2B890` / `A2C3E0`. Its gameplay ownership has not
been established. **Inferred:** 650 is not a sleep-exclusive observation.

| Path, on each of the five builds | Checked native identity | Controlled-player / thread result |
|---|---|---|
| 136 / 158 and snapshot writers | Field object/key, manager, TLS realm and native scopes | No local-player equality or OS-thread/FRAME identity established. A realm bit is insufficient. |
| Native action and 650 / 322 / 651 | Action owner actor, manager scope, actor-derived route and native key | Ordinary bed/wait ownership and equality to the controlled actor unproven; caller thread/reentrancy unproven. |
| 652 and server handler | Execution-context actor, field component and native field-key relation | No authority to fabricate a server scope or reuse a client pointer; scheduler/FRAME relationship unproven. |
| 653 | Packet actor key, fresh optional client scope, native manager | No request-key correlation, sleep ownership or originating-call thread guarantee. |
| OS timer detours / special-mode controls | Process timer callers / global native controller owners | No controlled-player restriction or single safe day-clock site. |

Existing 1/331/332 identify the root/active context used by host-owned
policies: ID 1 RVAs are `6D69190/71ACBC0/71AEA50/71B1A40/71B5CA0`, 331 is
offset `E0`, and 332 is `F68` on 2976 / `F70` later. Their checked addresses
do not establish equality between those active-context objects and this
action's actor or manager. Any such equality remains a required live and
native ownership proof, not a pointer-name assumption.

## Why global simulation timescale is excluded

**Checked:** BulletTime's 2976 helper changes definition fields `+20/+24`,
calls native transition `622FF0`, and restores the definition floats. The
transition consumes a uint16 key in DX and enter/exit byte in R8B, looks up
native row data, and adjusts **two** controllers, including transition/reset
state at controller `+14/+18/+1C/+20`. RCX is not consumed in the checked
transition body. No generic callable prototype or player ownership is supplied.

| Build | Native transition | Definition lookup | First / second controller-owner offset | Definition float offsets | Flight call site -> native target |
|---|---|---|---|---|---|
| 2976 | `622FF0` | `4A2890` | `CC0` / `CD0` | `20` / `24` | `88EE01` -> `891EC0` |
| 3392 | `6E14F0` | `554A30` | `CD8` / `CE8` | `1C` / `24` | `974B14` -> `977C00` |
| 3424 | `6E1D70` | `5552C0` | `CD8` / `CE8` | `1C` / `24` | `975344` -> `978430` |
| 3446 | `6E1D60` | `555330` | `CD8` / `CE8` | `1C` / `24` | `975374` -> `978460` |
| 3460 | `6E2900` | `555CF0` | `CD8` / `CE8` | `1C` / `24` | `975EB4` -> `978FA0` |

**Checked data paths:** the transition dereferences existing root ID 1 and
then root `+20` for the controller owner. The definition lookup loads a
manager pointer from `6D6E3E8/71B2BF0/71B4A58/71B7A48/71BBC98`, respectively,
and indexes its `+58` row cache. The mod's temporary definition writes are
not scoped to a controlled actor and restoration does not undo the controller
state already copied by the transition.

The later row/controller offsets differ from the supplied ASI's hardcoded
ones. The first scale is used for both controllers before the second row
value can select a separate value. **Inferred:** the mod's world/player
labels describe intent, not a universal split for every gameplay subsystem.
The separate flight relay, native reset/interpolation and existing frame/UI
composition defeat a single-site safety claim. No simulation ID or Lua
timescale policy is introduced.

## Contract for a later implementation job

The exact implementable outcome of this map is **refusal**: no native call,
hook, write, policy setting or script-facing setter is enabled by these IDs.
The following design constraints are decisions for a later authorized job;
they are **inferred**, not assertions that the required native site exists.

| Proposed surface | Classification | Single-site decision and native obligations |
|---|---|---|
| Existing raw `game.time` observation | Guarded copied read | Reuse 225 and the existing read declaration/build checks. Report the stored snapshot; no native scopes, calls, extrapolation or writes. |
| `game.time.scale(factor)` | Typed host-owned policy, if a site is proven | Adjust only elapsed **world-calendar progress** at one authoritative, freshly owned native site, once per native update. There is no approved site in this map. 136's copied result, 158's UI accumulator, direct 224/225 writes, sky bounds and OS clocks are rejected substitutes. Native realm choice, overrides, clock stamping, publication and gameplay deltas remain native. |
| `game.request.skip_time(hours)` | Typed native action request through its own builder | A proven ordinary sleep/wait action must retain eligibility, native action/key construction, scopes, staged work and subsequent cooldown bookkeeping. 651 establishes the packet builder, but direct invocation skips that action. No call from FRAME is authorized by this map. Do not build packets by hand, bypass through 322/650 flags or invoke 652/653. |

For the proposed scale policy, factor means progress rate: 1 is native speed,
0.5 doubles day length. The conservative initial design permits only finite
`0.1 <= factor <= 1`; freeze, reverse time and acceleration are excluded.
This is a host design bound, not a checked native numeric limit. A later
site must support continuity across changes by scaling elapsed increments,
not repeatedly multiplying an absolute time since an old stamp, and prove
agreement among authoritative time, displayed time and consumers that bypass
136. If it requires multiple independent snapshot/sky writes, retain refusal.

If that site is proven, use the existing [typed policy framework](../../bsx/lua/POLICIES.md):
compiled registry; per-name default-off gate; Changes folder/hash approval;
one script owner; FRAME-only publication of a bounded scalar; a native CDAL
adapter forwarding once with unchanged arguments/results except the approved
adjustment. No Lua runs on the native hook thread. Unknown context, nonfinite
native values, conflicts or lifecycle changes forward unchanged. Native
faults are not swallowed. Preserve caller-live registers, not only the
nominal platform ABI. Do not create the policy entry before its site is proven.

For a later skip request, accept only an integer count of displayed hours,
initially 1-24 as a host design bound. Compute the target through the proven
native action's own calendar logic; do not substitute encoded progress units.
Freshly verify controlled actor, action eligibility and native calling phase;
reject loading/title, changed ownership and unavailable state before sending.
Leave cooldowns, field-time refusal, scripted actions, animations, request
keys, routing and cleanup to the original action. Native approval alone or
the console must not grant access.

If a future caller is proven equivalent to that action, use the equipment
request model's bounded synchronous token around the original builder and
335: exactly one expected native packet, exact owner/route/kind/length,
sender result zero. Return only **queued**, never completed. An absent,
ambiguous or uncertain send must not be retried. 653 lacks the request key;
any completion claim needs separate correlated controlled-action/state and
cooldown evidence. A recent ack, recent FRAME or changed clock alone is
insufficient. Do not invent a sleep-completed event from these observations.

## Cleanup, saves and live acceptance

**Checked:** there are several state copies (globals, component `+450`,
manager, local getter output), native scopes and separate request/cooldown
operations. The sampled mods restore some local hooks/definition/sky state;
that is not a native rollback contract. **Not established:** which snapshots,
mission/research timers or intermediate action state are persisted, whether
all clients observe them atomically, or which reload paths overwrite them.
This map does not claim a complete save-writer trace.

**Required later design:** reset a scalar policy before owner stop, reload,
error, approval loss, title/load transition or teardown, using the framework's
single-owner semantics. Do not restore cached native pointers or overwrite
another writer's state. Do not persist a policy factor or replay a request
after loading. A reset cannot undo time already advanced or gameplay effects
already triggered; skip operations are not rollback by writing an older
snapshot. Cancel queued host work and invalidate all local correlation state
when lifecycle/ownership changes; do not interfere with native in-flight
cleanup. Retain process-lifetime hook behavior where the framework requires it.

No game was started or instrumented for this map. Before any later enablement,
the following checks are required on each supported build:

1. **Observe ordinary actions:** authorized bounded native traces for bed,
   camp/wait, another actor, scripted time changes and refused actions.
   Correlate action owner, controlled identity, field/realm, manager generation,
   caller stack and OS thread through 650/322/651/335/652/653 and 580-582.
   Distinguish zero-send refusal, queue acceptance, application and cooldown.
2. **Establish the scheduler:** compare actual native calling phases with FRAME,
   including concurrent/reentrant and immediate/deferred handling. Do not
   import equipment's thread observation as proof for time requests. Verify
   scope acquisition/release and cleanup on every normal/refusal/fault path.
3. **Establish calendar authority:** compare stored/client/server/field-override
   and displayed times through 03:00, 21:00, midnight, weekday rollover,
   pause/menu/cutscene, sleep and travel. Identify every required writer and
   consumer before accepting one calendar adjustment site. Check smooth factor
   changes and unchanged simulation/UI/OS timing.
4. **Exercise request limits:** current-time equality, one-hour and 24-hour
   targets, cooldown/range/eligibility refusal, queue failure, duplicate ack,
   stale actor, loading and title. Confirm exactly one native action and its
   own cooldown accounting, with no auto-retry or fabricated completion.
5. **Test saves and lifecycle:** save/reload, region/controlled-actor changes,
   death/respawn, script stop/reload/error, approval loss and native/foreign
   time writers. Check mission/research and other elapsed-time consumers,
   persistent state and policy reset separately. Preserve saves before the
   authorized tests; no offline assertion replaces these gameplay checks.

Until those checks establish a suitable site and native ownership/thread
contract, the five-build mapping is complete as research and both proposed
mutation helpers remain unavailable.
