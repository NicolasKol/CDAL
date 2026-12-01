# Native storage UI map

**Result: no safe single-site implementation of `game.request.open_storage(kind)` is established by the checked paths. Keep the request unavailable.** This is research and ID coverage, not a Lua implementation, a mod compatibility verdict or an in-game pass. In particular, do not implement the request by forcing `CanShow`, calling `HandleEvent` with a fabricated command, changing a phase byte, or publishing a fabricated stage event.

The scope is opening an already available, player-owned storage through its ordinary client/UI action. Capacity, stack limits, item transfers, automatic deposit and teleporting are excluded. The retained versions inspected are PrivateStorageAnywherePLUS 388 / file 15215 / 1.6.0, Open Storage Anywhere 3089 / file 13202 / 1.6, and Private Storage Master 3521 / file 17644 / 1.1.7. This does not cover other releases of those mods.

## Evidence boundary

**Checked** means static disassembly/data inspection of each named authorized image. Tables below contain **RVAs**, not absolute live addresses; the inspected game images have preferred base `0x140000000`. ASI addresses are RVAs within the specified mod, preferred base `0x180000000`. ASLR and live object addresses are not measured. The 2976 and 3392 inputs are memory images; the other three are PE files. Existing research supplied leads, not proof. Protected entry jumps were followed, and bytes beyond reachable returns were not treated as method bodies.

**Inferred** means an analysis name or proposed interpretation. **Unresolved** means no usable contract has been established. An entry in a build file has status `resolved`, not `verified`; these offline checks do not promote gameplay validity. Thread affinity, controlled-player/UI ownership equality and eligibility/range behaviour are unresolved on **all five** builds.

Inputs were the capability rows for mods 388, 3089 and 3521 and the matching Lua-gap row. See also [client requests](REQUEST_PIPELINE.md): a UI phase request, UI event queue and `ClientRequest::SendPacket` are different paths; a normal return is not an opening acknowledgement.

## New IDs and checked addresses

Each new recipe has exactly one match in each image and resolves to the following checked site. Only 620-628 are allocated; 629 remains unused. Names other than the warehouse RTTI identity are analysis labels. No existing ID is renumbered or changed.

| ID / name | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 620 `UiPhaseManager::RequestMenu` | `6403D0` | `7032F0` | `703A30` | `703A20` | `704560` |
| 621 `UiPhaseManager::ProcessTransitions` | `640E20` | `703E20` | `704560` | `704550` | `705090` |
| 622 `WarehouseUi::SetInventory` | `D37230` | `EBD1E0` | `EBE320` | `EBE3C0` | `EBF8F0` |
| 623 `WarehouseUi::CanShow` (entry) | `D4B070` | `EE0CD0` | `EE1E00` | `EE1EA0` | `EE33D0` |
| 624 `UiStage::RequestClose` | `66A7B0` | `7367E0` | `736F20` | `736F10` | `7378B0` |
| 625 `UiInputContext::SetStageBlock` | `A98AD0` | `BA1450` | `BA1C50` | `BA1D10` | `BA2CA0` |
| 626 `UiPhaseManager::OwnerRoot` (global slot) | `6D691E0` | `71ACC10` | `71AEAA0` | `71B1A90` | `71B5CF0` |
| 627 `UiPhaseManager::OwnerMember` (**offset**) | `20` | `20` | `20` | `20` | `20` |
| 628 `UiStage::PostControlCommand` | `60E0F0` | `6CAD00` | `6CB580` | `6CB570` | `6CC110` |

Recipe provenance and full descriptions live in [the source symbols](../../db/symbols/storage_ui.json); published descriptions and prototype metadata are in [the catalog](../reference/ids.md). 620, 624, 625 and 628 use the complete entry leads extracted from 3521. 621 matches an internal instruction and subtracts 16, with the entry checked against exception metadata. 622 follows the unique call in the existing warehouse handler's `SetInventory` string case. 623 uses the unique **primary** warehouse RTTI vtable, slot 6 (`ptr 0x30`). 626/627 decode the same native receiver-acquisition caller.

