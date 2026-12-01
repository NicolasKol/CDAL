# Counter, transition and calendar call research

**Pass-3 update:** the host now has native-tier `cdal.clock_rate` hooks for
the game's executable callers, with rebased rate changes. This narrower scope
is not JustSkip's original exclusion list. `timeGetTime` is hooked only if
`winmm.dll` is loaded at the first change; the adapter does not retry a later
load. The proposed QPC adapter below is historical research, not a description
of every detail of the current implementation. The calendar and controller
transition services below remain unavailable. See the
clock preview (`bsx/lua/recipes/r1-interact.md`) for the
current examples and their limits.

This is an offline investigation, not a callable Lua service. Two new IDs
identify the native controller transition (1605) and the calendar arithmetic
inside the field-time getter (1606). Their stored addresses are `resolved`,
not verified in game. The complete transition prototype, ownership and
native calling thread are still unknown. No new prototype is claimed and no
service is enabled.

**Checked** below means inspected instructions or exact byte matches in the
named image. **Inferred** means a design or interpretation needing further
evidence. An RVA is an address relative to the loaded game image. A thread
that reads a clock need not be the game thread. The companion
[site inventory](time-sites.md) lists the instruction-aligned direct
references found by the offline scans, including the ones whose purpose and
thread remain unknown.

## Images and method

The seven images were opened read-only, one at a time. Each PE timestamp and
image size was checked against its corresponding build record. The 2976 and
3392 inputs were `.cddump` files; the remaining inputs were the supplied
`.exe` files. Each scan process set BelowNormal priority. The selected ASIs
were read as data, never loaded. These findings do not validate a mod on a
build for which its own installer uses old hardcoded addresses. The selected
ASIs and SHA-256 values are:

| Mod and file | SHA-256 |
|---|---|
| JustSkip `2175-8/JustSkip.asi` | `37c933491632d779f521ee17f76910323a135f5690f2f78d64fea575f2af466d` |
| BulletTime `16191-1.0.6/BulletTime.asi` | `d8099935a0687acd5586ad528f3e964f9ac29fb9a15d3866b560871f6d1a7391` |
| Timescale `15650-1.4/CrimsonDesertTime.asi` | `5b47ceceb358cc0ff0d4e82d62423acb82b75640b621378b0b5153ec7279827d` |

For the native controller transition, scan `E8` calls and `E9` tail jumps
targeting the entry, then decode each candidate from its PE runtime-function
start. Search non-executable sections for an absolute pointer to the entry as
an additional lead. For clock imports, scan RIP-relative `call [IAT]` and
`jmp [IAT]`, decode from the runtime-function start where one exists, and
look for RIP-relative pointer loads. Also search relative direct calls to the
two possible QPC jump thunks. Search short jumps to IDs 136, 140 and 1605.
The ASI return-address list and its update path were inspected separately.
These scans do not prove the absence of dynamically resolved exports, other
modules, unusual indirect call forms, generated code, inlined callers, or
split/protected paths that cannot be decoded from a recorded function start.

The exact ID-1605 old and later entry signatures each match one applicable
image entry and zero non-applicable images; the ID-1606 28-byte pattern
matches once in every image. The existing patterns for 136, 140, 333 and 1602
also resolve uniquely to their recorded RVAs in each supplied image. A unique
signature establishes an address, not a prototype or permission to call it.

## JustSkip: counter calls and exclusions

**Checked, selected ASI:** JustSkip `2175-8`'s counter detour starts at ASI
RVA `1120`. A null output returns zero. At `1142` it reads the return address
of the intercepted caller and, at `1155`-`115E`, tests whether it is in a
half-open `[module base, base + SizeOfImage)` range. For a match it forwards
to the original counter without scaling. The initialization at `37C6`-`382E`
looks up these eight modules **only if already loaded**:

`version.dll`, `OptiScaler.dll`,
`amd_fidelityfx_framegeneration_dx12.dll`, `amd_fidelityfx_dx12.dll`,
`sl.dlss_g.dll`, `sl.common.dll`, `sl.interposer.dll`, and `d3d12core.dll`.

The helper at `1060` obtains a module handle and module information, then
stores its base and end. It does not identify particular game functions.
The observed startup snapshot does not establish correct behavior after a
module unload, reload or later load. The recorded return address is the
actual caller return site; an intervening trampoline can change attribution.

