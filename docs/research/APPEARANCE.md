# Helmet visibility

**Result: a visual-only suppression candidate is mapped on all five builds; a complete, immediately reversible controlled-actor policy is not yet established.** No BSX Lua host code changes. `game.appearance.hide_helmet(enabled)` below is a future contract, not an available helper. In particular, returning to the native visibility decision can leave a cached hidden part when that decision is “no opinion”. A safe apply/restore rebuild trigger, live part-name coverage and caller/thread ownership remain release gates. This is not evidence that visual-only hiding is impossible.

“Checked” below means static instructions, callers and/or retained mod bytes were inspected. “Inferred” identifies a proposed semantic or runtime consequence. **No game execution, installed-game access, gameplay timing, visual acceptance or save persistence was tested.** All game addresses are RVAs; for these inputs preferred VA = `0x140000000 + RVA`, while a live caller must use the actual module base through CDAL. Mod addresses are separately labelled ASI RVAs.

## Inputs and evidence boundaries

The research started from the Gear Hider (554) and Live Transmog (1056) mods and earlier outfit-slot research. The outfit research maps camera slot 5 and server actor slot 49 predicates, not a helmet slot or visual refresh API; neither is adopted. The 3392 executable was not available, so its memory dump was used. Each image matched the database's timestamp and image size. Image SHA-256 values:

| Build | Image | SHA-256 |
|---|---|---|
| 2976 | `2976.cddump` | `c2543079f48acf02cc51cf6e165482d379592bc51927a49a06dc813ec3921a9a` |
| 3392 | `1.0.0.3392.cddump` | `fc69f3a905f6739700aecf373ef8a6f732c59ec5befdc81b5df1d239cf21a709` |
| 3424 | `1.0.0.3424.exe` | `d4855c08998638f07fa8fae08bd6249261f10c8fec2215effc29cb339e7fa525` |
| 3446 | `1.0.0.3446.exe` | `fec07be1b725a46624d31fcd74bf3730ea809765226cea6bde01607ab2d79f66` |
| 3460 | `1.0.0.3460.exe` | `4e38ce1d8fe98eee7be0e26026a1d24ea6a17e80aa88e906b5f3ed553af11f63` |

The probe scripts behind this map ran outside the repository and read only the images and mod files named here. The addresses and contracts needed to review the mapping are recorded on this page; the JSON signatures in `db/symbols` are the maintained resolver source.

## Native rebuild path

All entries in this table are **checked on the column's build**, including function bodies rather than entry bytes alone. These remain native operations with their existing contracts; address coverage does not make them safe external callers.

| Site / ID | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 78 `NaturalPipeline` | `0x2C7DC00` | `0x2F169B0` | `0x2F18330` | `0x2F19C80` | `0x2F1D7D0` |
| 138 `VisualEquipChange` | `0x996890` | `0xA97BE0` | `0xA983E0` | `0xA984A0` | `0xA98FF0` |
| 163 `PartAddShow` | `0xA5C670` | `0xB631A0` | `0xB639A0` | `0xB63A60` | `0xB649F0` |
| 179 `ApplyEquipmentBatch` | `0x980A50` | `0xA81670` | `0xA81E70` | `0xA81F30` | `0xA82A80` |
| 218 `BuildPartDescriptor` | `0x99A390` | `0xA9BC40` | `0xA9C440` | `0xA9C500` | `0xA9D050` |
| 220 `UnlinkByWrapper` | `0x2C87370` | `0x2F20C30` | `0x2F225B0` | `0x2F23F00` | `0x2F27A50` |
**Checked path:** 138 and 179 call the same intermediate operation. That operation calls 218 to construct descriptors, gathers reference-owning wrappers, and reaches 78 through two further native stages. 78 calls 220 while removing old wrappers and builds replacement visual parts. The intermediate names below describe observed roles, not RTTI identities or additional IDs:

| Site / ID | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Shared descriptor operation | `0x981290` | `0xA81F00` | `0xA82700` | `0xA827C0` | `0xA83310` |
| Collect wrappers | `0x986D30` | `0xA87AF0` | `0xA882F0` | `0xA883B0` | `0xA88F00` |
| Submit native lists to 78 | `0x986F40` | `0xA87D10` | `0xA88510` | `0xA885D0` | `0xA89120` |
The following **call instruction RVAs** witness each edge on all five builds:

| Build | 138 -> shared | 179 -> shared | shared -> 218 | shared -> collect | collect -> submit | submit -> 78 |
|---|---|---|---|---|---|---|
| 2976 | `0x996C71` | `0x980F0B` | `0x9813B5` | `0x981578` | `0x986E89` | `0x987099` |
| 3392 | `0xA97FB3` | `0xA81B14` | `0xA8202D` | `0xA821FE` | `0xA87C4A` | `0xA87E34` |
| 3424 | `0xA987B3` | `0xA82314` | `0xA8282D` | `0xA829FE` | `0xA8844A` | `0xA88634` |
| 3446 | `0xA98873` | `0xA823D4` | `0xA828ED` | `0xA82ABE` | `0xA8850A` | `0xA886F4` |
| 3460 | `0xA993C3` | `0xA82F24` | `0xA8343D` | `0xA8360E` | `0xA8905A` | `0xA89244` |

- **Checked, 138:** receives equipment context, a 16-bit tag in DX, a 16-bit definition-row input in R8W and a native item-record pointer in R9. It copies native item records and creates old/new work lists. It is not `hide_helmet(actor, bool)`; do not fabricate its item argument or reinterpret a row as an instance.
- **Checked, 179:** receives equipment context, writable result pointer, old list and new list; returns the result pointer. Its 0xF0-byte records contain native-owned item data. It is not a harmless “refresh all visuals” API. **Retired 164 is still retired** and is not an alias for 179; see [Corrected ID identities](../guides/MOD_AUTHORS.md#retired-and-replaced-ids).
- **Checked, 218:** preserves seven arguments: context, pointer to u16 part ID, u16 tag, pointer to u32 value, byte option, native record pointer and output-list pointer. The last three are at entry RSP+0x28/+0x30/+0x38. In its frame those are RBP+0x230/+0x238/+0x240 on 2976 and +0x250/+0x258/+0x260 later. The list owns nested native resources; copying or retaining its pointers is not a supported rebuild recipe.
- **Checked, 78/220:** native lists and reference counts participate in replacement and cleanup. 220 accepts two optional output vectors and returns a removal count, not an equip acknowledgement. 78 consumes incoming R9B on later builds; 2976 overwrites that home slot. Do not install a guessed shared three-argument hook or synthesize a call to 78.
- **Checked, 163:** context, bit index in DL, part-key pointer, XMM3 float and fifth stack float. It maintains a 16-byte-per-key show list with a low-byte BTS mask. That index is not a helmet category or boolean. Entries in this list cause the evaluator below to return -1, which matters for restoration and gliding/transmog coexistence.

**Inferred lifecycle:** ordinary equipment/appearance changes and reloads can cause this rebuild. Static reachability does not establish when every equipped helmet is reprocessed, or prove a caller-safe “dirty” flag for a FRAME request. None of 78/138/179/218/220 is selected as a direct refresh call for Lua.

## Visibility decision, classification and ownership

All native sites below are **checked**. The decision is a float: 0 hides, 1 shows, -1 has no opinion, as witnessed by the caller's non-negative test and the downstream `factor >= 1` publication. The selector and part byte interact; setting the byte to 2 is not equivalent to returning 0 in both passes.

| Site / ID | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 600 `EvaluatePartVisibility` (ID 9 entry) | `0xA5B430` | `0xB62100` | `0xB62900` | `0xB629C0` | `0xB63950` |
| 601 `BuildPartInOut` | `0xA5B500` | `0xB621D0` | `0xB629D0` | `0xB62A90` | `0xB63A20` |
| Native transition consumer | `0xA5BA80` | `0xB62750` | `0xB62F50` | `0xB63010` | `0xB63FA0` |
| Float publisher | `0x2D2AD30` | `0x2FCC7B0` | `0x2FCE130` | `0x2FCFA80` | `0x2FD35D0` |
| Part-list publisher | `0x2C7F6D0` | `0x2F18430` | `0x2F19DB0` | `0x2F1B700` | `0x2F1F250` |
| Recursive part propagation | `0x2C8CF80` | `0x2F26B10` | `0x2F28490` | `0x2F29DE0` | `0x2F2D930` |
| 606 `EvaluatePostfixRule` | `0x2C9E540` | `0x2F387F0` | `0x2F3A170` | `0x2F3BAC0` | `0x2F3F610` |
| 608 `SetVisibilityPriority` | `0x2C7A450` | `0x2F132C0` | `0x2F14C40` | `0x2F16590` | `0x2F1A0E0` |
| Build | Call to 600 | Part publisher -> propagation | Part-priority read in 606 |
|---|---|---|---|
| 2976 | `0xA5C1C4` | `0x2C7F8E0` | `0x2C9E6CC` |
| 3392 | `0xB62D84` | `0x2F1855C` | `0x2F3897C` |
| 3424 | `0xB63584` | `0x2F19EDC` | `0x2F3A2FC` |
| 3446 | `0xB63644` | `0x2F1B82C` | `0x2F3BC4C` |
| 3460 | `0xB645D4` | `0x2F1F37C` | `0x2F3F79C` |

**Checked, decision:** 600 has exactly four Win64 inputs (RCX context, RDX u32 part-key pointer, R8 transition pointer, R9B selector), no stack arguments and XMM0 f32 return. It reads the visibility byte at +0x20. Value 3 and keys present in the context's show list return -1. Otherwise it evaluates byte values 0/1/2, selector 0/1 and an additional record +3 condition. Its consumer skips publication for negative results. The publisher compares the factor with 1 and invokes the part pipeline with a boolean. This supports a narrowly filtered return-value intervention; it does not prove complete helmet coverage.

**Checked internal layout difference:** the evaluator's conditional resource walk uses an inner `+0x78` member and default address `0xA0` on 2976; the same branch uses `+0xB0` and `0xD8` on 3392/3424/3446/3460. The four-argument ABI and visibility/context offsets are unchanged. Preserve these opaque engine objects and forward the native call; do not copy a later-build resource layout into 2976. The five-build semantic probe checks this difference explicitly.

**Checked, classification boundary:** the native evaluator compares u32 IndexedStringA part keys. There is no helmet slot/category test in it. Gear Hider's Helm category is its own name allowlist: `CD_Helm`, `CD_Helm_Acc`, `CD_Helm_Acc_01`, `CD_Helm_Acc_02`, `CD_Helm_Small`, `CD_Helm_Visione_Belt`, `CD_Helm_Flight`. Its categories resolve names through the live indexed-string table; their numeric keys are not portable constants. Masks/glasses/cloak are separate categories. These names are present in the retained mod, not as `CD_Helm` literals in any of the five game images. **Inferred/unverified:** which live meshes each name covers, whether every armor asset uses this path, and whether a transmog replacement retains those keys. No universal helmet tag, item-category enum or complete prefab mask was established. Do not classify by item row, numeric slot, substring, actor type or hardcoded mod key.

**Checked, priority state:** 608 writes a dword at rendered-part +0x70. It sets presence bit `priority + 16`, sets/clears active bit `priority`, and evaluates the highest present priority with BSR. 606 reads the same dword for postfix rules. Thus byte +0x72 is part of a priority state: its bit 0x80 is bit 23 of that dword, not an independent helmet flag. No free policy priority or complete native removal protocol is proven. Neither blind raw-bit toggles nor the broad postfix hook is the selected policy.

**Checked, owner chain:** actor -> `Actor::Components` (195, +0x68) -> `ActorComponents::CharacterControl` (604, +0x40) -> `ClientCharacterControlActorComponent::PartVisibility` (605, +0xE8). The context points back through 603 (+0x88). Component construction uses RTTI/vtable ID 81, passes itself to the visibility-context constructor, and stores the returned context at +0xE8; teardown clears/releases that member. Constructor entry jumps were followed. Exact controlled identity must come from the host's proven current-actor scope, with component vptr and both directions revalidated inside native work; “one of the protagonists” is insufficient.

| Site / ID | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Native owner-chain caller | `0x981E00` | `0xA82A90` | `0xA83290` | `0xA83350` | `0xA83EA0` |
| Context constructor entry | `0xA4F560` | `0xB56070` | `0xB56870` | `0xB56930` | `0xB57340` |
| Context constructor body after jump | `0x9E39500` | `0x9B1A110` | `0x9C8A830` | `0x9A39340` | `0x9A03AC0` |
| Build | Context stores component backlink at +0x88 | Component retains context at +0xE8 | Component cleanup takes +0xE8 |
|---|---|---|---|
| 2976 | `0x9E396B8` | `0x85D1D7` | `0x983E2F5` |
| 3392 | `0x9B1A2B8` | `0x940588` | `0x965D343` |
| 3424 | `0x9C8A9E4` | `0x940DB8` | `0x97B2583` |
| 3446 | `0x9A3950D` | `0x940DE8` | `0x9528EE3` |
| 3460 | `0x9A03CE8` | `0x941928` | `0x94B4DA3` |

**Checked lifetime:** the owner-chain caller constructs and initializes transition storage on its stack, calls 601, then passes that storage to the transition consumer and 600 before returning. 601 also consults native descriptor maps and item-dependent alternatives; a false AL can leave partial outputs and must not be turned into success. Socket state includes +0x21 as well as visibility +0x20. This temporary record, shared descriptor-map entries, render parts and the owning context are different objects. Do not retain any of them across callbacks, equipment changes, save loads or component replacement. The 218 output list and 78/220 wrappers have their own native reference/cleanup paths.

**Thread boundary:** the checked calls run synchronously on their native caller's thread; constructor/destructor and reference-count instructions do not prove that thread is MAIN, FRAME or exclusive. No five-build thread-equivalence or descriptor-lock proof was obtained. The existing 3460 equipment-request trace is not evidence for every appearance callback. The future policy may publish immutable scalar configuration from FRAME; it must not call these routines from FRAME, run Lua in a detour or mutate borrowed descriptor maps from a worker.

## What the retained mods do

**Checked mod evidence:** Gear Hider 0.9.1 is the retained `554/.../15651-0.9.1/files/CrimsonDesertEquipHide.asi`; Live Transmog 0.16.1 is `1056/.../15836-0.16.1/files/CrimsonDesertLiveTransmog.asi`. Readmes describe category hiding and visual armor swaps respectively. The matching tagged source is pinned to [Gear Hider cbf7ece5](https://github.com/tkhquang/CrimsonDesertTools/tree/cbf7ece5b06a96572c5fc77af9c16d8ea9df0071/CrimsonDesertEquipHide/src) and [Live Transmog f9023d98](https://github.com/tkhquang/CrimsonDesertTools/tree/f9023d98bb67e90924919f9f109260fa24f1cb77/CrimsonDesertLiveTransmog/src). Upstream source is explanatory evidence, not proof of a game build or proof that the ASI was reproducibly built from that commit.

Retained ASI identity checks (read-only):

| Mod | File bytes | SHA-256 |
|---|---|---|
| Gear Hider 0.9.1 | 1,172,480 | `2659b6c773423ba5087fc4544b6a4025622db330553049b08bd064d4d7aa78f1` |
| Live Transmog 0.16.1 | 4,380,160 | `68c3bcbd3dd0bc4703aee163a9ea0b6271804332b6309a3210033f5e463d6320` |

Gear Hider ASI RVAs (preferred ASI base `0x180000000`) corroborate the critical writes: callback function 0x23CF8 writes value 2 to a selected visibility byte at 0x2405C; the direct-map writer at 0x1129C has the store at 0x117DA; insertion code at 0x14F6C supplies a hidden payload at 0x151BF. `CD_Helm` and `CD_Helm_Acc` strings are at 0xF9FE8 and 0xFA010. Hook setup at 0x240C0 references `PartAddShow`, `PostfixEval` and `VisualEquipChange` names. The historical 2976 hook-map RVAs 0xA5B430 and 0x2C9E540 are now checked as 600 and 606, with counterparts on all five builds.

**Checked source behavior:** the principal mid-hook is existing ID 9, before its `movzx ... [r8+0x20]`. It classifies the key and writes visibility 2; chest-specific cascade handling can also replace the selector. Separate code updates/inserts descriptor-map entries, reinserts armor entries for cache refresh, and uses equipment callbacks to reapply state. Its force-show/cleanup path writes 0, rather than restoring every saved byte. The postfix hook temporarily changes priority state for selected hair-hiding rules, then restores it. Its PartAddShow hook is separate suppression machinery. Some source ownership filters cover multiple protagonists or use fallbacks; those are **not** acceptable proof for this controlled-only policy.

Live Transmog's tagged source intercepts 218 for socket/mesh descriptors and uses the natural pipeline and wrapper operations for replacement. Its visual-only user promise is **not a checked guarantee** about every resource lifetime or coexistence case. The requested job does not port its mesh injection, dye state, full preset system or Gear Hider's descriptor insertion/worker/pointer-cache scheme.

## Smallest candidate and exact future policy contract

**Inferred candidate from the checked consumer:** call 600's original chain once with all four arguments unchanged; for a proven current controlled owner and an exact, freshly resolved helmet part key, return `0.0f` while the rule is enabled. Preserve every unrelated actor/part/result, including -1. For a selected helmet the override may replace -1, causing a publication the original would skip; that is an explicit behavior requiring validation, not “unchanged native results”. No inventory request, unequip, item/stat mutation, descriptor fabrication, mesh deletion or raw priority-bit write is part of this candidate. ID 600 starts five bytes before code ID 9 on every checked build. A function detour can overlap an existing ID-9/foreign mid-hook; reject an overlap/conflict instead of assuming those different-address hooks share a chain.

**Rebuild required for both apply and undo:** publishing a rule alone cannot create a missing native transition. Disabling a rule cannot guarantee restoration when the next native result is -1 or no transition occurs. The later job must arrange a native-owned current-actor rebuild that reaches the checked 218 -> 78 path with native-owned current lists, then verify fresh unmodified decisions and completion. It must prove a safe trigger and its cancellation/cleanup first. Do not simulate this by calling equip/unequip, calling 138/179 with invented records, calling 78 with empty lists, rewriting +0x72, replaying saved pointers or forcing show=1. Waiting for an ordinary native rebuild is a pending state, not immediate toggle success. Hair/beard/shrink-rule restoration must be witnessed too.

`game.appearance.hide_helmet(enabled)` is specified for the parallel BSX.Lua policy framework as follows; these are **design requirements**, not implemented behavior:

1. Accept exactly a Lua boolean, for an approved Changes script through the framework's declaration, folder/static-snapshot approval and lifecycle checks. Native approval alone and the console grant no access. A missing approval/API/ID/build gate performs zero game reads/calls. Require IDs actually used; the proposed decision/ownership adapter needs 600, 603-605, 81 and the existing controlled-actor/key/component requirements. Observation of 601/602 or 606-608 requires declaring them separately, never silently using their addresses.
2. `true` requests an immutable controlled-only helmet rule. Use one exclusive script owner; repeat `true` from that owner is idempotent, a second owner gets a conflict, and non-owner `false` does not remove another script's rule. Do not expose a Lua hook/filter, arbitrary part key, priority index, NPC selector or native pointer. Hooks are host-owned, process-lifetime CDAL chains, owner `BSX.Lua`, priority 0, installed lazily with ordinary hook-failure refusal.
3. The FRAME-side call changes desired scalar state only. The native adapter revalidates exact owner, current actor key/generation, component vptr, context round-trip and bounded part-name resolution while in the appropriate native phase. Unknown identity, unreadable fields, missing name, loading, unsupported build or concurrent replacement forwards unchanged and marks unavailable/pending. No arbitrary manager lock acquisition, unbounded native wait or retained pointer is introduced.
4. States are `off`, `pending_apply`, `active`, `pending_restore` and `unavailable`. A successful return means the requested policy transition was accepted, not that the helmet is already hidden. Report pending/applied separately through the framework's status surface. Mark active only after the required native rebuild and owner/part observations. Timeouts cancel pending work and report failure; no blind retry or forced native call.
5. `false`, script stop/reload/fault/approval revocation and owner loss remove the desired hide rule and schedule restoration through fresh native work. Keep restoration accounting until checked completion; do not report clean shutdown while an old controlled actor remains affected. On character switch, restore the previous actor before applying to the new one, or stay pending/unavailable. Save/load invalidates all keys, pointers, name resolutions and pending work; do not replay an old generation.
6. **Current required refusal:** until part coverage, same-call ownership/thread safety and the native rebuild/restoration trigger are established, return `nil, "helmet visibility rebuild and restoration are not verified"`. Do not install a mutating hook merely because all IDs resolve. This job supplies no Lua binding or live enablement.

The alternative “set +0x20 to 2 in a successful 601 output” is a smaller byte edit but changes selector-dependent behavior and can miss armor without a native entry. Direct descriptor insertion, a postfix-wide return override, or a new priority bit would broaden the ownership/recovery contract. They are not selected substitutes.

## Added IDs and resolver checks

IDs **600-608 only** are added; **609 stays unused**. Existing identities and signatures, including 9 and retired 164, are unchanged. All new signatures have exactly one match and resolve to the same inspected site/value on **each** build: 45/45 checks. Offsets use decoded instruction operands, not fixed-value signatures. Status is `resolved`, never in-game `verified`. Full descriptions are in [the catalog](../reference/ids.md); only 600 has prototype metadata, because its four inputs and floating return are fully checked. Other functions retain explicit opaque/unestablished contract limits.

| ID | Name | Kind | Value / meaning |
|---|---|---|---|
| 600 | `Appearance::EvaluatePartVisibility` | function | per-build entry above |
| 601 | `Appearance::BuildPartInOut` | function | per-build entry above |
| 602 | `PartInOut::Visibility` | offset | `0x20` |
| 603 | `PartVisibilityContext::CharacterControl` | offset | `0x88` |
| 604 | `ActorComponents::CharacterControl` | offset | `0x40` |
| 605 | `ClientCharacterControlActorComponent::PartVisibility` | offset | `0xE8` |
| 606 | `Appearance::EvaluatePostfixRule` | function | per-build entry above |
| 607 | `AppearancePart::VisibilityPriorities` | offset | `0x70` |
| 608 | `AppearancePart::SetVisibilityPriority` | function | per-build entry above |

## Live acceptance and remaining questions

None of these checks has been run yet. They are required before enabling the future policy:

- Trace caller thread, reentrancy, owner key/generation, component/context round-trip and descriptor lifetime on each supported build. Confirm every intended helmet part reaches the selected site; observe original 0/1/-1 results and both in/out passes. No “FRAME is safe” inference from static code.
- Toggle on/off repeatedly with a stationary equipped helmet, including no further equipment action. Verify the required native rebuild, completion and restoration of hair/beard and shrink rules. Record timeout and absent-transition behavior; never leave an invisible helmet behind on script stop.
- Prove inventory instance, row, tag, amount, armor/stats and save state remain unchanged; compare all unrelated equipment and nearby NPC/companion parts. Check all controlled characters, no helmet, accessories, unusual helmets and masks as a separate excluded category.
- Test draw/sheath, gliding, armor replacement while hidden, barber, Live Transmog, Gear Hider and another hook on 600. Confirm exact chain forwarding and no stale priority/mesh/material state. Define and test an explicit owner conflict for external writers whose restoration cannot be reconciled.
- Test character swap, death/respawn, travel, save reload, title return, script reload/fault, approval revocation and shutdown. The previously controlled actor must restore. Fake adapter tests should cover these transitions plus malformed arguments, missing IDs, zero game access on refusal, stale generation, duplicate/conflicting owners, false builder output, native -1, no rebuild and partial restoration.

Still unresolved: a bounded caller-safe native rebuild trigger; name coverage for real/transmog helmet parts; complete hair/shrink restoration without a broad postfix mutation; descriptor synchronization and caller-thread equivalence on all five builds. Address coverage alone closes none of these gates.