### Phase request and transition

**Checked, all five:** 620 consumes `RCX=manager`, `DL=screen`, `R8B=enable`; there are no incoming stack arguments and no usable result. Its published prototype is `void(ptr, u8, u8)`. It acquires the manager's native scope, allocates a 16-byte request with native TLS-aware allocation, writes screen at request+8 and enable at +9, and transfers it into a native request array. It deletes any untransferred request, releases its scope, and, for nonzero enable, locks the object at manager+0x10, writes that object's +0xA0 byte to 1, then unlocks. This is neither a bool acceptance result nor storage authorization.

**Checked, all five:** 621 consumes that array, resolves old/new view-name lists, updates phase state and invokes the native transition machinery, including list/request cleanup. It is not specific to storage. No prototype is published for this broader consumer. The request array pointer/count and phase/screen byte fields differ across builds:

| Build | Request array/count | Phase/screen | Phase/screen write instructions | Receiver-acquisition caller |
|---|---|---|---|---|
| 2976 | `+68 / +70` | `+28 / +2A` | `6416EA / 6416EE` | `1281D16` |
| 3392 | `+78 / +80` | `+30 / +32` | `704750 / 704754` | `1456686` |
| 3424 | `+78 / +80` | `+30 / +32` | `704E90 / 704E94` | `14577B6` |
| 3446 | `+78 / +80` | `+30 / +32` | `704E80 / 704E84` | `14582B6` |
| 3460 | `+78 / +80` | `+30 / +32` | `7059C0 / 7059C4` | `145B3C6` |

**Checked:** each receiver caller loads the pointer at 626, reads its pointer member 627 (+0x20), and calls 620 at caller+0x13 with screen 8 and enable 1. It demonstrates acquisition for a **non-storage** menu action. It does not establish lifetime, a storage selection, eligibility, or a thread suitable for scripting. The two pointees remain borrowed; neither is a player identity.

**Checked:** the native view-name builder takes the phase in DL and screen in R8B. For phase 4, selector `0x0E` adds `subtitle`, `alert` and `ingamemenu`. It is not a private-storage kind. The separate selector 5 contains the literal `store`; that string alone also does not establish private-storage semantics. Do not confuse 388's derived/configurable `StoreScreenId` with 3521's literal `0x0E`.

| Build | Name builder | Phase table / phase-4 arm | Screen table / 0x0E arm | `ingamemenu` LEA / string | Selector-5 `store` LEA / string |
|---|---|---|---|---|---|
| 2976 | `640540` | `640DC0 / 6405D6` | `640DDC / 640793` | `640812 / 558EB20` | `640B22 / 558EC80` |
| 3392 | `703460` | `703DB8 / 7034F6` | `703DD4 / 7036B3` | `703732 / 590D088` | `703A42 / 590D01C` |
| 3424 | `703BA0` | `7044F8 / 703C36` | `704514 / 703DF3` | `703E72 / 590EFF8` | `704182 / 590EFE4` |
| 3446 | `703B90` | `7044E8 / 703C26` | `704504 / 703DE3` | `703E62 / 59110A8` | `704172 / 5911094` |
| 3460 | `7046D0` | `705028 / 704766` | `705044 / 704923` | `7049A2 / 59150D0` | `704CB2 / 59151F0` |

### Warehouse visibility: a signature that still matches the wrong method

**Checked:** RTTI `.?AVUIGamePlayControlRootWarehouse2@uiCommonScript@pa@@` identifies these primary vtables. Slot 6 jumps to the listed complete bodies. 623 consumes only RCX and returns the raw byte in AL (published `u8(ptr)`); without a valid UI dependency it returns zero, otherwise it copies control+0x130. This is a UI visibility result, not a storage entitlement, range or controlled-actor check.

