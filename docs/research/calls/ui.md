# UI, menu-time and startup movie calls

**Status: partial research, not an enabled service.** The seven images locate
both native menu-time samples and connect No-Intro-Splash 0.6's factory
caller to the existing movie-write site. Quick Menu Hotkeys' panel entry and
its caller list are mapped, but the panel entry's complete result, receiver
lifetime, close call contract, sub-tab function and owner thread are not established.
The first use of either startup site relative to BSX is also not established.
Do not turn these findings into a callable Lua helper without the missing
checks below. No gameplay trace was performed.

An RVA is an address relative to the game executable's base. **Checked**
below means the listed instructions or retained ASI data were inspected;
**inferred** means a name or runtime interpretation. `resolved` means the
stored address was found offline, not that the call is safe. Each of the
seven images was opened read-only and closed before the next. The 2976 and
3392 inputs are memory images; the other five are executables. PE timestamp
and image size matched the corresponding build record. No game was run.

IDs 1500 and 1501 come from the interaction gap research; this page uses them to identify those sites. 1502, 1503 and 1504 were added with this research. Existing ID 323 already has a complete seven-build prototype. 1502 and 1503 are instruction sites; 1504 is a function whose incomplete contract has no published prototype.

## Per-build witnesses

The entries and instructions in this table were **checked** on each image.
The panel entry signature, splash signature, ID 140 entry signature, and ID
323 entry signature each matched exactly once in executable sections. The
No-Intro factory-caller pattern also matched once, and its import was
`MFPlat.dll!MFCreateMFByteStreamOnStream`; its following stream call was ID
59 in every image. The interaction gap research associates the 2976 panel entry with
Quick Menu Hotkeys; equivalence to that mod's target on later builds remains
**inferred** from matching bodies and native name callers.

| Build | Panel 1501 entry | Splash 1500 | Getter 323 | Timer 1502 | Sample 711 | Return 1600 | MF factory call | Factory return 1503 | Write 59 |
|---|---|---|---|---|---|---|---|---|---|
| 2976 | `D7D870` | `44EEDA` | `35CD990` | `AD131F` | `AD14DB` | `35CDA38` | `314AAAF` | `314AAB5` | `314AADB` |
| 3392 | `F15270` | `4F287A` | `3893470` | `BDBACF` | `BDBC8B` | `3893518` | `33F6F14` | `33F6F1A` | `33F6F40` |
| 3424 | `F163A0` | `4F2B7A` | `3894A20` | `BDC2CF` | `BDC48B` | `3894AC8` | `33F84B4` | `33F84BA` | `33F84E0` |
| 3446 | `F16440` | `4F2BEA` | `3896320` | `BDC38F` | `BDC54B` | `38963C8` | `33F9DE4` | `33F9DEA` | `33F9E10` |
| 3460 | `F17A50` | `4F35AA` | `3899E50` | `BDD6BF` | `BDD87B` | `3899EF8` | `33FD934` | `33FD93A` | `33FD960` |
| 3462 | `F17A50` | `4F35AA` | `389A210` | `BDD6BF` | `BDD87B` | `389A2B8` | `33FDCD4` | `33FDCDA` | `33FDD00` |
| 3479 | `F17A00` | `4F35AA` | `389A140` | `BDD68F` | `BDD84B` | `389A1E8` | `33FDC24` | `33FDC2A` | `33FDC50` |

At 1502 the original instruction is `vmovaps [rax-0x48],xmm7`. RCX is the
frame owner and RAX is the entry stack pointer. RSP has moved by `0x1D8`;
XMM6 has been saved but XMM7 and several other nonvolatile XMM registers
have not. This point lies **inside a prologue**. A hook must preserve the
entire context and unwind behavior; this witness alone does not prove a
particular trampoline is safe there.

## Quick Menu Hotkeys 1.11.0 (Stevi)

### Panel names and the mod's control flow

The following table is **checked in the supplied ASI's static 11-record
configuration table**. These are names handed to the game, not proofs that
all panels exist or can safely be opened on every game build. The configured
name/event may be changed by the user.

