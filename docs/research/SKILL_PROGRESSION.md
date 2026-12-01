# Skills and character progression

**Result: no safe enabled skill-point multiplier, free-respec policy, skill-list read or available-point read is established. Keep those Lua operations unavailable.** A normal respec belongs on the game's own client validation/builder path; a gain multiplier would be a typed native policy. Neither is a raw memory edit, a fabricated packet or a call to a server receiver. This change adds research IDs 740-749 and no BSX Lua host implementation.

The separate [Trinity pattern review](TRINITY_PATTERN_REVIEW.md) identifies ID 1337 as a function that converts and consumes a Skill-row vector before a native packet path. Its request meaning and complete call contract remain unknown; it does not establish a safe skill-list read or mutation.

The gain/reset/receiver/component map below is checked on five builds. **The wider mod map is incomplete:** the authorized 3424 executable became unavailable after the initial five-build scans and disassembly had been saved. The later client-builder and definition investigations could therefore only continue on four images. Missing cells are not inferred addresses, and no builder ID is allocated from that incomplete evidence. The unallocated semantics and remaining checks below are explicit refusal conditions.

## Scope and evidence

The retained files studied are JiNeng 1.5 (mod 3476, file 16232), UnlimitedRespec 1.0 (3614, file 16504), FasterSkillPoints 1.0.7 (1020, file 15221), and SkillMenuFix version 2 (3466, file 15474; the retained folder is named `SkillMenuFix-ReducedLag-NoVideos-1.0.0.2850`). Other releases are not covered. CDAL's capability and Lua-gap tables supplied leads; their older hook matches are not automatically attributed to these particular ASIs.

**Checked** means offline bytes, disassembly, native caller or RTTI evidence in the named image. All addresses are hexadecimal **RVAs**, with preferred game base `0x140000000`; ASI RVAs use preferred base `0x180000000`. Add the module's actual load base for a live address. **Inferred** identifies an analysis name or proposed design. **Unestablished** means it cannot be used as an implementation contract. No gameplay, live pointer, runtime thread or persistence observation was performed.

Inputs were the 2976 and 3392 memory dumps and the 3424, 3446 and 3460 executables. Each image's PE timestamp and image size matched its build record. The 3424 entry scans, RTTI resolutions and complete function disassemblies used for the new IDs were captured before that file became unavailable; they remain the evidence for that build. A fresh 3424 rerun and the uncaptured paths need that image again.

The implementation constraints are the current [typed policies](../../bsx/lua/POLICIES.md), [client request pipeline](REQUEST_PIPELINE.md) and guarded reads (`bsx/lua/READS_CONTRACT.md`).

## Existing IDs and new allocations

Reuse existing ID 89, `pa::SkillInfoManager::vftable`; it is a definition-manager type, not a learned-skills list or available-point counter. Existing world/controlled-actor IDs 1, 193-195 and actor-key ID 306 remain the identity vocabulary. Existing 217 is the FRAME observation, 335/336 the client sender/framework, and 176/219 the generic received-request machinery. Existing stat IDs 47/157 are not established skill-point getters. No existing name or number is duplicated or changed.

Each new anchor had one successful match on every image. Function labels other than the RTTI request names are analysis names. No prototype metadata is published: observed register use below does not prove every generic caller argument and ownership contract.

| ID / name | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 740 `CommonSubLevelActorComponent::ApplyExperienceDelta` | `21F9FF0` | `23C43B0` | `23C5640` | `23C67F0` | `23C9F20` |
| 741 `ServerSubLevelActorComponent::ProcessExperienceDelta` | `2C0FD70` | `2EA6C10` | `2EA8410` | `2EA9D60` | `2EAD8B0` |
| 742 `ClientSubLevelActorComponent::ProcessExperienceDelta` | `A222D0` | `B27F90` | `B28790` | `B28850` | `B29260` |
| 743 `SkillResetRequest::HandleActor` | `2C47C10` | `2EDF840` | `2EE1010` | `2EE2960` | `2EE64B0` |
| 744 `CommonKnowledgeActorComponent::CollectResetSkills` | `213F6C0` | `22FFFB0` | `2301230` | `23023E0` | `2305AD0` |
| 745 `TrocTrResetSkillsIfPossibleReq::Execute` | `2A1B120` | `2C97F50` | `2C996E0` | `2C9B030` | `2C9EB70` |
| 746 `TrocTrLearnSkillReq::Execute` | `2A64F40` | `2CE6DF0` | `2CE8420` | `2CE9D70` | `2CED8B0` |
| 747 `pa::ClientKnowledgeActorComponent::vftable` | `55BE238` | `593DC98` | `593FC70` | `5941D10` | `5945D20` |
| 748 `pa::ClientSubLevelActorComponent::vftable` | `55C4C70` | `5943D58` | `5945D28` | `5947DC8` | `594BDD8` |
| 749 `pa::ServerSubLevelActorComponent::vftable` | `5B2F378` | `5EE74F8` | `5EE9518` | `5EEB628` | `5EEF840` |