| Build | Primary vtable | Slot-6 body | Visibility byte read | Old CanShow AOB match |
|---|---|---|---|---|
| 2976 | `565A548` | `A95F910` | `A95F977` | `A95F910` (same body) |
| 3392 | `59E2EE8` | `A3C9F20` | `A3C9F61` | `A737AB0` (**different method**) |
| 3424 | `59E53F8` | `A5044E0` | `A504521` | `A7C2970` (**different method**) |
| 3446 | `59E7470` | `A277270` | `A2772B1` | `A58B170` (**different method**) |
| 3460 | `59EAF18` | `A1D4640` | `A1D4681` | `A48A100` (**different method**) |

The old pattern is `48 83 EC 28 48 8B 41 ?? 49 89 C9 48 85 C0`. **Checked:** it is unique on all five images, yet it ceases to identify the warehouse's method after 2976. Signature uniqueness alone would therefore create a wrong ID. The RTTI recipe avoids that error.

**Checked:** 2976 supports an indirect dependency through control+8 -> +0xA0 and a helper, then an indexed fallback. The later warehouse bodies only use the indexed path: control+8, u16 index at +0x8A (not FFFF), owner+0x58 -> +0xB0 -> +0xB8 table, index below count and a nonnull element. They do not traverse an actor or check chest range. A method may also be shared by other controls; matching its address or even the warehouse vptr does not prove ownership of a particular live storage window.

### Binding, stage commands and cleanup

**Checked:** existing ID 167 is the warehouse event handler. The following `SetInventory` literal comparison and direct call prove 622's identity independently of old mod prologues. RCX is a warehouse control, RDX a NUL-terminated binding string. The native parser splits semicolon/comma fields, manages temporary strings and per-binding vectors, refreshes models and destroys temporary state. A null string is handled, but arbitrary script text and a fabricated event have no approved contract. Binding a window does not establish the ordinary chest interaction's eligibility/range or acquire a new valid UI stage.

| Build | Existing 167 | `SetInventory` literal-reference instruction | CALL 622 | RegionInventory scope CALL / actor read-lock CALL |
|---|---|---|---|---|
| 2976 | `D35790` | `D35E2D` | `D35E47` | `D375BC / D375E3` |
| 3392 | `EBB780` | `EBBE12` | `EBBE2C` | `EBD54B / EBD570` |
| 3424 | `EBC8C0` | `EBCF52` | `EBCF6C` | `EBE68B / EBE6B0` |
| 3446 | `EBC960` | `EBCFF2` | `EBD00C` | `EBE72B / EBE750` |
| 3460 | `EBDE90` | `EBE522` | `EBE53C` | `EBFC5B / EBFC80` |

**Checked layout witnesses, not a raw-write API:** the binding array/count uses +0x168/+0x170, and associated native state uses +0x188 on all five. Another pointer/count pair consumed during model update changes twice; treating the whole controller as one fixed layout would be wrong.

| Build | Array / count / associated-state instructions | Additional model pointer/count members and load instructions |
|---|---|---|
| 2976 | `D373C3 / D37325 / D3732C` | `+488/+490` at `D37ACC / D37AD3` |
| 3392 | `EBD370 / EBD2D5 / EBD2DC` | `+508/+510` at `EBDA59 / EBDA60` |
| 3424 | `EBE4B0 / EBE415 / EBE41C` | `+510/+518` at `EBEB99 / EBEBA0` |
| 3446 | `EBE550 / EBE4B5 / EBE4BC` | `+510/+518` at `EBEC39 / EBEC40` |
| 3460 | `EBFA80 / EBF9E5 / EBF9EC` | `+510/+518` at `EC0169 / EC0170` |