| Setting | Default game panel name |
|---|---|
| Inventory | `InventoryEquipmentPanel` |
| QuestBook | `QuestMenuPanel`; the mod can select `QuestMenuPanel2` when its resolved quest flag is set |
| SkillBook | `SkillTreePanel` |
| Knowledge | `KnowledgePanel2` |
| Options | `LogoutView` |
| Map | `WorldMapView` |
| Challenge | `ChallengeMenuPanel2` |
| FactionQuest | `FactionQuestMenuPanel` |
| Guides | `PlayGuideView` |
| Notifications | `AlertHistoryView` |
| Pet | `PetView` |

**Checked ASI behavior:** the hotkey path checks a text-modal flag when
`ModalGate` is enabled and posts its own message. Its window procedure handles
message `0x5F5` by calling the panel action and `0x5F6` by calling its close
helper. The action at ASI `6D6D` calls its resolved panel target with the
captured UI manager in RCX, selected NUL-terminated name in RDX, and either
a configured event-string pointer or null in R8. The original mod obtains
its manager from a previous 1501 hook (`19F0`) or an optional resolved chain;
the observed capture stores a raw pointer and does not take a reference.
That observation does not prove validity after reload or destruction.

The mod's close helper at ASI `1464` calls a separately resolved function
with RCX loaded from a separately resolved menu root and zero in EDX and R8D.
Reproducing its resolver finds the **candidate now recorded as ID 1504**:
two native sites per build agree on the entry, manager root and `+0x98`
member. The body and both caller instruction boundaries were checked on
all seven. This links the mod's static selection logic to a native request
function; it is not a live run of the mod or proof that the request closes
a panel. The new entry signature is unique on each image.

| Build | ID 1504 entry | Root slot RVA; manager member | Two confirming native calls |
|---|---|---|---|
| 2976 | `63F200` | `6D691E8`; `+0x98` | `10EECD0`, `10EF436` |
| 3392 | `701FA0` | `71ACC18`; `+0x98` | `12AECD0`, `12AF446` |
| 3424 | `7026E0` | `71AEAA8`; `+0x98` | `12AFDC0`, `12B0536` |
| 3446 | `7026D0` | `71B1A98`; `+0x98` | `12B0850`, `12B0FC6` |
| 3460 | `703210` | `71B5CF8`; `+0x98` | `12B3960`, `12B40D6` |
| 3462 | `703210` | `71B6CA8`; `+0x98` | `12B3960`, `12B40D6` |
| 3479 | `703210` | `71B6CA8`; `+0x98` | `12B3910`, `12B4086` |

At 1504 entry RCX is the borrowed manager, DL and R8B are saved as bytes.
The function acquires a native scope, creates a request with those two bytes
at `+8` and `+9`, transfers it to manager `+0x68` on 2976 or `+0x78` on the
other images, and cleans up untransferred state and its scope. The mod uses
`0,0`; one checked native path uses `0,1` and the other uses `0,0`. Exact
byte meanings, all pointer ownership, lock/thread behavior and any useful
return remain unclassified; the function has **no published prototype**.
It is shared by many callers, so do not call it merely because its address
is known. A scan found 15 instruction-aligned direct calls in each build,
with zero unclassified raw `E8` candidates; indirect calls are still unknown.
The complete aligned call-instruction inventory is:

- **2976:** `861A42`, `869A16`, `90086B`, `951E96`, `952870`, `954941`, `954A81`, `A9A113`, `AA56BF`, `10EECD0`, `10EF436`, `10EFEE4`, `10F0114`, `9F927A4`, `AA40018`.
- **3392:** `944D2A`, `94CD20`, `9EA48B`, `A405E6`, `A410D0`, `A430ED`, `A432AF`, `BA2B50`, `BAF41F`, `12AECD0`, `12AF446`, `12AFFD4`, `12B01C4`, `9C1B734`, `A478991`.
- **3424:** `94555A`, `94D550`, `9EACBB`, `A40E16`, `A41900`, `A4391D`, `A43ADF`, `BA3350`, `BAFC1F`, `12AFDC0`, `12B0536`, `12B10C4`, `12B12B4`, `9D72FE4`, `A5AA5A1`.
- **3446:** `94558A`, `94D580`, `9EAD7B`, `A40ED6`, `A419C0`, `A439DD`, `A43B9F`, `BA3410`, `BAFCDF`, `12B0850`, `12B0FC6`, `12B1B54`, `12B1D44`, `9B229A4`, `A2EFE01`.
- **3460:** `9460CA`, `94E0C0`, `9EB8CB`, `A41A26`, `A42510`, `A4452D`, `A446EF`, `BA43A0`, `BB0C6F`, `12B3960`, `12B40D6`, `12B4C64`, `12B4E54`, `9AE24B0`, `A265F71`.
- **3462:** `9460CA`, `94E0C0`, `9EB8CB`, `A41A26`, `A42510`, `A4452D`, `A446EF`, `BA43A0`, `BB0C6F`, `12B3960`, `12B40D6`, `12B4C64`, `12B4E54`, `9B0DB24`, `A2D9091`.
- **3479:** `94609A`, `94E090`, `9EB89B`, `A419F6`, `A424E0`, `A444FD`, `A446BF`, `BA4370`, `BB0C3F`, `12B3910`, `12B4086`, `12B4C14`, `12B4E04`, `9BC7071`, `A3DFA11`.

After an open, when the configuration calls for an empty-event sub-tab, the
ASI looks up `MainMenuView2` and scans at most 64 sub-tab records. At ASI `703D` it writes a selected index and at `7055` it
calls another separately resolved helper with a nested object in RCX, the
index in EDX, and zero in R8D/R9D. Those offsets, helper target and full
contracts have **not** been validated on the seven game images. Do not
substitute 1501 for close or treat it as a complete sub-tab API.

The ASI's resolver searches the first `0x1000` bytes from its selected
panel entry for a register-zeroing sequence followed by a 32-bit load at
member `+0x1AC`, then follows a nearby direct call. A reproduction of that
literal search found **zero** matches in that window on every supplied
image. A single nearby native sequence on each image instead reads
`[rdi+0x1CC]`, then calls the following target. This is a checked neighboring
call and an **unproven lead**, not the ASI's verified sub-tab target:

| Build | `+0x1CC` load | Direct call | Candidate target |
|---|---|---|---|
| 2976 | `D7E12D` | `D7E138` | `E485D0` |
| 3392 | `F15B65` | `F15B70` | `FFC590` |
| 3424 | `F16C95` | `F16CA0` | `FFD730` |
| 3446 | `F16D35` | `F16D40` | `FFDED0` |
| 3460 | `F18345` | `F18350` | `FFF580` |
| 3462 | `F18345` | `F18350` | `FFF580` |
| 3479 | `F182F5` | `F18300` | `FFF530` |

The ASI also directly uses its own `+0x1A8/+0x1AC` layout. Do not replace
those offsets with `+0x1CC` or call the candidate until the object identity,
layout, call's complete arguments and the mod's intended behavior are proven.

For modal gating the ASI hooks the text-edit site already catalogued as 1034,
records information from its result, and uses its own flag/input logic.
A flag set by one observed opener does not prove that all modals are covered
or that a modal is still closed when a queued action runs. Retain the game's
normal modal/eligibility behavior. In particular, never force storage
visibility or bypass its range, ownership or eligibility checks.

### Entry and native callers

**Checked on all seven:** 1501 starts with a normal prologue, not an entry
jump. It saves the first three incoming values and uses RCX as a manager,
RDX as a panel-name pointer and R8 as a second pointer. Native callers at
2976 `D226C8` / 3460 `EA6C8F` supply `ChallengeMenuPanel2`, and at 2976
`D54BFB` / 3460 `EEDA91` supply `InventoryEquipmentPanel`; equivalent
call/name references were checked on the other images. The native calls pass
R8 from a separate RIP-relative address. The exact event meaning, all reads
and retention of that pointer, incoming R9/stack behavior across all paths,
and the return contract are **not complete**. The entry's paths call other
helpers and leave different values in RAX. Do not publish `void` or any
other prototype merely because several callers ignore the immediate result.