The complete descriptions and recipes are in [db/symbols/skill_progression.json](../../db/symbols/skill_progression.json). 741-743 and 744 use unique native entry patterns. 740 follows the direct call at 742+`1EF`, whose destination and complete body were checked separately; it does not reuse FasterSkillPoints' drifting entry pattern. 745/746 use the unique primary request RTTI vtables, slot 2 (`ptr 0x10`). 747-749 return primary vtable addresses directly, with no singleton dereference. All values are `resolved`, not a claim of live `verified` status.

## FasterSkillPoints: the changed value and duplicate paths

**Checked, ASI:** the scanner starts with `48 89 5C 24 08 66 44 89 44 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8B EC` and checks for `4D 85 C9` within the first `0x80` bytes. Its emitted trampoline tests R8W against decimal 20, 21 and 22, then shifts R9 left or logically right by the configured power-of-two shift before executing displaced instructions. It does not prove actor ownership or protect the shift against signed overflow or negative-delta reinterpretation. Percentage is therefore not an arbitrary exact percentage calculation.

**Checked, five-build native bodies:** R9 at 740 is a **signed 64-bit experience delta**, not a level cap or a direct unspent-point balance. RCX is the sublevel component/container; RDX is native error-result storage; R8W is a definition ordinal. Entry stack `+28` and `+30` supply native applied-delta and direction outputs. The native routine treats positive/negative changes separately, rejects invalid definitions, finds keyed state, applies threshold/minimum/maximum rules and commits through native code. A positive delta is gated through a separate native predicate. The direction output starts at 3 and native branches can change it to 1 or 2; those raw values are not a public enum.

| Checked witness | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Client-side CALL 740 | `A224BF` | `B2817F` | `B2897F` | `B28A3F` | `B2944F` |
| Server-side CALL 740 within 741 | `2C10073` | `2EA6F19` | `2EA8719` | `2EAA069` | `2EADBB9` |
| Definition getter used by 740 | `42FE50` | `4DAB90` | `4DAE90` | `4DAF00` | `4DB8C0` |
| First maximum-level comparison | `21FA1FF` | `23C45AF` | `23C583F` | `23C69EF` | `23CA11F` |
| Definition key / minimum / maximum / threshold fields | `+0 / +14 / +18 / +20` | `+8 / +24 / +28 / +30` | `+8 / +24 / +28 / +30` | `+8 / +24 / +28 / +30` | `+8 / +24 / +28 / +30` |

**Checked:** the definition getter takes a pointer to the u16 ordinal in RCX on 2976; the later call sites pass the ordinal in EDX. The 2976 getter has a protected entry jump to `88B8AE0`; bytes after that jump are not a second function body. The optional ASI `RemoveCap` loop obtains rows 20-22 and writes dword `+18 = 999` only when the original value is in 1..500. That member is the native maximum on 2976, but **the same offset is not the maximum later**. Do not port that write or remove native caps as part of a multiplier.

**Checked:** the common container uses bucket count `+18`, entry count `+1C`, bucket array `+28` with `0x100`-byte buckets and element-pointer array `+30`. A matched node checks a serialized key at `+4`, then addresses its payload at `+8`. The routine reads payload dwords `+4/+8/+C` and signed qword `+10`. Current-level and residual-experience interpretations are inferred from the arithmetic; no complete persisted schema or relationship to the menu's available points is established. This is not permission to traverse those arrays without native ownership.