**Checked:** 624 preserves incoming RDX stage reference, R8 UI value/control and R9 text; it resolves the value's string, acquires a world-manager actor scope, finds a stage, constructs two native `staticstringA` arguments, dispatches byte command `0x0A`, and releases strings, stage and actor scopes. The label `RequestClose` is **inferred** from mod use/native consumers; no complete prototype or generic close permission is published. The stage payload member is +0x58 on 2976 and +0x60 later.

| Build | Stage lookup CALL / target | Payload member read | Command-byte write / dispatch CALL / target | Stage-reference cleanup CALL |
|---|---|---|---|---|
| 2976 | `66A850 / 669140` | `66A863` | `66AB57 / 66AB5D / 5DAD20` | `66AC3C` |
| 3392 | `736880 / 734F90` | `736893` | `736B8D / 736B93 / 695340` | `736C79` |
| 3424 | `736FC0 / 7356D0` | `736FD3` | `7372CD / 7372D3 / 695BC0` | `7373B9` |
| 3446 | `736FB0 / 7356C0` | `736FC3` | `7372BD / 7372C3 / 695BB0` | `7373A9` |
| 3460 | `737950 / 736060` | `737963` | `737C5D / 737C63 / 696590` | `737D49` |

**Checked:** 625 takes context RCX, an eight-byte stage-key reference RDX, and level R8B. Under its native scope, zero removes the matching record; nonzero inserts/updates a 16-byte key/level record. It recomputes the maximum level, refreshes native state when that changes, and releases the scope. Removing a record uses the native vector operation, not just clearing the effective byte. It is not a universal input-capture primitive.

| Build | Record vector / effective byte | Vector LEA / effective-byte write |
|---|---|---|
| 2976 | `+210 / +230` | `A98B1C / A98D3E` |
| 3392 | `+238 / +258` | `BA149C / BA16CE` |
| 3424 | `+238 / +258` | `BA1C9C / BA1ECE` |
| 3446 | `+238 / +258` | `BA1D5C / BA1F8E` |
| 3460 | `+238 / +258` | `BA2CEC / BA2F1E` |

**Checked:** 628 takes an already constructed native event wrapper in RCX, a full actor key in EDX, native string references in R8/R9, and stage-key/command-data references at entry RSP+0x28/+0x30. The prologue saves three registers and subtracts 0x90, so the latter reads appear at current RSP+0xD0/+0xD8. Wrapper+0x1A selects two native dispatch/queue paths. In the other path, the function locks the native event manager, retains/copies string and command-container state, enqueues it, releases temporary references and unlocks. This is not sender 335 and its normal return does not acknowledge an open window. The wrapper construction, full payload ABI and actor ownership are incomplete; no prototype metadata is published.

**Checked actor-key argument:** five native direct calls per build load EDX from actor+0x60 before calling 628. This agrees with the `ActorKey` parameter in the `UIEventWrap` RTTI specialization. One witness per build is below; it disproves treating 3521's fixed `0xA0100001` as an actor-independent event ID. It does not prove that every caller's actor is the local controlled player.

| Build | Native caller containing the dispatch | Actor-key read into EDX | CALL 628 |
|---|---|---|---|
| 2976 | `5E5040` | `5E8F4F` | `5E8F59` |
| 3392 | `69F670` | `6A44E6` | `6A44F0` |
| 3424 | `69FEF0` | `6A4D66` | `6A4D70` |
| 3446 | `69FEE0` | `6A4D56` | `6A4D60` |
| 3460 | `6A08C0` | `6A5736` | `6A5740` |

Only 620 and 623 receive prototype metadata. Partial register observations for 621/622/624/625/628 are intentionally not promoted to complete call contracts.

## What the retained mods actually change

All facts in this section are **checked in the named ASI**, not a claim that the mod works on the five game builds. The game-site identities are the separate checks above. An unsupported signature or guessed field cannot acquire a trustworthy game address merely because the mod labels it as storage.

### 388: PrivateStorageAnywherePLUS 1.6.0