The list below records every `E8` direct call found in executable sections
whose target is 1501 and whose address decoded on an enclosing PE runtime
function's instruction boundary. Zero raw candidates were rejected for lack
of such a boundary. This is a bounded static scan, not proof that all
indirect calls, protected/dynamic code, tail jumps, caller-held scopes or
threads have been found. Each listed caller still needs complete argument and
lifetime tracing before it can justify a new host call.

- **2976 (25):** `D226C8`, `D227B8`, `D32288`, `D54BFB`, `D7F443`, `D7F702`, `D7F94A`, `D7FBA5`, `D91467`, `DBC3BE`, `DE0516`, `E3BD48`, `E83D59`, `10639BB`, `108DF17`, `108E4C5`, `108E7D0`, `108ED7E`, `108EDFA`, `108EE51`, `108EE88`, `1099135`, `10C8E39`, `10DE73D`, `ADF5426`.
- **3392 (25):** `EA4E7F`, `EA4F5F`, `EB871F`, `EEB391`, `F16DDA`, `F1707C`, `F172A5`, `F174EB`, `F2A4FE`, `F5AAD8`, `F85044`, `FF0CCF`, `102E359`, `103544B`, `120C07B`, `12367B9`, `1236DB9`, `12370BE`, `12376CF`, `1237717`, `123776C`, `12377A3`, `12428F9`, `127B380`, `1292195`.
- **3424 (25):** `EA56BF`, `EA579F`, `EB985F`, `EEC4C1`, `F17F0A`, `F181AC`, `F183D5`, `F1861B`, `F2B62E`, `F5BC78`, `F861E4`, `FF1E6F`, `102F4F9`, `10365EB`, `120D16B`, `12378A9`, `1237EA9`, `12381AE`, `12387BF`, `1238807`, `123885C`, `1238893`, `12439E9`, `127C470`, `1293285`.
- **3446 (29):** `EA575F`, `EA583F`, `EB98FF`, `EEC561`, `F17FAA`, `F1824C`, `F18475`, `F186BB`, `F2B6DE`, `F5C148`, `F866B4`, `FF260F`, `102FC99`, `1036D8B`, `120D9BB`, `1237C2E`, `1237C55`, `1237E1A`, `12381AF`, `1238233`, `12387B9`, `1238ABE`, `123913F`, `12391C3`, `1239218`, `123924F`, `1244469`, `127CEF0`, `1293D05`.
- **3460 (29):** `EA6C8F`, `EA6D6F`, `EBAE2F`, `EEDA91`, `F195BA`, `F1985C`, `F19A85`, `F19CCB`, `F2CCEE`, `F5D758`, `F87CC4`, `FF3CBF`, `1031349`, `103843B`, `120F1BB`, `123944E`, `1239475`, `123963A`, `12399CF`, `1239A53`, `1239FD9`, `123A2DE`, `123A95F`, `123A9E3`, `123AA38`, `123AA6F`, `1245C89`, `1280000`, `1296E15`.
- **3462 (29):** `EA6C8F`, `EA6D6F`, `EBAE2F`, `EEDA91`, `F195BA`, `F1985C`, `F19A85`, `F19CCB`, `F2CCEE`, `F5D758`, `F87CC4`, `FF3CBF`, `1031349`, `103843B`, `120F1BB`, `123944E`, `1239475`, `123963A`, `12399CF`, `1239A53`, `1239FD9`, `123A2DE`, `123A95F`, `123A9E3`, `123AA38`, `123AA6F`, `1245C89`, `1280000`, `1296E15`.
- **3479 (29):** `EA6C3F`, `EA6D1F`, `EBADDF`, `EEDA41`, `F1956A`, `F1980C`, `F19A35`, `F19C7B`, `F2CC9E`, `F5D708`, `F87C74`, `FF3C6F`, `10312F9`, `10383EB`, `120F16B`, `12393FE`, `1239425`, `12395EA`, `123997F`, `1239A03`, `1239F89`, `123A28E`, `123A90F`, `123A993`, `123A9E8`, `123AA1F`, `1245C39`, `127FFB0`, `1296DC5`.

