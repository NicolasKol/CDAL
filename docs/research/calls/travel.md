# Travel calls: packed position, catch release and marker paths

This is an **offline research contract**, not a service implementation or permission to call game code. No game was started. **Checked** means the stated instruction, entry, target or PE data was inspected in the named image; **inferred** identifies an interpretation or a possible design; **reported** comes from a mod's supplied files. An RVA is an address relative to the game image. [The witness index](travel-witnesses.md) lists the direct references and selected route call sites for each image, with the limits of the scan.

The most useful findings are:

1. ID 1664 is a client transform-component virtual entry. Two native calls in the same RTTI-identified component method pass the byte values `4, 0, 0`. Its body can decline to store a request and has no established completion return.
2. The normal frame-loop path calls the timer, then a phase dispatcher, then a phase method which calls ID 33. If that path selects one of the checked phase objects, the calls are nested on the **same thread**. This does not prove every invocation of either hook, its lock state, or equivalence of the two phases.
3. The four Bounty branches call the same new research ID 1665, but the result pointer is not a second actor pointer. The watchdog and transition paths use different reason values. A second call in the watchdog method and a call inside the server teleport function remain separate. A delayed replay is not established.

## Sources and address identity

Seven images were examined: 2976, 3392, 3424, 3446, 3460, 3462 and 3479. The PE timestamp and image size of each matched its database; a single read-only image was open at a time.

The 1664 signature is the primary `ClientTransformSyncActorComponent` RTTI vtable plus slot `+0x1E8`, checked to begin with an entry jump. The new 1665 entry has a separate long wildcarded entry signature. Official CDAL resolution found one correct match per build for both. The existing 33, 140, 172 and 217 signatures and the route entries 1120-1123, 1133-1135 and 1141 each also had at least one uniquely resolved variant on every image. These are address witnesses, not in-game validation.

## Packed position (ID 1664)

**Checked:** ID 1664's entry jumps to a body which saves RCX, RDX, R8B and R9B, reads the fifth byte at entry `RSP+0x28`, acquires a native owner scope, invokes a helper and releases the scope. RCX is the client transform component; RDX points to 16 bytes read synchronously by the helper: float32 X/Y/Z at `+0/+4/+8` and signed int16 X/Z cells at `+0xC/+0xE`. For its calculations the helper adds `1000.0 * cell` to X and Z. Exact packing, rounding and range treatment for arbitrary external coordinates are not established.

The helper makes three float-related checks and may return without writing. In one owner-flag path it compares the previously stored byte against R8B and also may return without writing. On a storing path it copies all 16 input bytes into the component, stores the requested byte and two other bytes, and invokes an owner virtual function. The storage begins at component `+0x590` on 2976 and `+0x5AC` on the later six builds. These fields are observation witnesses, not stable writable offsets for a script. The body releases native scope state after the helper; the checked native callers do not use its return as move confirmation. The meanings of the bytes, the full rejection behavior, later consumer, and authoritative server or physics result remain unknown. No `prototype` is added for 1664.