**Checked:** both 741 and 742 reach the same 740 with their component receiver. Additional call sites to 740 were observed at `2C115AB`, `2EA848C`, `2EAB5DC`, `2EAF12C` on 2976/3392/3446/3460; that additional route was not captured on 3424. **Inferred risk:** multiplying every call at 740 can scale both authoritative processing and its client update, or unrelated sublevel changes. The old first-25-byte signature matches the actual 2976 routine but also another site; on 3460 it matches `22F46D0`, not `23C9F20`. Uniqueness of an old pattern is not semantic identity.

## UnlimitedRespec: four coupled bypasses

The ASI pins the 2976 executable hash and validates original bytes before its patch transaction; its README's gameplay claims are not validated here. **Checked, ASI RVA `2400` and patch data:** the four edits are:

| 2976 game site | Original | Replacement and effect |
|---|---|---|
| `2C47D0B`, in 743 | `45 33 C9 45 0F B6 00` | `41 B1 01 41 B0 03 90`: fourth argument byte becomes 1 and category becomes 3, rather than zero and the request's byte. |
| `100F9F0`, UI callback | `44 0F B6 80 B6 04 00 00` | `41 B8 03 00 00 00 90 90`: category 3 replaces the byte read from definition `+4B6`. |
| `A19064`, client validation | `90 48 8D 45 A0 48 89 45 90` | `31 DB E9 CB 04 00 00 90 90`: zero EBX and jump to `A19536`, bypassing a material-validation region. This skips more than one count comparison. |
| `B095093`, UI body `B094EC0` | `7E 13` after count CALL/test | Two NOPs remove the nonpositive count gate. The separate `R15 > 0` gate remains. |

**Checked:** 743 is downstream of received-request execution. It obtains the actor from the supplied native scope, follows actor `+68` to component slot `+150`, invokes the reset implementation and handles native result/notification/list cleanup. Calling this callback directly would skip the client action and transport contracts.

| Path witness | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Reset UI callback | `100F980` | `11B4B10` | `11B5C00` | `11B64E0` | `11B7BF0` |
| Its CALL target: client validator | `A18FA0` | `B1E780` | `B1EF80` | `B1F040` | `B1FA50` |
| 743 CALL target: reset implementation | `2B78890` | `2E0C270` | `2E0D8A0` | `2E0F1F0` | `2E12D40` |
| UI count-test instruction | `B095090` | `A96F2D6` | `A9D9A23` | `A7DF8F2` | `A6BF004` |
| UI count getter CALL target | `66AD90` | `90756E0` | not captured | `8FCFE30` | `8EEC7E0` |

The UI callbacks, their argument construction and the listed direct targets were checked on all five images. **Only target addresses**, not complete 3424 validator/reset-implementation bodies, were captured there. The later UI category load uses definition `+42`, not `+4B6`. The count-test pattern matched once on each build; this does not authorize copying the 2976 patch lengths or material bypass into the later bodies.

**Checked, all five, 744:** the helper follows component `+8` to its actor, refuses missing actor `+A0` state and category 3, acquires a native actor read scope, constructs native lists, calls the deeper candidate calculation, releases the scope and destroys temporary storage. It may add a separate sublevel-derived quantity before returning an aggregate. **Inferred:** this contributes to the native refund quote. It is not a proven available-point getter, and category 3's early zero return makes a blanket "all categories" interpretation unsafe.

**Checked on the four available complete validators:** successful native validation proceeds to the game's client reset builder. Native inventory/material checks, refund eligibility, actor scopes, temporary objects and failure reporting must remain intact. A one-site free-respec policy cannot reproduce the inspected four-part behavior safely. No selector or boolean is approved for forced success.

## Client request builders and learn path

The following are **checked on the four named available binaries** by linking request RTTI registration, descriptor packet number, native builder serialization and sender 335. The 3424 builders were not captured and have no new IDs. Packet numbers are evidence, never constants for a Lua helper.

| Build | Respec builder / packet | Learn builder / packet | Respec validator CALL to builder |
|---|---|---|---|
| 2976 | `BD5BD0 / B8C` | `C130A0 / B36` | `A1954C` |
| 3392 | `CFB390 / AB5` | `D40C60 / B67` | `B1EE27` |
| 3424 | not captured | not captured | not captured |
| 3446 | `CFBC50 / AB5` | `D41520 / B67` | `B1F6E7` |
| 3460 | `CFD090 / AB5` | `D42960 / B67` | `B200F7` |