The actual native owner of the receiver, allocation/free and reference
rules, reentrancy, locks at each caller, and behavior during save or character
changes remain unknown. The mod's WndProc call is **checked ASI behavior**,
not evidence that arbitrary code on that thread can safely use a retained
manager. BSX observes Windows input on the window thread, but its Lua host
binds to the first FRAME thread. Whether the two OS thread IDs coincide in
this game and when the UI object is owned on either thread are unmeasured.

### Proposed service, currently blocked

A future native-tier `ui.panel(action, panel, event)` could accept only a
bounded enum and copied strings from an approved script. Queue the request;
execute only at a **proven live UI-owner phase** after rechecking a fresh
manager, modal state and the game's ordinary eligibility. A native open would
call the reconciled 1501 only after its ABI and ownership are complete. A
close requires completing the 1504 contract; a sub-tab request requires an
independently mapped function and native state checks. Report `queued`, `attempted`, `observed open/closed`, `refused`
or `cancelled` separately; a normal return is not proof of visible UI.
Cancel on script reload/unload, focus/window replacement, save or actor
change and a bounded timeout; do not reuse a captured manager across them.
No such owner phase or safe invocation has been established here, so this is
an interface proposal, not implementation permission.

## Instant Menu Pause 1.3 (AerowynX)

ID 323 is the existing, uniquely resolved function entry. Its already
published prototype is `float fn(void *control_list_owner)` (RCX, float in
XMM0), with no other incoming or stack arguments on these seven builds.
This is a native call that may invoke UI scripts, not a pure scalar read.
The two direct `E8` calls found in each image are both inside ID 140:

| Build | First call | Second call | UI smoothing offset 710 |
|---|---|---|---|
| 2976 | `AD143C` | `AD14D6` | `0x312C0` |
| 3392 | `BDBBEC` | `BDBC86` | `0x31380` |
| 3424 | `BDC3EC` | `BDC486` | `0x31380` |
| 3446 | `BDC4AC` | `BDC546` | `0x31380` |
| 3460 | `BDD7DC` | `BDD876` | `0x31380` |
| 3462 | `BDD7DC` | `BDD876` | `0x31380` |
| 3479 | `BDD7AC` | `BDD846` | `0x31380` |

**Checked:** both call paths form the manager from the same frame owner
through `frame+0x18 -> +0x88 -> +0x78 -> [pointer]`. The second call is
subject to native flow and enable gates. After it, 711 copies XMM0 to XMM8,
then reads 710; native interpolation and a snap or floor follow. The first
sample has already affected a separate scale path. Changing only 711 is
therefore not the same as the mod's earlier extra call.

The getter walks the pointer/count list behind owner `+0x38`. For each
control it follows `+0xA0` and the descriptor link, accepts state 0/1, and
first evaluates the script virtual when present. A non-1 result, including
an unordered comparison, selects the control; otherwise it tests the
stored descriptor float. The selected control is reacquired and the script
may be called **again** before returning. A newly ineligible selected state
returns 1 without restarting the scan. Descriptor and script fields differ:

| Field | 2976 | 3392/3424/3446/3460/3462/3479 |
|---|---|---|
| Descriptor link after control `+0xA0` | `+0x10` | `+0x28` |
| Descriptor state byte | `+0x26F` | `+0x281` |
| Descriptor speed float | `+0x23C` | `+0x24C` |
| Script pointer | `+0x118` | `+0x118` |
| Script time virtual | `+0x168` | `+0x178` |