- The CanShow detour at `9BA0` captures a warehouse controller by vptr. While the mod is active, `9C6F..9C84` returns the comparison with its captured controller without forwarding the original; other controls can receive false. Inactive execution forwards at `9C88`. This is a broad visibility substitution, not a local-player availability policy.
- `2970` initializes the panel: it requests a menu phase (`29C4`), fabricates event bytes `0x15` and `0x0E` with zeroed other event arguments (`2A5A/2A6C`, `2AE7/2AF9`), and has a byte-write fallback (`2B22`). It resets three consecutive u16 values to FFFF (`2B5C/2B64`), saves a panel qword and, conditionally on the old value looking like a small scalar, writes the configured panel value (`2C78`). These are additional state changes beyond the visibility hook.
- It unbinds/rebinds native inventory text through the captured binder, manages titles and tracks local open/close state. The INI defaults select private panel value `0x276` or housing `0x2D1`; these are **mod settings**, not checked cross-build storage-kind enums. The six configured panels include private, gathered materials, dresser, refrigerator, symbol and collecting.
- Its menu wrapper `4870` uses the borrowed owner-root/member path. The wrapper's AL=1 at `4901` means its protected call returned without the wrapper's fault handler; it is not a native opening acknowledgement. The INI derives/configures `StoreScreenId`, so it must not be replaced with 3521's literal selector.
- Panel restoration, native unbinding/rebinding and phase-close handling are required parts of this mod's approach. Capturing a prior pointer/value is not proof that restoring it after save load, actor replacement or UI destruction is safe. Those lifetimes remain unresolved.

### 3089: Open Storage Anywhere 1.6

- The visibility detour `29F0` captures matching controls and can return true at `2A3A`, or false on another active-state branch, bypassing the original; otherwise it tail-forwards at `2A76`. `3890` is a separate controller observation/forwarding detour, not the bool override.
- The action body `2A80..3335` saves/clears a 22-byte block at a captured object's +0xCA9 (`2D69..2DC7`), writes 1 at +0xCAD/+0xCB5 (`2DD3/2DDF`), changes another object's words at +0x105E/+0x105F (`2F55..2F98`), and saves/restores a 32-byte region at +0xCB0 (`3074..30A5`, `3551..357B`). These are opaque mod-assumed layouts, not five-build native contracts.
- It fabricates warehouse commands `0x15` and `0x0E` at `3124/313A` via `4160` (which zeroes RDX/R8 and makes a stack event), calls the captured binding function through `4220` at `31E9`, and writes controller+0x128 to 1 at `3201..320A`. Close paths clear +0x128 (`2FF0..2FFD`, `35C8..35D6`) and restore saved regions. The write helper `4250` is a guarded byte write, not a native setter. The proven warehouse visibility member in the five target images is +0x130; +0x128 must not be called the same field.
- The mod's `ModeSwitch` detour at `3340` observes DL/R8B and other arguments. Its `ModeSwitch` label is not proof it hooks new ID 621, whose checked consumer takes a manager and reads its queued state. That retained signature has no match in the five inputs.

**Checked scan failure:** retained patterns at ASI `23AF0`, `23B40` (ModeSwitch), `23B90` (Warehouse2Show) and `23C00` (SetInventory) have zero matches on **each** of 2976/3392/3424/3446/3460. The pattern labelled WarehouseHandler at `23CD0` has no 2976 match and matches a different function on the later images (`20956F0 / 2096950 / 2097980 / 209AD50`), not existing ID 167. CanShow has the semantic drift documented above. Thus exact retargeting of this retained implementation's opaque field writes and every old hook is **not established**, and no IDs are minted from those labels. This is a bounded incompatibility finding, not five invented addresses or an in-game crash diagnosis.

### 3521: Private Storage Master 1.1.7