**Checked:** the reset builder takes an actor in RCX, homes EDX without using it for the payload, and serializes one byte through the R8 pointer. The learn builder serializes a four-byte row key through R8, a four-byte requested level through R9 and one reason byte through the pointer at entry stack `+28`. The 2976 mod supplies EDX=0. In both builders the actor's vtable slot `+168` supplies routing, `FF` refuses routing, framework 336's `+112` readiness byte gates submission, and 335 sends the native buffer. Its queue-error result is discarded by these builders; normal return does not prove send or application. Keep the native writer, routing, packet selection and cleanup; do not construct a packet or pretend these void-like wrappers return an acceptance boolean.

**Checked, all five receivers:** 745 and 746 use native actor-owning scopes/locking and downstream callbacks. Their execution context is not a caller-owned UI actor or a confirmed FRAME thread. The learn callback targets are `2C4BDD0 / 2EE3A20 / 2EE53A0 / 2EE6CF0 / 2EEA840` in build order. On the four complete downstream paths, those reach server wrappers `2BF61F0 / 2E8CFE0 / 2E90130 / 2E93C80` (3424 not captured). The server wrapper resolves definitions and owner eligibility and then enters native work dispatch. Some entries jump to protected bodies; raw bytes after an entry jump must not be decoded as the implementation.

## JiNeng: learning and global definition edits

**Checked, retained ASI:** this is not just a loop over a public learn API. It combines native requests, scoped eligibility replacement and many definition writes. Its hardcoded game sites are 2976 leads, not evidence that the ASI supports the later builds.

- The hook at ASI `21500` targets game `2140790`, a common learning-eligibility routine. It can suppress the original and zero the native error for a matching pending skill/level context after checking its expected output conditions. Its four available-build bodies are mapped below, but full semantics and the fifth witness remain unestablished; no ID is allocated for it.
- The hook at ASI `21C10` targets game `2BF61F0`, forwards the native server call and correlates its result with pending mod work. The four-build server mapping above follows that same received-request path; it is not a safe client request entry.
- The mod's FRAME mid-hook at game `AD25B4` (existing 217+`234`) processes its queue. The actor acquisition uses existing world root `6D69190`, world `+30`, manager `+D8`, actor `+68`, knowledge slot `+150`; it checks client-knowledge vptr `55BE238` and component owner `+8 == actor`. This is a checked **2976 mod guard**, not proof that every native callback shares that controlled actor or thread.
- ASI call `2318A` invokes native builder `C130A0` with a selected skill row, requested level and reason byte. The compiled work list contains 174 records (162 main and 12 elemental). Its confirmation/retry bookkeeping is mod behavior, not exactly-once native acknowledgement. A future helper must not retry an uncertain request automatically.

| Additional checked native witness | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Common learn eligibility entry | `2140790` | `2301100` | not captured | `2303530` | `2306C20` |
| `AndContentsLogicFunction` primary vtable | `59C2700` | `5D72568` | not captured | `5D766B8` | `5D7A858` |
| `ConditionData_CheckKnowledge` primary vtable | `5950CA0` | `5CF10D0` | not captured | `5CF0420` | `5CF94E0` |
| `ConditionData_CheckEquipSlotName` primary vtable | `5951318` | `5CF2648` | not captured | `5CF4490` | `5CF5C18` |

**Checked on those four images:** the eligibility body receives component RCX, error-result RDX, a native selection pointer R8 and requested integer level R9D, follows owner `+8` and owner `+A0`, and acquires a further native scope before eligibility work. It is not a pure predicate. The unique internal anchor `41 8B F9 49 8B D8 48 8B F1 45 33 FF` is at entry+`2C`; the full bodies and the common owner/scope/error flow were compared. The three RTTI types above identify the exact condition-object types tested by the mod's 2976 dispatch guards; recognizing their type is not proof of a later-build field layout or permission to replace their result.

**Checked, ASI scalar table `EAB70`, stride `38`:** 595 edit descriptors carry row/index/key guards, member widths, expected values and replacement values. The three mod-defined families are below. The labels are deliberately not promoted to native field names.