**Checked in the supplied ASI:** its callback at `2850` obtains the frame
owner from its hook context, follows that pointer chain, calls its filtered
wrapper at `28D0`, and writes its result at `28D8` to manager `+0x31380`.
That is a **third evaluation**, ahead of the two native ones. The supplied
1.3 ASI uses later-build descriptor and smoothing offsets; do not apply its
fixed `+0x31380` to 2976. ID 1502 identifies the corresponding early timer
instruction on all seven, including 2976, but does not make the ASI itself
portable to 2976.

The filtered wrapper calls the original getter once. For a result strictly
between zero and its near-one cutoff, it walks at most 1024 controls using
its guarded reads, examines eligible descriptor floats, and records the
first non-neutral descriptor speed. It changes the aggregate to zero only
when that speed matches the aggregate within the configured tolerance and
the aggregate matches a configured speed. This numeric match does not prove
the script did not supply the same value. ID 1600 holds the final aggregate,
and on the selected path RBP may name its reacquired descriptor; it does not
reproduce the mod's first-matching descriptor scan. The effect is global to
matching UI contributions, not a controlled-player-only operation.

The synchronous native chain ID 217 -> ID 140 -> ID 323 was checked; each
image has one decoded direct call to 140 and two to 323. The caller's exact
OS thread, all locks, UI object reference ownership, destruction ordering
and permitted reentrancy remain **unmeasured**. BSX's FRAME is a
before-call observation on CDAL ID 33 (`Game::Update`), not a demonstrated
alias for 1502 or for WndProc. Pointer readability alone does not establish
that running the getter from a later FRAME is valid.

### Proposed service, currently blocked

An approved native-tier `ui.menu_time.configure(instant, slow_speeds)` would
copy a bounded list of scalar values and a flag from the script. An audited
adapter could act synchronously at the already-running 1502 path, freshly
obtain the manager, call ID 323 once with it, perform the bounded descriptor
comparison, and update 710 before the native samples. It must preserve the
native call chain, all registers/flags, the prologue and failure behavior;
no Lua, allocation or blocking work may run inside the hook. Configuration
publication and retirement must survive concurrent and nested calls. Report
installation, observations and guarded-write failure separately; a sample
or write is not a gameplay pause confirmation. Disable/reset and cancel on
script unload, approval change and lifecycle transitions without restoring an
old manager pointer. This exact adapter remains **blocked** until the
prologue hook/unwind, lock, reference, reentrancy and teardown contracts are
proven. The safe/changes-tier menu-pause policy remains unavailable.

## No-Intro-Splash 0.6 (Gametism)

### Splash format use

At provisional 1500, the previous instruction loads R8 with the unique
`UI/SplashScreen/SplashScreen_%#.png` format string; the site itself loads
EDX from `[rbp+0x140]`. RCX is selected from a local buffer or a stored
pointer and R9 points to `[rbp+0x3B0]`; the following direct call consumes
that argument setup. This is a code site, not a function entry. Its enclosing
function has one decoded direct caller in each image; indirect callers and
startup scheduling are not fully mapped. No callable format-function
prototype, buffer capacity or string-retention contract is claimed.

The supplied ASI scans for this literal and uses a guarded process-memory
write to change its last `g` to `x`. It changes a shared string, not just
one panel's data. How long the game retains any pointer or formatted output,
and whether the string is used before the mod or a host can act, remain
unknown. Do not assume a native Lua rule installed on a later FRAME has
caught the first use.

### Movie factory, write and ownership

**Checked ASI chain:** the mod scans a factory-caller signature, rejects
ambiguous candidates, checks the imported `MFCreateMFByteStreamOnStream`
slot, and identifies the return address following that call. Its factory
detour compares its own entry return address to that selected address,
forwards to the original factory, and on successful output attaches its
stream-class write observer. In the retained ASI the factory detour starts
at `85C0`, the byte-stream write detour at `7D80`, and its replacement loop
at `89A0`. The stream installer takes a keeper reference and saves the
original vtable `+0x60` method; the write path uses the saved method for
replacement and fallback. These are ASI RVAs, not game IDs.