- The opener at `ABE1` calls input-block setter with level 2 (`ACDE..ACFB`), then phase request with selector `0x0E`, enable 1 (`AD2E/AD30`). These are already two independent state changes.
- It constructs UI command payloads `0x12`, `0x14`, `0x0D`, `0x15`, `0x0E` in `AD59..AF5C`, passing them through `B620` and `B7A0`. At `B7B9/B7C5`, the native event call supplies the **fixed actor key** `0xA0100001`, not a general event ID. The mod resolves a `UIEventWrap` RTTI specialization including `ActorKey`, native strings, `SequencerStageId` and `StageChartUIControlCommandData`. This is synthetic multi-command construction, not a captured, authorized ordinary storage action.
- It hooks the existing warehouse handler (`CA90`), stage-close route (`CDA0`), input context (`CCD0`) and phase consumer (`CD60`), as witnessed by hook setup at `BC38`. `CD60` forwards the original then processes pending mod state at `C260`. `CCD0` captures a matching context and forwards. The warehouse observer examines bounded event data/numeric text and marks a local acknowledgement flag (`CC35..CC75`), then forwards; this flag is not a native request receipt.
- `CDA0` compares the stage and `WareHouseView` text and can return zero at `CE28..CE35` without calling the original close route; its other branch forwards at `CE4A`. Cleanup at `C33E..C343` requests phase disable and `C372..C375` removes the mod's stage block with level 0. Suppressing normal close cannot be copied into a helper that promises native cleanup.
- The mod reads manager+0x28 at `C28C` while its checked native phase site uses +0x30 after 2976. Matching its function signatures does not validate all its state assumptions. Capacity/stack and automatic-transfer features in this ASI are outside this map and are not enabled or mapped as storage-opening permission.

## Controlled identity and calling thread

**Checked, all five:** the ordinary native close path loads existing WorldSystem slot 1, reads world+0x30, and acquires a scope from actor-manager+0x50. The binder's `RegionInventory` branch instead acquires a scope from manager+0x58. A separate existing-ID-191 witness reads manager+0x58 -> user actor+0xD8 before acquiring a controlled-character reference. These paths must not be collapsed into the same pointer.

| Build | WorldSystem slot (1) | +0x50 scope getter / member read | +0x58 user getter / member read | +0x58 -> +0xD8 witness | Read lock (319) |
|---|---|---|---|---|---|
| 2976 | `6D69190` | `8B44E0 / 8B44FA` | `8B4570 / 8B4593` | `8B465B` | `393DF0` |
| 3392 | `71ACBC0` | `99C1C0 / 99C1DA` | `99C250 / 99C273` | `99C33B` | `3E3540` |
| 3424 | `71AEA50` | `99C9F0 / 99CA0A` | `99CA80 / 99CAA3` | `99CB6B` | `3E3640` |
| 3446 | `71B1A40` | `99CAB0 / 99CACA` | `99CB40 / 99CB63` | `99CC2B` | `3E3680` |
| 3460 | `71B5CA0` | `99D600 / 99D61A` | `99D690 / 99D6B3` | `99D77B` | `3E3B00` |

**Checked:** the +0x50 getter invokes actor vfunc+0xC0 with selectors 4 and 0x10, then builds a 0x20-byte scope (actor+8, validity byte+0x10, mode+0x11, state+0x18). The +0x58 getter likewise uses native reference acquisition. The binder takes read lock 319 before following scoped user+0x68 -> +0x1A0 -> +0x38 -> u16+0x22, releases that lock, then releases the user scope. These are native ownership operations, not permission to walk cached raw pointers from FRAME.

**Inferred:** manager+0x50 is the controlled client actor, as already qualified by ID 194. **Unresolved:** whether that actor, user+0xD8, the posted actor key, warehouse focus and storage owner coincide during possession, character switch, load, remote interactions or UI replacement. Neither WorldSystem nor phase OwnerRoot identifies that equality. Existing PlayerBase slot 2 is not a substitute for the checked client path. A later helper needs scoped full actor-key/vptr and stage/owner correlation, not only a matching warehouse class or nonnull pointer.