| Mod family / 2976 root slot | Selected collection and element shape | Replacement |
|---|---|---|
| 0 / `6D778C0` | collection `+58`, stride `98`, member `+78`, u32; 30 descriptors | expected value to 0 |
| 1 / `6D69A98` | collection `+88`, stride `E8`, nested collection `+78`, stride `58`; u32 members `+8/+18/+28/+38`, 24/305/62/27 descriptors | expected values to 0 |
| 2 / `6D6BE70` | collection `+A0`, stride `120`, member `+DA`, u16; 147 descriptors | expected values to `FFFF` |

These root constants, counts and offsets are **checked mod instructions/data**, not five-build native schema claims. Families 0/1 follow the skills option; family 2 follows dispatch. The mod also traverses roots `6D69AC0` and `6D6AA20`, with further type/count/field checks in ASI `2097D..21078`. The latter path verifies an AND object containing the checked knowledge/equipment-slot condition types and constructs an additional two-byte `FFFF` edit at the selected native record's `+2` (`20FA5..20FCB`), after validating its original condition index. The complete dispatch consumer and restoration contract was not established. None of these rows/fields receives a CDAL ID or approval for a definition policy. Copying this compiled edit list would broaden a point multiplier or ordinary respec into progression and dispatch bypasses.

**Checked, ASI:** writes are guarded by expected values and mod bookkeeping includes restoration attempts. **Unestablished:** restoration across definition reload/replacement, ownership by another mod, pending learn work, save/reload and all later-build layouts. Expected-byte matching alone does not supply a policy lease or safe rollback. The separate learned-skill state and definition data must not be conflated.

## Skill Menu Fix: graphics cache, not progression

**Checked, retained ASI:** worker `1B60` verifies the process and walks the main executable's PE import descriptors. It finds `d3d11.dll!D3D11CreateDevice`, changes the eight-byte IAT slot under temporary page protection (`1DC4..1E26`) and retains the original. Wrapper `16C0` serializes cache access, compares creation inputs, forwards unmatched calls, caches a successful device/context and uses COM AddRef when returning cached interfaces. The reuse path can query the feature level. This version is therefore a D3D11 device-cache intervention; the folder's "NoVideos" text is not evidence of a native skill-learning patch.

There is no skill/progression game-function address to relocate for this ASI. A five-build progression-site table is not applicable to it. Its dynamic import selection and device/thread/lifetime behavior still need separate graphics validation; this research neither implements that cache in BSX nor claims menu performance or compatibility. No new game ID is justified by the imported Windows/DirectX function.

## Identity, thread and ownership boundary

| Operation | Checked static identity/context | Runtime thread on 2976 / 3392 / 3424 / 3446 / 3460 |
|---|---|---|
| 740 through 741 | receiver component, owner at `+8`, native definition/context/scoped work | unestablished on each build |
| 740 through 742 | separate client-side receiver and native inputs | unestablished on each build |
| 743/745/746 | native received-request actor scope, component lookup and cleanup | unestablished on each build |
| Reset UI callback | UI-owned acquired actor scope and selected definition | unestablished on each build |
| JiNeng queue | mod's 2976 FRAME hook and freshly compared client owner | only mod placement checked; no native thread-affinity proof |

Neither RTTI nor a shared actor key alone proves the native server actor equals the currently controlled local client actor across possession, loading or reconnect. No live OS thread ID was measured. Native scopes/locks and TLS realm selection are evidence against treating arbitrary FRAME invocation as safe. Existing 304/319 scope acquisition is blocking/unbounded; guarded reads and double copies do not replace reference ownership or bound those native locks.

## Exact boundary for a later implementation

### Player skill and available-point reads

**Proposed design, currently refused:** expose copied data only, through the guarded-read framework. Resolve the freshly controlled actor with existing IDs, verify the client component type using 747/748, owner equality and load/possession generation within a proven protected native access path. Retain no actor, definition, dictionary or UI pointer after that callback. Copy at most 256 requested skill rows; return explicit truncation rather than walking an unbounded dictionary. Copy only validated scalar keys/levels/experience, with exact decimal strings for any 64-bit integer. Recheck root, key and generation before publication; on contention, change, invalid size or failed copy, refuse the whole snapshot rather than supply zero.