The two direct native call sites in each image are listed in the [witness index](travel-witnesses.md#direct-native-references). Both are in primary `pa::ClientTransformSyncActorComponent` vtable slot `+0xC0`. They construct a local 16-byte record and pass the component in RCX, its address in RDX, `R8B=4`, `R9B=0`, and a zero fifth byte. This is an argument **shape**, not a general right to synthesize a destination. The method has further owner and state checks and native scope operations; its caller, runtime thread, all indirect calls to slot `+0x1E8`, lifetime and reentrancy are not established. The E8/E9 scan cannot prove that there are no virtual or protected callers.

In addition, the [indirect call index](travel-witnesses.md#indirect-transform-slot-candidates) records 13 on 2976 and 12 on each later image with a component reached through `+0x1A0`, a `+0x1E8` virtual call, R8B 4 and R9B 0. The fifth byte is zero at most of them and one at two sites per build. If the object is the client component with the ID-64 vtable, its slot targets 1664; that dynamic type and the caller threads were not observed. The scan covers only one indirect-call encoding and is not exhaustive.

A later observation of the controlled actor's position, using a freshly owned actor/transform snapshot and the same world convention, can show a local position change. It does not by itself prove server acceptance, collision/streaming readiness, carried-actor movement or durable success. Correlate actor full key and world generation, request number, pre/post positions, native priority/rejection, later position stability and the server/physics path in an in-game trace before defining a success result. A normal return or a write to the component's request field is not completion.

### Timer and FRAME relationship

The table shows **checked** synchronous call sites. `Timer call` is inside ID 217; `dispatcher call` is a later direct call inside 217; `phase slot` is the dispatcher's indirect `call [vtable+0x18]`. That slot selects one of seven indexed phase objects. On each image the primary vtables of `ClientPhase_CommonPlay` and `ClientPhase_LivePlay` point at one method which directly calls 33; `ClientPhase_Terminate` points at the other. Their call-site RVAs are listed as `33 calls`. The dispatcher must actually select such a phase for the nested path to occur.

| Build | ID 217 | timer call -> 140 | dispatcher call -> dispatcher | phase slot call | 33 calls |
|---|---|---|---|---|---|
| 2976 | `AD2380` | `AD23BA` -> `AD1300` | `AD2EAF` -> `A0DD00` | `A0DF54` | `A0B1EF`, `A0C8B7` |
| 3392 | `BDCB70` | `BDCBAA` -> `BDBAB0` | `BDD575` -> `B13470` | `B13699` | `B10B60`, `B121A7` |
| 3424 | `BDD370` | `BDD3AA` -> `BDC2B0` | `BDDD75` -> `B13C70` | `B13E99` | `B11360`, `B129A7` |
| 3446 | `BDD430` | `BDD46A` -> `BDC370` | `BDDE35` -> `B13D30` | `B13F59` | `B11420`, `B12A67` |
| 3460 | `BDE760` | `BDE79A` -> `BDD6A0` | `BDF165` -> `B14740` | `B14969` | `B11E30`, `B13477` |
| 3462 | `BDE760` | `BDE79A` -> `BDD6A0` | `BDF165` -> `B14740` | `B14969` | `B11E30`, `B13477` |
| 3479 | `BDE730` | `BDE76A` -> `BDD670` | `BDF135` -> `B14710` | `B14939` | `B11E00`, `B13447` |

In that selected path ID 140 has returned before the phase dispatcher enters ID 33, and ordinary synchronous calls remain on the caller's thread. BSX sends FRAME at the ID-33 before-call hook. Many instructions and native operations intervene; the timer-return phase is not the same point as the FRAME callback. The two direct callers of 33 are indexed above, and indirect entry, other paths, thread migration between separate calls, lock ownership and reentrancy are not excluded by this static evidence. A thread-ID/stack trace must record actual ID-140 return and the matching BSX FRAME across startup, title, load, travel, pause and teardown. Do not label every FRAME callback equivalent to the mod's timer hook on this evidence.

### Marker source and five copy candidates

ID 172 takes a marker controller in RCX and a pointer to three float32 values in RDX. ID 1248 is its changed-position path: after tolerance checks it copies the three incoming values to controller `+0xE0/+0xE4/+0xE8`. It has 21 direct reference candidates on 2976 and 22 on each later image, all listed in the witness index. The world-map resource path ID 1133 supplies one call on 2976 and two later; other callers supply other positions. None of these facts identifies a controlled player or proves that the changed value came from a user-selected teleport destination. The existing prototype for 172 covers only its previously checked builds; this work does not extend it.

The old Map Marker Teleport file's copy pattern has the following five **checked instruction** locations. At each, the same 12-byte copy transfers three 32-bit fields from RDI to RDX; that instruction is not ID 1248. In all seven images, candidate 1 advances RDI by 12 bytes in a collection loop; candidate 2 advances its traversal register RBX by 16 bytes; candidate 3 advances RDI by 16 bytes; candidates 4 and 5 lie in the same collection-building function, with candidate 4 advancing RDI by 20 bytes. The destinations are formed from a collection base plus `12 * count`. Those facts establish generic collection-copy contexts, not a unique map-marker producer; candidate 5's route through its loop still needs a full source trace.

| Build | ID 1248 | Candidate 1 | Candidate 2 | Candidate 3 | Candidate 4 | Candidate 5 |
|---|---|---|---|---|---|---|
| 2976 | `DECB67` | `AA4F15` | `179A7BD` | `17FA8F3` | `1EEE607` | `1EEE71A` |
| 3392 | `F93397` | `BAEC76` | `18CBE1E` | `1932C03` | `209A939` | `209AA4E` |
| 3424 | `F94537` | `BAF476` | `18CD07E` | `1933E63` | `209BB99` | `209BCAE` |
| 3446 | `F94A07` | `BAF536` | `18CDC4E` | `1934A33` | `209CBC9` | `209CCDE` |
| 3460 | `F96097` | `BB04C6` | `18D0D5E` | `1937BF3` | `209FF99` | `20A00AE` |
| 3462 | `F96097` | `BB04C6` | `18D0D5E` | `1937BF3` | `209FF99` | `20A00AE` |
| 3479 | `F96047` | `BB0496` | `18D0D0E` | `1937BA3` | `209FF49` | `20A005E` |

The mod's separate player-capture pattern has zero matches on these seven images according to the travel gap scan. Identify the producer, identity, lifecycle and purpose of each candidate before promoting any of them as a marker. The g9 observer's separate scalar cells can interleave; a grouped three-float capture would still require proof that the source remains valid while copied and that the call represents the desired marker.

## Bounty catch update and delayed recovery

New ID 1665 `CatchActorComponent::UpdateCatchState` identifies the same native entry reached by all four sites. The following table shows each checked branch site and its direct call to 1665. The rightmost call is another call from the server teleport body ID 318. It is a witness of native code, **not** permission to fabricate a 318 descriptor.

| Build | 1660 site -> call | 1661 site -> call | 1662 site -> call | 1663 site -> first call | 318 -> 1665 call |
|---|---|---|---|---|---|
| 2976 | `2329182` -> `23291A3` | `9857042` -> `9857063` | `156F1CB` -> `156F1EA` | `20AE628` -> `20AE669` | `2BCE0E7` |
| 3392 | `250FDD2` -> `250FDF3` | `967143D` -> `967145E` | `178393B` -> `178395A` | `22668D8` -> `2266919` | `2E65656` |
| 3424 | `2511062` -> `2511083` | `97BF132` -> `97BF153` | `1784A6B` -> `1784A8A` | `2267B18` -> `2267B59` | `2E66E56` |
| 3446 | `2512212` -> `2512233` | `9536C42` -> `9536C63` | `178561B` -> `178563A` | `2268CC8` -> `2268D09` | `2E687A6` |
| 3460 | `2515992` -> `25159B3` | `94CE5A2` -> `94CE5C3` | `178872B` -> `178874A` | `226C088` -> `226C0C9` | `2E6C2F6` |
| 3462 | `2515CA2` -> `2515CC3` | `95B8B52` -> `95B8B73` | `178872B` -> `178874A` | `226C088` -> `226C0C9` | `2E6C636` |
| 3479 | `2515C52` -> `2515C73` | `96487D2` -> `96487F3` | `17886DB` -> `17886FA` | `226C038` -> `226C079` | `2E6C5E6` |

At 1660 and 1661 the native caller obtains the catch component through its owner, supplies a local writable result to RDX, clears XMM3, sets R8B to 1 and places reason byte 9 at caller `[rsp+0x20]`, which is callee entry `RSP+0x28`. The 1662 transition uses the same flag, zero float and reason 9 with a different local result address. At 1663 the first watchdog path passes the component directly, a local result, R8B 1, the checked native constant `-1.0f` in XMM3 and reason 1. The callee saves the component and output pointer, writes a 32-bit result, consults component fields including `+0x28/+0x38`, uses the owner's key, and can acquire native scopes and use thread-local realm-dependent lookup before changing reciprocal catch state. The precise meanings and owners of all actor-related keys, output values, flags and all return paths are not complete. **RDX is output storage, not an actor pointer.** No `prototype` is added for 1665.

The containing watchdog method is existing ID 1036. It has a **second** distinct call to 1665 with `-1.0f` and reason 1 after a separate virtual predicate; the branch at 1663 skips the first decision block, not this second call. The ID-318 server teleport body also calls 1665 with reason 2 and a native floating value on all seven images. The scan found 26 direct E8/E9 references to 1665 on 2976 and 27 on each later image, including these four sites; the witness file lists them, and many callers remain unnamed. The independent 318 and later 1036 calls demonstrate why replaying one guessed reason-9 call later is not equivalent to replaying the native sequence.

One further [checked native range on every build](travel-witnesses.md#one-native-range-with-both-calls) contains both a direct 1665 call with R8B 0 and reason 4 and a conditional transform `+0x1E8` virtual call with `4, 0, 0`. The component class, branch correlation, actor equality and runtime execution order are unknown; the same containing function is not proof that both calls happen for one travel action.

**Reported:** the supplied Bounty Teleportation release uses an early hold interval and attempts recovery when a teleport does not follow. Its reported behavior is an observation about that mod, not a checked native replay contract. The static callers execute on their own caller's thread; the concrete OS threads, loops, caller-held scopes, ownership of component and actor references across the delay, control/target correspondence, reentrant updates and unload/character-switch behavior are unproven. Suppression can leave changed state after a transition. Do not retain a raw actor/component/result pointer for replay, fabricate actor-pair arguments, or treat a previously learned key as current ownership.

## Proposed host-side contracts: currently refused

These are **inferred future designs**, not implemented APIs or authorization to call the listed functions.

1. **`NativeTimerDispatch`** would accept only a copied, bounded destination and a request token, queue at most one action and consume it on a native timer-return invocation. After proving coordinate packing and native phase safety, it would reacquire the current controlled actor and its current client transform component, then call ID 1664 with the checked `4, 0, 0` values. It must refuse unknown builds, missing ID or signature, nonfinite/out-of-range coordinates, stale actor/world generation, changed ownership, invalid component, wrong thread/phase or unresolved in-flight request. It would report `requested` separately from a later controlled-position observation and mark ambiguous requests unknown rather than retrying. Cancel queued work on title/load, actor change, script reload/stop or teardown. This contract cannot yet be implemented safely: packing edge cases, native receiver lifetime, acceptable phase, rejection and authoritative completion are missing.
2. **`NativeCatchReleaseReplay`** would accept only a copied correlation token and retain bounded scalar keys/reason values from a proven native event; scripts would never provide pointers. It would have to reacquire both live actor identities and the current catch component, reproduce the actual skipped call's original flag, float, reason and native result storage exactly once on a proven native catch phase, and cancel on teleport completion, release, actor/world generation change, title/load, reload or timeout. It must separately distinguish requested, observed release and unknown outcome. This is presently **unavailable**: there is no proven owner-thread site, delayed-reference lifetime, pair identity, idempotence or equivalence in the presence of the other 1036/318 calls. A timeout alone cannot authorize replay.

## Follow-up needed

Trace the two direct 1664 paths and indirect slot users with controlled actor generation, requested bytes, later producer/consumer and resulting server/physics position; compare timer-return and FRAME thread IDs and stacks. Trace each release path, the two ID-1036 calls and ID-318's reason-2 call with native scopes, pair keys and early-hold/timeout behavior. Resolve the five collection-copy producers. Repeat on character switch, reload, ordinary travel, interruption, no-teleport recovery and teardown. Until then no success, safe delayed replay or in-game compatibility is claimed.