| Build | Checked observation sites | Actual calling thread / FRAME equality |
|---|---|---|
| 2976 | Native phase caller `1281D16`; stage actor acquisition `66A833`; binder lock `D375E3` | **Unresolved; no live storage trace** |
| 3392 | `1456686`; `736863`; `EBD570` | **Unresolved; no live storage trace** |
| 3424 | `14577B6`; `736FA3`; `EBE6B0` | **Unresolved; no live storage trace** |
| 3446 | `14582B6`; `736F93`; `EBE750` | **Unresolved; no live storage trace** |
| 3460 | `145B3C6`; `737933`; `EBFC80` | **Unresolved; no live storage trace** |

Native queues, locks, TLS allocators and mod polling/hook callbacks do not prove a particular thread. An equipment trace or method name containing Client/UI does not establish storage FRAME affinity. No thread ID, native lock bound or safe reentrancy contract can be obtained from these files alone.

## Exact decision for the later request job

**Single site to adjust: none approved. Adjustment: none.** Do not create an enabled adapter from these IDs. The smallest safe current design is to leave `game.request.open_storage(kind)` unavailable; if a later API job needs an explicit refusal surface, its reason should state that the ordinary storage action, controlled-player ownership and calling context are unverified. This job adds no API, stub, enum, config key, hook or Lua-host behaviour.

| Candidate | Why it fails the requested single-site contract | What must stay native |
|---|---|---|
| 623 visibility result | UI dependency/visibility only; forcing it does not create an owned stage or binding and can affect other controls | Original visibility and all other controls |
| 620 phase request or 621 phase state | Generic menu layer; no storage-kind/eligibility/range/owner contract | Request allocation, phase arbitration, transition and teardown |
| 622 binding / synthetic 167 event | Operates on a supplied live controller and binding text; no ordinary-action acquisition | Parsing, models, focus, owned-storage selection and rebuilding |
| 628 synthetic stage-command series | Requires wrapper, stage, strings and command data plus phase/input changes | Event context, actor association, dispatch order and refcounts |
| 624 close suppression / 625 input write | Adds more state and can interfere with unrelated UI ownership | Native close, stage references, per-owner input records and effective-level recomputation |

**Proposed only, pending proof:** locate the ordinary client/UI storage action *before* these downstream effects. A future request may select only an already exposed, available owned storage kind in that action's genuine native context and invoke that action once on its proven dispatch thread. The precise action entry/argument and any single selection site are **unresolved**, so there is currently no approved prototype, enum mapping or intervention point. A screen selector, panel value, definition key and storage kind are different concepts.

Eligibility, unlock state, interaction/range checks, actor/stage ownership, other actors and native failure results must remain unchanged. Do not manufacture an NPC/chest, bypass range, construct an actor key/stage ID, expand capacity, transfer items or retry on a different actor. Success reporting must distinguish “request accepted for dispatch” from a correlated visible window. Cancel pending intent on close, loading/title, actor/stage replacement, script unload or loss of approval. Do not replay it into a replacement context.

The policy branch's small atomic scalar-result adapter model does not authorize retaining UI/controller pointers or building event payloads. No checked scalar predicate here is sufficient for this request. A policy would require its own proven single native site, default-off/owner/reset semantics, exact-build gates and once-only forwarding. Do not enlarge that framework with heaps, locks, payloads or Lua calls inside detours to reproduce these mods.

**Cleanup/rebuild contract:** leave stage construction, inventory-binding/model rebuild, event payload retention/release, phase transitions and per-stage input removal to the ordinary native action and its normal close path. Cancel a pending request rather than write back a cached panel or pointer after ownership changes. Reload, character switch and destruction require fresh acquisition; retaining a previous GUI pointer is not a rebuild. There is no demonstrated rollback for the mods' multi-site overrides, and no approved raw-memory restoration sequence. A safe ordinary action may make custom rebuilding unnecessary; that remains a live test, not an assumption.