The Windows x64 QPC contract takes a caller-owned writable eight-byte
`LARGE_INTEGER` pointer in RCX and returns a 32-bit `BOOL` in EAX. The
storage must remain valid for the call; these instructions do not establish
that the pointer can be retained. `GetTickCount` and `timeGetTime` take no
arguments and return a 32-bit count in EAX; `GetTickCount64` takes no
arguments and returns a 64-bit count in RAX. The 32-bit counts wrap. These
are Windows exports, not game functions to assign a CDAL ID.

On the enabled, non-excluded path the ASI calls the original counter once,
acquires an exclusive SRW lock, and computes, for a positive elapsed count,
`virtual_base + truncate((real_now - real_base) * factor)`. A nonpositive
elapsed count returns the virtual base. On its first initialized sample it
sets both bases to the real count. The rate-update helper at `3480` takes the
same lock, samples the original counter, advances the virtual base with the
old factor, then replaces the real base and factor. This makes the three
values a coherent update relative to that lock. The enabled detour does not
check the original counter's success before returning success; that behavior
is an observed limitation, not a model for a future adapter. Disabled and
excluded paths forward to the original; switching between forwarded and
synthetic values needs separate continuity analysis.

**Checked, game images:** each has one named QPC import and one named
`timeGetTime` import. The table counts static RIP-relative QPC import calls
that decode on an exception-function boundary, plus two possible import
jump thunks that have no recorded function boundary. The latter were checked
as byte candidates only; no direct `E8`/`E9` callers to them were found.
Neither `GetTickCount` nor `GetTickCount64` occurs as a NUL-terminated ASCII
import/name in these images. This does **not** exclude dynamic resolution or
calls from other loaded modules.

| Build | QPC IAT / timeGetTime IAT | QPC calls / possible jumps | QPC sites inside ID 140 | timeGetTime sites |
|---|---|---|---|---|
| 2976 | `51EB4D0` / `51EC5C8` | 188 / 2 | `AD137C`, `AD13BD` | `47C5A1C`, `47FD6D4` |
| 3392 | `55864E0` / `55875D0` | 190 / 2 | `BDBB2C`, `BDBB6D` | `4AC9DAC`, `4B01A64` |
| 3424 | `55884E0` / `55895D0` | 190 / 2 | `BDC32C`, `BDC36D` | `4ACB76C`, `4B03424` |
| 3446 | `558A4E0` / `558B5D0` | 190 / 2 | `BDC3EC`, `BDC42D` | `4ACD06C`, `4B04D24` |
| 3460 | `558E4E0` / `558F5D0` | 190 / 2 | `BDD71C`, `BDD75D` | `4AD0B9C`, `4B08854` |
| 3462 | `558F4E0` / `55905D0` | 190 / 2 | `BDD71C`, `BDD75D` | `4AD117C`, `4B08E34` |
| 3479 | `558F4E0` / `55905D0` | 190 / 2 | `BDD6EC`, `BDD72D` | `4AD10AC`, `4B08D64` |

The following QPC instructions are also inside existing named loading
functions. Their names identify the code path, not the caller's OS thread or
whether a particular invocation occurs during a save load:

| Build | 39 `QueueRequest` | 180 `Update` | 245 `Finish` |
|---|---|---|---|
| 2976 | `778F7E` | `77A134` | `77D48E` |
| 3392 | `852C7E` | `8543C7` | `8574BE` |
| 3424 | `8534AE` | `854BF7` | `857CEE` |
| 3446 | `8534DE` | `854C27` | `857D1E` |
| 3460 | `853E7E` | `8555C7` | `8586BE` |
| 3462 | `853E7E` | `8555C7` | `8586BE` |
| 3479 | `853E7E` | `8555C7` | `8586BE` |

The two QPC calls in ID 140 are on the timer update path. The first supplies
a local counter used to calculate elapsed time; the second writes the timer's
new baseline. They execute on whichever thread entered that native update.
ID 217 directly calls 140 on all seven images. BSX `FRAME` observes entry to
ID **33**, `Game::Update`, before its original call; 33 is an ID, not a BSX
event number. This alone does not establish that a FRAME callback occurs
after 140, or that every QPC caller is on FRAME. The other listed counter
callers and both `timeGetTime` callers have no established thread identity or
complete lock context. An export detour sees calls from other modules too.

The checked direct timer path and two caller layers are below. Each entry is
`caller function: call instruction`; the left column is ID 217 calling 140.
Neither unnamed outer function is identified as ID 33 by these checks, and
this table alone does not establish their thread.