**Checked on each image:** that exact scanned call belongs to ID 58
`Movie::Open`. Its continuation is new 1503, and the stream write is the
existing ID 59, `call [rax+0x60]`, exactly `0x26` bytes after 1503. At the
factory call RCX is the input `IStream *`, RDX points to a caller-frame
`IMFByteStream *` output, and EAX receives HRESULT. At 59, RCX is that
stream, RDX the byte buffer, R8D the byte count and R9 the caller's writable
count output; EAX is tested for failure. The Windows contracts for the
[factory](https://learn.microsoft.com/en-us/windows/win32/api/mfidl/nf-mfidl-mfcreatemfbytestreamonstream)
and [synchronous Write](https://learn.microsoft.com/en-us/windows/win32/api/mfobjects/nf-mfobjects-imfbytestream-write)
identify the output/reference and write-count conventions. The game has two
decoded direct ID-58 callers per image; they pass a movie state and a path
and test AL. The addresses below are the call instructions, not proof of
which movie is playing:

| Build | Direct ID-58 calls |
|---|---|
| 2976 | `3148B80`, `3148F8C` |
| 3392 | `33F4F40`, `33F534C` |
| 3424 | `33F64E0`, `33F68EC` |
| 3446 | `33F7E10`, `33F821C` |
| 3460 | `33FB960`, `33FBD6C` |
| 3462 | `33FBD00`, `33FC10C` |
| 3479 | `33FBC50`, `33FC05C` |

ID 59 identifies the call instruction, not the address of a single shared
COM method. Other writers can use the same vtable, and the stream class,
path identity, pointer lifetime, teardown and reentrancy need independent
checks. The mod handles partial writes and may seek/reset before falling
back; a failed replacement cannot be reported as a completed movie write.
Do not copy an asset from the mod or fabricate success on an unknown stream.

### Startup timing and proposed service

**Checked in this checkout's source:** BSX's `InitializeASI` early phase is
specified to run on the first game thread before archive reads when the ASI
loader calls it. The normal worker defaults to a 20-second delay; BSX.Lua's
plugin declares no early flag, subscribes to FRAME at plugin load, and
actually discovers/runs scripts on a later bound FRAME. BSX's FRAME adapter
is a before-call hook on ID 33. The source establishes that ordering within
BSX; it does **not** establish whether the first game execution of 1500 or 59
is before plugin load, before the first eligible FRAME, or even whether
those particular sites execute on every startup. That ordering is **unknown**
without an early, observation-only live trace. No claim of an early Lua
startup pass is made.

A future native-tier `startup.splash.configure(mode)` could accept only a
copied enum and approved replacement bytes/identity, prepared before any
relevant use. A native early-phase adapter would identify the exact factory
return 1503 and live stream, hold and release references under the verified
COM/lifecycle rules, preserve all unselected calls, and handle short writes,
position rollback and failure before forwarding the original. A separate
checked splash-string adapter needs a proven installation point before the
first format use and data lifetime through all consumers. Report `installed`,
`matched`, `replacement complete`, `fallback` and `missed startup window`
separately. Cancel pending configuration on unload, keep in-flight data and
hooks alive until calls finish, and refuse on unresolved IDs, unknown stream
identity or a missed first use. No such service is implemented or proven
safe here; existing 1503/59 are observation witnesses, not authorization to
call the factory, write function or arbitrary game code from Lua.

## Reproduction and remaining checks

The probe scripts behind these results ran outside the repository; they fingerprinted and closed one image at a time. The panel scan records all matching direct calls but does not automatically establish argument provenance, indirect targets or an OS thread.

Before enabling a service, trace in a clean controlled game launch with
thread IDs and ordering for early BSX load, first ID 33 FRAME, 1500, factory
1503 and 59. Trace 1501, close/sub-tab calls, modal transitions and receiver
construction/destruction across title, save reload and character changes.
Correlate the timer path, UI-owner thread and FRAME thread, and verify locks,
nesting and teardown. Recheck the signatures and complete the unclassified
arguments/results for every build. An offline address or a normal call return
is not an in-game behavior or coexistence test.