## Required live checks (not run)

1. With mods disabled, trace a real private chest and each available housing storage from cold open through close. At 620-625/628 and 167, record caller/thread, scoped full actor key/vptr, user-controlled identity, stage key/generation, control identity, selector, native result and event order. Release native scopes before any script callback. Record FRAME identity independently; compare actual thread IDs and call nesting.
2. Find and verify the ordinary action entry upstream of those effects, including every argument and owning lifetime on each supported build. Establish where unlock/eligibility, interaction range and storage-owner checks occur. A denied, out-of-range, unavailable or other-actor action must still be denied. No artificial success, fabricated event or silent fallback is allowed.
3. Establish kind-to-native-choice mapping from successful ordinary actions. Test private and each owned housing category separately, missing/unowned storage and unloaded housing. Do not promote `0x276`, `0x2D1`, `store`, or screen `0x0E` into a public enum.
4. Compare normal close, Escape, nested menus, rapid open/close, repeated request, loading/title, save reload, character switch, possession and controller destruction. Verify balanced native references, unchanged other-actor windows, phase restoration, binding/model refresh and removal of only the intended input record. Check input recovers on every failed/cancelled open.
5. Bound native scope acquisition/cleanup and verify reentrancy/queue cancellation on the actual dispatch thread. If that thread is not FRAME, establish an existing authorized dispatch mechanism before enabling requests; don't call into the native scopes from an arbitrary callback.
6. Only after these pass, test a default-off request implementation against the same ordinary traces, including native denial and concurrent UI actions. Correlate “opened” to the exact request/actor/stage, not a nearby handler event. A synthetic/fake-host pass cannot establish any of these facts.

## Input fingerprints and reproducibility

All hashes below are full-file SHA-256. Inputs were opened read-only; no game process, dump capture, installation or mod mounting was performed. Paths are relative to the owning CDAL project.

| Game input | Bytes | SHA-256 |
|---|---:|---|
| `2976.cddump` | 389722112 | `c2543079f48acf02cc51cf6e165482d379592bc51927a49a06dc813ec3921a9a` |
| `1.0.0.3392.cddump` | 339058688 | `fc69f3a905f6739700aecf373ef8a6f732c59ec5befdc81b5df1d239cf21a709` |
| `1.0.0.3424.exe` | 336264088 | `d4855c08998638f07fa8fae08bd6249261f10c8fec2215effc29cb339e7fa525` |
| `1.0.0.3446.exe` | 332786072 | `fec07be1b725a46624d31fcd74bf3730ea809765226cea6bde01607ab2d79f66` |
| `1.0.0.3460.exe` | 329084312 | `4e38ce1d8fe98eee7be0e26026a1d24ea6a17e80aa88e906b5f3ed553af11f63` |

| ASI under `asi-mods/mods/` | Bytes | SHA-256 |
|---|---:|---|
| `388-PrivateStorageAnywherePLUS/15215-1.6.0/files/PrivateStorageAnywhere.asi` | 236032 | `7a9b64a536f07d8d93e7fb9cd7f840b77f86715d8ec0aed93536c91bf7512856` |
| `3089-Open-Storage-Anywhere---Teleport-Included/13202-1.6/files/OpenStorageAnywhere.asi` | 218624 | `7d259e12d5666e3524eab56f134c08417fcd242a724490a121c62f4d864d9ed5` |
| `3521-Private-Storage-Master/17644-1.1.7/files/PrivateStorageMaster.asi` | 378632 | `dbe059991ae19d4c724ce1cd6fa37fff9c208f73c9dfb212f130620d9ed7ac19` |

The review scripts ran outside the repository with the repository resolver and Capstone. They assert unique resolution of all 45 new build values, and check warehouse RTTI identity, request field stores, phase tables, the binding selector/call edge, receiver acquisition, input layouts and native actor-scope paths. The per-build addresses and distinctions needed by later work are kept in this document.