| Build | 217 -> 140 | Caller -> 217 | Caller -> previous function |
|---|---|---|---|
| 2976 | `AD2380: AD23BA` | `617290: 6173ED` | `3F41240: 3F412E1` |
| 3392 | `BDCB70: BDCBAA` | `6D4390: 6D44FC` | `42374D0: 4237571` |
| 3424 | `BDD370: BDD3AA` | `6D4C10: 6D4D7C` | `4238E90: 4238F31` |
| 3446 | `BDD430: BDD46A` | `6D4C00: 6D4D6C` | `423A790: 423A831` |
| 3460 | `BDE760: BDE79A` | `6D57A0: 6D590C` | `423E2C0: 423E361` |
| 3462 | `BDE760: BDE79A` | `6D57A0: 6D590C` | `423E8A0: 423E941` |
| 3479 | `BDE730: BDE76A` | `6D57A0: 6D590C` | `423E7D0: 423E871` |

ID 333 (`GameClock::GetMilliseconds`) reads realm-dependent clock state and
has a tail path to another native clock helper. It is not itself an OS QPC
export and its call sites do not establish that every result comes from QPC.
Its existing seven-build prototype takes no arguments and returns `u64` in
RAX. ID 140's existing prototype describes a frame-owner pointer in RCX and
no useful result on the five builds listed in its metadata; it was not
extended to the other two by this investigation.
ID 1602 stores the result of a later timer-scale calculation; editing that
store changes neither the OS-counter contract nor every clock consumer.

### Possible host contract, not implemented

**Inferred:** a future native-tier `submit_counter_rate(factor)` could accept
only a copied finite scalar at a bound FRAME and publish a coherent immutable
snapshot. A native OS-export adapter would run on each actual caller's
thread, call the original QPC exactly once, preserve failure and output
behavior, and use the current return address and current, lifetime-safe
excluded-module ranges before deciding whether to scale. No Lua, allocation
or logging should run on that hook path. The original trampoline must avoid
recursion. The adapter calls the Windows export, not a game ID.

On a rate change, sample the real clock and rebase the synthetic value using
the previous factor before atomically publishing `{real_base, virtual_base,
factor, generation}`. The implementation still needs a bounded concurrent
publication scheme, wrap/overflow and out-of-order sample rules, safe hook
coexistence, module load/unload handling and an explicit policy for
transitioning to forwarded values. Cancel pending publications on reload or
unload and retire state only after in-flight calls finish. `accepted` would
mean the request was published, not that any gameplay action completed.
Static references do not prove parity with all process-wide callers, and the
separate `GetTickCount`, `GetTickCount64`, and `timeGetTime` adapters need
their own measured consumer and width/wrap contracts.

## Bullet-time: two-controller transition

**Checked:** ID 1605 enters directly at the table's RVA, rather than an entry
jump. Its entry consumes a 16-bit definition key in DX and an enter/exit
byte in R8B. A key of `FFFF` exits early. The body obtains a native definition
row and reads the two floats listed below. It obtains the existing root through
ID 1, follows root `+20`, and updates two controller objects. The enter and
exit branches write their interpolation state, including `+14`, `+18`, `+1C`
and `+20`; the second definition value may select a separate value for the
second controller. The state persists after the definition row is restored.

| Build | ID 1605 | Row lookup | Row floats | Owner's two controller pointers |
|---|---|---|---|---|
| 2976 | `622FF0` | `4A2890` | `+20`, `+24` | `+CC0`, `+CD0` |
| 3392 | `6E14F0` | `554A30` | `+1C`, `+24` | `+CD8`, `+CE8` |
| 3424 | `6E1D70` | `5552C0` | `+1C`, `+24` | `+CD8`, `+CE8` |
| 3446 | `6E1D60` | `555330` | `+1C`, `+24` | `+CD8`, `+CE8` |
| 3460 | `6E2900` | `555CF0` | `+1C`, `+24` | `+CD8`, `+CE8` |
| 3462 | `6E2900` | `555CF0` | `+1C`, `+24` | `+CD8`, `+CE8` |
| 3479 | `6E2900` | `555CF0` | `+1C`, `+24` | `+CD8`, `+CE8` |

The row lookup takes a pointer to the key in RCX on 2976, but receives the
key in EDX on later builds. Its native row-cache and loading paths mean a row
is not an owned host allocation. The transition's own use of incoming RCX,
R9, possible stack arguments, return meaning, row lifetime, caller-held
scopes and reentrancy are not completely classified. Do not represent the
unknown result as `void` or infer a supported native-call ABI from DX/R8B.