The later job must first identify the **native learned-skill enumeration and unspent-point calculation**, establish the ordinal-to-stable-key mapping, and witness bounded ownership/acquisition on the intended callback. The 740 payload's level/experience, the 744 reset aggregate and a stat value are not interchangeable with available skill points. Until these contracts exist, return an unavailable error without traversing game memory. Do not read a selected UI actor and label it the controlled player. No new field-offset IDs are fabricated by this map.

### Skill-point gain multiplier

**Proposed typed policy, currently refused:** a compiled `skill_point_gain_multiplier` policy publishes one finite bounded scalar at FRAME under the existing per-name default-off gate, folder/hash Changes approval, single-owner lease and pre-teardown reset. A conservative first implementation could accept integer factors 1..8 only; this range is a proposed API restriction, not a native limit. At one function detour, 740, change only a strictly positive R9 delta after every ownership/source/definition check succeeds. Use checked integer multiplication; overflow, unknown ordinals, nonpositive changes, client vptr 748 and unknown owners forward unchanged. Forward the original exactly once with every other register/stack argument intact; preserve native outputs, caps, thresholds, material costs, notifications and faults. Run no Lua, allocator or extra blocking lock on that hook thread.

This design is **not enabled by the new IDs**. It requires proof that server vptr 749 plus fresh native ownership distinguishes the current local controlled actor, that every eligible source reaches this boundary once, and that scaling here cannot repeat an already scaled client/server result. The ordinal 20..22 meanings and all positive sources must be established rather than copied from the mod. If those proofs fail, the one-site policy remains unavailable; do not add a second compensating client patch. Turning the policy off or reloading resets the factor to 1 before script teardown. It cannot undo awards already applied or saved, and must not manufacture inverse negative deltas.

### Ordinary respec request

**Proposed typed client request, currently refused:** queue an intent, never a borrowed pointer or arbitrary category byte. At an authorized native/UI callback, reacquire the current actor and current ordinary respec selection, execute the normal native validation, and let its own builder submit the request through 335. Retain the original category, material/refund eligibility, selected actor, routing and native failure result. Call no receiver 743/745, force no category 3/flag 1, and synthesize no packet. The missing fifth builder witness, complete callable ABI, UI lifetime and permitted calling thread must be resolved before a helper can be implemented or assigned a builder ID.

Track one pending intent by load/possession generation and fresh actor identity. A normal builder return means at most an attempted submission. Confirm only through a correlated native result plus a fresh learned-skill/point snapshot. On timeout or an uncertain send, report uncertainty and never retry automatically. Cancel queued work before reload, actor change or unload; cancellation cannot retract a request already submitted. A free respec is a separate policy and remains unavailable because the inspected mod bypasses four coupled checks.

## Required live checks and remaining evidence

1. Restore the authorized 3424 image and finish its builder/validator/definition witnesses. Map the JiNeng learning-eligibility and dispatch consumers on every build before assigning any additional IDs or claiming full mod coverage.
2. Observe ordinary skill gain, learning and paid respec without mutation. Record the full actor key, component type/owner, load generation, OS thread, enclosing native scope and caller chain at 740-746; compare to the current controlled actor and FRAME. Cover every playable character, possession changes, NPC/remote contexts and save loading.
3. Compare menu available points, earned points, learned levels and reset refunds against the native read path. Test zero points, capped levels, negative/refund adjustments, prerequisites, special/elemental skills and missing materials. A matching value in one menu state is insufficient.
4. Trace ordinary respec from its UI selection through validation, builder, receiver, acknowledgement and fresh state. Measure refusal and normal-return-without-send cases. Prove categories and failure/completion semantics before exposing an enum or success result.
5. For the proposed multiplier, observe both server and client call counts for each source, including quests, experience items, refunds, reload and cap transitions. Establish exactly-once adjustment and forwarding for every excluded actor/source. Exercise overflow refusal and simultaneous scripts/mod hooks only after the offline ownership contract is complete.
6. Check skill/point persistence after manual save, autosave, reload and respec, and what happens when the script stops with a request in flight. Existing CoSave and WORLD_READY gates remain separate; no native save function or save-file edit is authorized.

The new catalog is a stable set of observation/identity anchors. It is not a complete native read API, a mod port, an enabled policy or an in-game acceptance result.