The scan found five instruction-aligned direct calls on each build, in two
enclosing native routines. No absolute pointer to the transition entry was
found in the scanned non-executable sections. The first two calls in the
first routine pass zero in R8B with an existing key; its third passes one and
uses another key selected by the native routine. The second routine likewise
passes zero
for an old key and one for a new key. **Their actual thread, native lock and
pointer ownership are unknown**, including whether either is a safe
host-owned phase. The two containing routines each have one found direct
caller. Each of those callers is also stored in slot `+0x10` of a native
RTTI-backed acknowledgement vtable. The first has the class name
`pa::TrocTrEnableSpecialModeAck`; the second is
`pa::TrocTrDisableSpecialModeAck`. Thus the observed native route goes through
an acknowledgement receiver, not a demonstrated host-owned FRAME request.
The names and slot are checked; the delivery thread, complete packet/context
contract, ownership and in-game timing remain unknown. Never fabricate an
acknowledgement or call either receiver as a shortcut.

| Build | Enable-ack receiver / vtable | Disable-ack receiver / vtable |
|---|---|---|
| 2976 | `C14F10` / `5607DB0` | `C152F0` / `5607D50` |
| 3392 | `D42CA0` / `5986908` | `D43140` / `5986928` |
| 3424 | `D434A0` / `59889C8` | `D43940` / `59888E8` |
| 3446 | `D43560` / `598A9F8` | `D43A00` / `598AA18` |
| 3460 | `D449A0` / `598E920` | `D44E40` / `598E940` |
| 3462 | `D449A0` / `598F920` | `D44E40` / `598F940` |
| 3479 | `D44970` / `598F920` | `D44E10` / `598F940` |

The bounded direct-call scan found no instruction-aligned direct references
to these two acknowledgement receivers; on 3462 it also found one unaligned
candidate jump at `92A4BB` to the disable receiver. It may be embedded data
and needs separate boundary verification.

| Build | Five direct call RVAs, in the order above |
|---|---|
| 2976 | `622127`, `6221D8`, `6221F0`, `622AAD`, `622AC4` |
| 3392 | `6E06C7`, `6E0778`, `6E07B3`, `6E10AD`, `6E10C4` |
| 3424 | `6E0F47`, `6E0FF8`, `6E1033`, `6E192D`, `6E1944` |
| 3446 | `6E0F37`, `6E0FE8`, `6E1023`, `6E191D`, `6E1934` |
| 3460 | `6E1AD7`, `6E1B88`, `6E1BC3`, `6E24BD`, `6E24D4` |
| 3462 | `6E1AD7`, `6E1B88`, `6E1BC3`, `6E24BD`, `6E24D4` |
| 3479 | `6E1AD7`, `6E1B88`, `6E1BC3`, `6E24BD`, `6E24D4` |

**Checked, retained BulletTime ASI:** `CreateThread` at ASI `3DF9` starts
worker `23C0`. Worker paths call helper `1740` at `33B5` and `39BD`; its
exit helper `2190`, called by that worker at `32BA`, also calls `1740`.
Thus these observed ASI calls run on the mod-created worker, not a proven
native game loop. The helper checks a cached manager/key/row identity,
temporarily changes memory protection, saves the original `+20/+24` bits,
writes its two values, calls the 2976 transition at ASI `18AE`, restores the
bits, and restores protection. Those checks are not a native row ownership
lock. A fault or concurrent reader/writer is not proven safe, and the mod's
2976 offsets differ on later builds.

### Possible host contract, currently refused

**Inferred:** a future `submit_controller_transition(enter, first, second)`
would accept copied finite scalar values only, queue a request, and invoke ID
1605 only at a separately proven native phase on the appropriate thread. It
would need a native key source, a fresh matching root and row, native lifetime
and synchronization for the row and both controllers, and an exception-safe
restore that cannot overwrite a replacement row or another writer. It must
cancel before execution on unload, reload, save/load or owner change, and
distinguish `queued`, `called`, and an independently observed controller
outcome. The native return alone is not completion. No such ownership,
thread, reentrancy or safe restoration contract was established here, so the
service must return unavailable without writing or calling the transition.

## Timescale: the calendar calculation and other readers

ID 136 (`FieldTime::GetTime`) takes a live field object in RCX and a writable
32-byte output pointer in RDX; the existing prototype metadata covers the
five builds listed in that metadata, not automatically the last two. Its
local result may come from a field override or a realm-dependent snapshot.
The new ID 1606 identifies the exact 28-byte Timescale replacement inside its
extrapolating path. The instruction sequence reads the 16-bit speed at
`[rsp+36]`, saves R9 to `[rsp+38]`, and computes the decoder input
`RAX + (R9 - R10) * speed`. Here RAX is encoded base progress, R9 is the
selected current clock and R10 is the saved stamp. It is a local output, not
a write to both global snapshots. The checked ASI's relay `EC00` supplies the
encoded base, current clock, snapshot stamp and speed to helper `E280`, then
places the helper's adjusted progress back into the native calculation.
`E280` takes an exclusive SRW lock, uses shared mode-dependent accumulation
and rebase state, and releases the lock before returning. Its state is not
proven scoped to a realm, field or individual reader. It is not proof that
the game has one authoritative calendar reader.

| Build | ID 136 | ID 1606 | ID 140 | ID 333 | ID 1602 |
|---|---|---|---|---|---|
| 2976 | `20E55A0` | `20E567A` | `AD1300` | `1416B80` | `AD181F` |
| 3392 | `22A0B20` | `22A0BF6` | `BDBAB0` | `15F3870` | `BDBFD2` |
| 3424 | `22A1DA0` | `22A1E76` | `BDC2B0` | `15F49A0` | `BDC7D2` |
| 3446 | `22A2F50` | `22A3026` | `BDC370` | `15F5550` | `BDC892` |
| 3460 | `22A63D0` | `22A64A6` | `BDD6A0` | `15F8660` | `BDDBC2` |
| 3462 | `22A63D0` | `22A64A6` | `BDD6A0` | `15F8660` | `BDDBC2` |
| 3479 | `22A6380` | `22A6456` | `BDD670` | `15F8610` | `BDDB92` |

**Checked:** direct call sites to 136 include ID 158 (`FieldTime::Tick`),
ID 1211 (`FieldTime::CopyScopedSnapshot`), and the existing time-request
wrappers 650 and 1210. The table names their direct call instructions. ID
1211 has a scoped path calling 136 and other paths that copy or advance a
different snapshot. ID 158 also has its own clock/accumulator path. The Lua
`game.time()` read copies the raw client snapshot 225 and does not call 136.
The site inventory also includes calls from legacy ID 147, reached by an
enchanted-item extraction operation; its old `CommitTransaction` name does
not make that function a general inventory-commit API. Thus changing 1606
cannot establish consistent time across these readers and
writers. Caller ownership, thread and scopes are not established for the full
site inventory. The request wrappers remain observations, not permission to
make a time skip, alter sleep eligibility, or fabricate any packet.

| Build | 158 -> 136 | 1211 -> 136 | 650 -> 136 | 1210 -> 136 |
|---|---|---|---|---|
| 2976 | `A384EC` | `21A1E77` | `A38A14` | `A388B3` |
| 3392 | `B3E1D8` | `236753F` | `B3E6C4` | `B3E563` |
| 3424 | `B3E9D8` | `23687CF` | `B3EEC4` | `B3ED63` |
| 3446 | `B3EA98` | `236997F` | `B3EF84` | `B3EE23` |
| 3460 | `B3F4A8` | `236D0AF` | `B3F994` | `B3F833` |
| 3462 | `B3F4A8` | `236D3BF` | `B3F994` | `B3F833` |
| 3479 | `B3F478` | `236D36F` | `B3F964` | `B3F803` |

**Checked, retained Timescale ASI:** its QPC relay at `8700` forwards the
original unchanged. Separate tick relays use their own baselines and factor;
the `GetTickCount64` path at `8610` uses 64-bit arithmetic, while the 32-bit
paths use 32-bit arithmetic. Its calendar relay and OS-tick paths are
different interventions. See [TIME_FLOW](../TIME_FLOW.md) for the clock
layout, nonlinear day encoding and native time-request limitations.

### Possible host contract, currently refused

**Inferred:** `submit_calendar_rate(factor)` could accept a copied finite
scalar at FRAME, but there is no proven host-owned site or phase at which to
call ID 136 or mutate its inputs. A future adapter would need fresh field and
realm identity, native ownership, continuity when the stamp or factor changes,
overflow and backward-clock handling, and separate state for independent
streams and overrides. It would have to cancel stale generations on load,
character/field change, reload and unload. Report a published request
separately from a measured change in native calendar consumers. Until those
contracts are established, return unavailable and keep the existing typed
`game.time.scale` and sleep/time-skip refusals. Do not invoke save IDs,
fabricate packets or force sleep success.
