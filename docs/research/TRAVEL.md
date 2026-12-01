# Fast travel and teleport destinations: five-build offline contract

**Neither `game.travel.destinations()` nor `game.request.fast_travel(id)` is
safe to enable from this map.** The native map action reaches a typed client
request through sender 335, but its unlocked destination catalog, localized
names, UI ownership and callable thread/phase are not established. Arbitrary
coordinate teleport and a carry-across-travel policy remain unavailable.
This change adds research IDs only; it changes no BSX Lua host or policy code.

**Checked** means instructions, data or ASI bytes inspected offline in the
specified images. **Inferred** labels gameplay interpretations and the later
implementation design. A unique pattern, matching RTTI or successful native
return does not establish runtime safety. Tables are checked on all five
builds unless an explicit limitation is stated; call paths are witnesses,
not an exhaustive graph.

## Inputs and reproduction

Game addresses below are hexadecimal **RVAs**; all five supplied images have
preferred image base `0x140000000`. Add the actual module base for a VA.
Member offsets and ASI-relative addresses are identified separately. The
authorized 3392 EXE was absent, so its authorized cddump was used. No process
was attached, game launched, mod installed, or input image copied or modified.

| Build | Read-only image relative to CDAL root | PE timestamp | SizeOfImage |
|---|---|---|---|
| 2976 | `2976.cddump` | `6AB28F00` | `173AB000` |
| 3392 | `1.0.0.3392.cddump` | `6AE2C6A6` | `1435A000` |
| 3424 | `1.0.0.3424.exe` | `6AE387F2` | `145B9000` |
| 3446 | `1.0.0.3446.exe` | `6AE46DD0` | `14268000` |
| 3460 | `1.0.0.3460.exe` | `6AE58024` | `13EE0000` |

| Build | Input bytes | SHA-256 |
|---|---:|---|
| 2976 | 389722112 | `c2543079f48acf02cc51cf6e165482d379592bc51927a49a06dc813ec3921a9a` |
| 3392 | 339058688 | `fc69f3a905f6739700aecf373ef8a6f732c59ec5befdc81b5df1d239cf21a709` |
| 3424 | 336264088 | `d4855c08998638f07fa8fae08bd6249261f10c8fec2215effc29cb339e7fa525` |
| 3446 | 332786072 | `fec07be1b725a46624d31fcd74bf3730ea809765226cea6bde01607ab2d79f66` |
| 3460 | 329084312 | `4e38ce1d8fe98eee7be0e26026a1d24ea6a17e80aa88e906b5f3ed553af11f63` |

The evidence scripts ran outside the repository. They normalize PE/cddump images, include chained unwind fragments, recover the paths and independently check branch bytes/targets, descriptor fields, selected-node bounds and scope members.

Before the IDs were added, every signature variant was checked against every image: **45 ID/build pairs passed**, including misses for build-specific variants. Every successful variant is unique and reaches the stored, disassembled site.

The format and refusal boundaries follow [sleep](SLEEP.md), [interaction](INTERACTION.md), [stack limits](STACK_LIMITS.md), the [request pipeline](REQUEST_PIPELINE.md), guarded reads (`bsx/lua/READS_CONTRACT.md`) and [typed policies](../../bsx/lua/POLICIES.md).

## Catalog reuse and new IDs

Reuse existing 173 (native scene/node travel), 172 (destination marker),
5 (waypoint copy), 318 (opaque server teleport descriptor), 335 (sender),
1/193/194/195/306 (world, actor manager, controlled actor, components, full key),
304/305/319 (native scope/cleanup/read lock), 48/312/313/630/635 and 24/25
(movement/body fields and integration), and 223 (stat-entry delta).
No duplicate ID is introduced for those sites. Only **680-688** are allocated;
**689 remains unallocated**. Full descriptions/recipes are in
[ids.md](../reference/ids.md) and `db/symbols/travel_mapping.json`. Values are marked
`resolved`, not gameplay-verified. These are research anchors, not Lua grants.

| Reused site, independently inspected | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 5 waypoint-copy instruction | `E150C3` | `FC4062` | `FC5202` | `FC59A2` | `FC7032` |
| 172 destination-marker entry | `DECAF0` | `F93320` | `F944C0` | `F94990` | `F96020` |
| 223 stat-entry delta native body | `C7E7960` | `B79BBF0` | `B8DBDD0` | `B763F80` | `B5B0C60` |
| 318 opaque teleport descriptor | `2BCD8A0` | `2E64DF0` | `2E665F0` | `2E67F40` | `2E6BA90` |
| 335 native client sender | `35C670` | `3A5470` | `3A5570` | `3A55B0` | `3A5A30` |

**Checked:** 5 copies source position fields into a map-owned destination
record; 172 participates in marker state. Neither provides the authoritative
unlocked catalog or replaces the checked scene/node confirmation sequence.
Names such as "waypoint" do not make a marker copy an actor-teleport ABI.

| Site / value | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 680 `Map::TravelDialogResult` | `DBC640` | `F5AE70` | `F5C010` | `F5C4E0` | `F5DAF0` |
| 681 `Travel::CheckSceneNodeAvailability` | `654F30` | `71FF90` | `7206D0` | `7206C0` | `721060` |
| 682 `LevelGimmickSceneObjectInfoManager::sInstance` | `6D6E438` | `71B2BE8` | `71B4A50` | `71B7A40` | `71BBCD8` |
| 683 manager `Vtable` | `57B6648` | `5B55E28` | `5B57E30` | `5B59EC8` | `5B5DFF0` |
| 684 `LevelGimmickSceneNode::CopyTravelTransform` | `15DF290` | `18023A0` | `1803440` | `1803FF0` | `1807100` |
| 685 `ClientRequest::BuildReloadStageStart` | `C04D20` | `D2FD30` | `D30530` | `D305F0` | `D31A30` |
| 686 `TrocTrReloadStageStartReq::Receive` | `2A5F580` | `2CE1000` | `2CE2630` | `2CE3F80` | `2CE7AC0` |
| 687 scene `Nodes` **offset** | `20` | `58` | `58` | `58` | `58` |
| 688 scene `NodeCount` **offset** | `28` | `60` | `60` | `60` | `60` |

**Checked:** 680 resolves through the world-map RTTI slot (116 on 2976,
118 later) with build-specific entry-byte checks; 683 is primary RTTI;
686 is its request RTTI slot 2. The other recipes follow disassembled code,
RIP-relative data references or native member displacements. 682 points to
a global pointer slot: dereference once. 687 is a pointer member; 688 is an
inline unsigned u32. The sole new prototype is 684:
`win64 ptr (ptr node, out-pointer output_transform)`, no stack arguments,
RAX returns the output. All arguments and both return paths were checked on
five builds. Incomplete argument meanings prevent prototype metadata on the
other functions; 680 additionally consumes R9 on the later builds.

## Native selection, confirmation and destination data

| Site / value | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| World-map primary RTTI vtable | `566FF50` | `59F7F60` | `59F8320` | `59FA398` | `59FFF88` |
| Existing 173 scene/node travel | `655110` | `720180` | `7208C0` | `7208B0` | `721250` |
| Native scene cache lookup | `4A2630` | `554320` | `554BB0` | `554C20` | `5555E0` |
| Scene-manager RTTI slot-2 publisher | `15E2860` | `1805AD0` | `1806B70` | `1807720` | `180A830` |
| Node-count comparison in 173 | `655421` | `720429` | `720B69` | `720B59` | `7214F9` |
| Node-array addition in 173 | `65556D` | `720568` | `720CA8` | `720C98` | `721638` |
| Node record **stride** | `D8` | `D0` | `D0` | `D0` | `D0` |

| Site / value | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Selected-icon event handler | `DBABA0` | `F59270` | `F5A410` | `F5A8E0` | `F5BEF0` |
| Handler call to 681 | `DBC30A` | `F5AA21` | `F5BBC1` | `F5C091` | `F5D6A1` |
| Controlled scope helper | `64F4F0` | `71A4B0` | `71ABF0` | `71ABE0` | `71B720` |
| Controlled scope inner | `8B44E0` | `99C1C0` | `99C9F0` | `99CAB0` | `99D600` |
| Second scope helper | `64F530` | `71A4F0` | `71AC30` | `71AC20` | `71B760` |
| Second scope inner | `8B4570` | `99C250` | `99CA80` | `99CB40` | `99D690` |
| Position availability predicate | `17EDA40` | `1925E10` | `1927070` | `1927C40` | `192AE00` |

**Checked, five builds:** the selected-icon handler is world-map slot 113
on 2976, 115 later. It reads the selected icon at map `+5C0` / `+5D0` and a
16-byte key at icon `+C8`. Kind byte `+D0 == 0E` selects a packed scene/node
pair: low u32 is scene cache ordinal, high u32 is node index. It looks up the
scene, bounds the index by 688, calls 681 and only stores this pair when AL
is true. The alternate path stores an actor key. It then creates a native
confirmation object and stores its token; token `+28` points back to the map.

| Map member **offset** | 2976 | 3392/3424/3446/3460 |
|---|---|---|
| Outstanding confirmation token | `958` | `970` |
| Selected scene / node | `960` / `964` | `978` / `97C` |
| Alternate actor key | `968` | `980` |

**Checked:** 680 compares its RDX token with that member. Nonzero R8B takes
the cancellation path. The matching accepted branch performs a native
state check, calls 173, clears the selection and follows native UI cleanup.
This is a multi-purpose virtual callback, not a public `travel(id)` method.
Do not fabricate the token, mutate map fields, synthesize an event structure
or force its state check. The later R9-dependent branches make a guessed
three-argument callback especially unsafe.

**Checked:** 173 itself bounds the scene/node pair but does **not** call 681.
It also supports a nonzero R9D actor-key path with scene/node sentinels -1.
Other direct callers exist, so observing 173 alone does not prove that a
normal map click passed all UI restrictions. Both forms build native loading
state; neither is a demonstrated arbitrary XYZ request.

**Checked:** scene lookup bounds the ordinal against manager u32 `+8`, reads
the borrowed pointer array at manager `+58`, and materializes a missing row.
The primary manager RTTI's slot 2 is the publisher in the table: it stores
RCX directly into global 682 and returns on all five builds. This connects
the global to class identity 683, rather than relying on adjacent RTTI names;
`scene-provenance.json` records the witness. It grants no initialization API.
2976 consumes a pointer to the ordinal in RCX; later builds consume EDX.
This is a definition cache, not an authoritative unlocked-point list.
Calling it can load data. 682/683 plus 687/688 therefore do not suffice for
`game.travel.destinations()`.

**Checked:** 684 copies/composes a **0x28-byte** transform. Node-local data
starts at `+68` on 2976, `+58` later; the inline relative transform is
`+90` / `+80`. The identity path copies all 40 bytes. Arithmetic and consumers
identify scale float3 at output +0, quaternion float4 +C and position float3
+1C. The other path composes the inline transforms. This is not the packed
actor record of IDs 311/511: do not append sector fields or a 1000-unit origin
term to this layout. Metre scale, displayed-map projection and cache freshness
remain **inferred/unverified**, despite the checked float layout.

**Checked identity boundary:** 681 constructs one scope from
`WorldSystem -> +30 actor manager -> +50`, reusing 193/194. The native getter
calls actor virtual `+C0` with selectors 4/0x10 and records validity; it does
not merely test a non-null pointer. Its second scope follows manager `+58`
then pointee `+D8`, with its own validity and cleanup. The second actor's
"main player" role and equality with the controlled actor are **inferred**,
not established for possession or switching. The position predicate uses
that second scope, writes a u16 message selector, and failure can allocate,
localize and display UI text. 681 is not a side-effect-free unlock query and
does not repeat its caller's node bound. Both scopes are destroyed natively.
Neither guarded copies nor an AL override supplies those contracts.

**Not established:** the producer of the icon collection, per-save unlock
membership, the relationship between a definition name and its displayed
localized label, catalog completeness, synchronized row lifetime and an
ordinary-action adapter callable by a plugin. No name field, raw string
pointer or saved numeric ordinal is exposed as a destination ID.

## Native loading request and server path

| Site / value | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Native loading setup called by 173 | `A9A860` | `BA32B0` | `BA3AB0` | `BA3B70` | `BA4B00` |
| Typed builder 685 | `C04D20` | `D2FD30` | `D30530` | `D305F0` | `D31A30` |

| Site / value | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Builder call to existing sender 335 | `C04F16` | `D2FF26` | `D30726` | `D307E6` | `D31C26` |

| Site / value | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Receiver descriptor data | `6A7E240` | `6EAC540` | `6EAE540` | `6EB1540` | `6EB5540` |
| Receiver primary RTTI vtable | `5B21998` | `5ED9F08` | `5EDB9B8` | `5EDDCD8` | `5EE1E58` |
| Receiver 686 | `2A5F580` | `2CE1000` | `2CE2630` | `2CE3F80` | `2CE7AC0` |

**Checked, five builds:** 173 obtains native actor/transform data and calls
the loading setup in the table. That setup prepares loading state and calls
685 before destroying its temporaries/scopes. Builder 685 obtains a routing
byte through actor virtual `+168`, rejects FF, checks Framework `+112`, and
calls sender 335 with session **4**, outer flag **0**, selector **0x10**.
The packet ID is **8EB on 2976, C02 on the four later builds**. RTTI is
`pa::TrocTrReloadStageStartReq`, not a generic coordinate-teleport command.

**Checked argument boundary:** RCX is the routing object; EDX is homed;
R8/R9 and three entry stack slots carry native scalar/transform pointers.
Serialization reads three u32 scalar values, position, quaternion through
its native serializer, scale, and a final byte. Full scalar meanings and
valid construction combinations are **not established**. Calling 685 with
an invented position would bypass earlier loading, eligibility and ownership
work even if its bytes serialized successfully. It has no useful public
travel-success return. No new callable prototype is published.

**Checked descriptor data:** +8 session 4, +C packet 8EB/C02, +16 selector 10,
+18 minimum length 5, +1A maximum 7FC6, +1C mode 1, on every image. Static
constructor code installs the checked RTTI vtable; uninitialized file-image
vptr bytes are not used as a live instance witness. 686 consumes descriptor
RCX, result output RDX and execution context R8, validates parsing and enters
native session/server work. Full stage construction/commit semantics remain
unproven. Preserve the shared dispatcher's mode-1 allocation-failure fallback
to immediate execution described in [REQUEST_PIPELINE](REQUEST_PIPELINE.md).
Mode 1 alone does not establish a server-thread hop or permission to call from
FRAME. Sender acceptance, receiver return and playable completion are three
different observations; none substitutes for the next.

**Checked:** existing 318 consumes an opaque, build-dependent native teleport
descriptor. Its position/quaternion placement changes across these builds;
passing XYZ as its descriptor is invalid. The Bounty target below is a
separate map-teleport path. A direct 685 -> 686 -> 318 call chain, with complete
argument construction and ordinary controlled-player ownership, has **not**
been established by this work.

## What the supplied mods actually change

The ASIs were inspected as data; no mod code or installer was executed.
The latest supplied versions below are the studied artifacts, not a claim
that they support all five builds.

| Mod | Lab file / version | ASI bytes | SHA-256 |
|---|---|---:|---|
| 2650 Phase Mod - Local Teleportation | 9684 / 1.7 | 292352 | `c79d8800e7dabee34b26aa41be0497dcca765d65826bf0f38d698ae12cb3ec45` |
| 3235 Map Marker Teleport | 13617 / 1.1.0 | 181248 | `ca69b4d56795425e7e9de2ecae23a33308209d71d75fdee831d83c4195ffbe9d` |
| 3416 WayPoint Teleport | 14921 / 1.0.0 | 212480 | `bca78fcaa49900e1a155412714156af9869dc0302a5509961dce2d519c7848f9` |
| 3560 Bounty Teleportation | 17647 / 1.0.9 | 266504 | `723b24c4cd09ddce2cbe1a25f3b29571472e428cebfb9291fff7cea3bd95f18a` |

### WayPoint and Map Marker

**Checked ASI 3416:** action `4F20` uses cached actor/component marker data
(`+68 -> +168 -> +1E8`), applies its origin/height arithmetic, arms a timed
protection window and calls raw writer `41D0` at `52EA`. The writer stores
12 bytes at body `+90`, another 12 at **+1B0**, and zero at +1BC. These are
direct memory stores, not native map travel or sender 335. Its protection
signature reaches existing stat-entry delta 223 on 2976. A global damage
window is not a controlled-player travel ownership witness.

**Checked ASI 3235:** action `4690`, write helper `3E40`, call `49F6` write
12 bytes to `+90` and **+1A0**, with origin/fallback-height and timed protection
logic. The capture pattern starts `48 8B 06`, whereas 3416 uses `48 8B 07`.
3235's capture has **zero matches on each supplied image**; its 13-byte
coordinate-copy pattern has **five matches on each**. The latter copies
three floats and does not by itself identify a marker. Do not promote one
of those matches to a destination or working mod port.

| Site / value | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| 3416 capture, mov RAX,[RDI] | `36A9B9B` | `3975F7B` | `397758B` | `3978E8B` | `397C9BB` |
| Containing native motion update | `36A9770` | `3975A50` | `3977060` | `3978960` | `397C490` |
| Shared origin-vector subtraction | `36AA032` | `3976405` | `3977A15` | `3979315` | `397CE45` |
| Referenced vector data | `6D56500` | `7198E20` | `719ACB0` | `719DCA0` | `71A1F00` |

**Checked native context, five builds:** the motion update has a controller
in RBX and reaches its body through +2C0 (existing 630). At the capture site,
RDI points to that body pointer and the next instruction writes XMM1 to
body +1B0. XMM1 was computed as a scaled step vector; +1B0 must not be renamed
"previous position" to justify the mod's XYZ overwrite. The same native
body later adds/subtracts the global vector above around body +90. Its
world-origin interpretation is **inferred** from these consumers. The
capture has no checked comparison to actor-manager controlled identity and
no proof of a main/FRAME thread. The short 2976 protection pattern has no
match on the four later images; 223's existing checked native entries remain
the semantic reuse anchors, not evidence of mod compatibility.

### Phase Mod

**Checked ASI 2650:** installer `3815..3EF3` scans for an eight-byte capture
and seven-byte second hook, with historical hardcoded RVA fallbacks and
existing-hook handling. Capture bytes at ASI `30490` are
`C5 F8 11 88 B0 01 00 00`; second-hook bytes at `30498` are
`0F 11 99 90 00 00 00`. The capture is the instruction immediately after
3416's site in the table. The second pattern matches **five sites per image**:

| Build | Second-pattern matches, RVAs in scan order |
|---|---|
| 2976 | `422291B`, `4222D80`, `42237CE`, `4308454`, `151CAABB` |
| 3392 | `4518E4B`, `45192B0`, `4519CFE`, `45FE984`, `1261DA31` |
| 3424 | `451A80B`, `451AC70`, `451B6BE`, `4600344`, `129CDEEB` |
| 3446 | `451C10B`, `451C570`, `451CFBE`, `4601C44`, `1279A8CB` |
| 3460 | `451FC3B`, `45200A0`, `4520AEE`, `4605774`, `122816A0` |


**Checked:** the first second-pattern match belongs to vector/basis
normalization code, not an established physics-body position write. Selecting
the first match is not semantic identification of the intended hook. The old
fallback RVAs therefore cannot be carried to these images as a safe mapping.
No ID is allocated for this ambiguous second hook.

**Checked ASI writes:** helper `7140` stores three floats at `+90/+94/+98`
and `+1A0/+1A4/+1A8`. Helper `7070` follows cached `+68 -> +40 -> +E8`, clears
a byte at +1C and retains its address; `7050` later writes 1 back. It does
not save/restore an arbitrary prior byte value. The supplied mod also builds
two caves and hooks Windows QPC imports for its slow-motion feature. Those
mechanisms, cached-address cleanup and raw coordinate changes do not fit a
single native typed-policy site. Direction, collision and actor identity
assumptions are not established by the UI labels or captured pointer alone.

**Artifact limit:** Phase's supplied ASI has a truncated metadata tail. Its
`.text` and `.rdata` bytes are complete and were inspected; only missing
`.pdata`/`_RDATA`/`.reloc` tail bytes were zero-padded in the offline mapper's
memory to permit reading those complete sections. No claim relies on padded
unwind data, and the file was not repaired, loaded or changed. The tables
record pattern matches, not a functional Phase port.

### Bounty Teleportation

**Checked ASI 3560:** its 2976 table at `27600` describes four release-path
patches and four detour targets. The installer applies `74 22 -> EB 22` in
server/client control, `74 20 -> EB 20` in a state transition, and
`85 FF -> EB 44` in a catch watchdog. The first three skip catch-update calls
with native reason byte 9; the watchdog skips a larger decision block.
The hook targets are catch update, holder predicate, server map teleport and
catch tick. This is not one "allow bounty travel" boolean.

| Site / value | 2976 | 3392 | 3424 | 3446 | 3460 |
|---|---|---|---|---|---|
| Server control release branch | `2329184` | `250FDD4` | `2511064` | `2512214` | `2515994` |
| Client control release branch | `9857044` | `967143F` | `97BF134` | `9536C44` | `94CE5A4` |
| Client public entry/thunk | `860FF0` | `9441D0` | `944A00` | `944A30` | `945570` |
| State transition release branch | `156F1CD` | `178393D` | `1784A6D` | `178561D` | `178872D` |
| Watchdog test patched on 2976 | `20AE628` | `22668D8` | `2267B18` | `2268CC8` | `226C088` |
| Catch-update target | `20AD400` | `22656B0` | `22668F0` | `2267AA0` | `226AE60` |
| Holder predicate native body | `DD9D1E0` | `C91E0F0` | `C9F4A10` | `21388B0` | `213BC80` |
| Server map-teleport body | `2BC96C0` | `2E60CA0` | `2E624A0` | `2E63DF0` | `2E67940` |
| Catch-tick body | `20AE5A0` | `2266850` | `2267A90` | `2268C40` | `226C000` |

**Checked, five builds:** server/client control RTTI selects slot 64 on 2976
and slot **63** later. The client public entry jumps into the protected body;
branch addresses above are in that body, not the thunk. 3392 adds an encoded
constant sequence before the release predicate, so a fixed old branch offset
would be wrong. Each listed release call was checked to target the matching
catch-update body, with reason 9; the watchdog has its own reason-1 path.
The holder predicate walks records and tests additional state; the server
map-teleport body obtains owner +8 and full key +60 and uses native scopes.
Those layout edges do not prove correspondence to the controlled client.

**Checked mod boundary:** the supplied ASI gates support to its older build
table (including 2976); this table relocates native equivalents, not its
patch implementation to later builds. Its learned actor-pair keys, early
arming window and compensating release attempt are mod heuristics. Neither
the hardcoded fallback actor key nor a pointer seen during teleport proves
local controlled ownership across Kliff/Damiane/Oongka, possession or reload.
Keep native carry release, holder removal, despawn and cleanup intact.
No suppression policy is authorized by these addresses.

## Calling thread, ownership and persistence verdict

| Path | Checked static context on all five builds | Runtime thread / ownership result |
|---|---|---|
| Icon selection -> 681 -> native confirmation -> 680 -> 173 | Native world-map virtual handlers, validity scopes and token lifecycle | OS thread, FRAME relation and lock/reentrancy phase **unproven**; controlled/second-scope equality **unproven** |
| Loading setup -> 685 -> 335 -> descriptor/686 | Native temporaries, routing selectors, mode 1 and server context | Sender acceptance is not completion; dispatcher fallback prevents inferring a guaranteed thread hop |
| Motion capture / integration | Controller/body path and native vector reads/writes | May observe other actors; no controlled-owner test or callable FRAME phase established |
| Bounty release/catch/map path | Server owner/key, native scopes and several cleanup routes | Client/server key correspondence, worker affinity and safe carry lifetime **unproven** |

**Checked ASI structure / inferred runtime consequence:** hotkey polling,
retained-pointer writes are plugin activity, while caves
execute in whichever native callers reach them. No observed thread IDs or
lock traces were collected. A Windows worker or an apparently same-thread
call is not proof that the native action is legal at a BSX FRAME boundary.

**Inferred risk requiring live proof:** a raw position write can disagree
with velocity, collision, transform sync, streaming, carried actors and save
state. Resetting a hook cannot undo a completed displacement or restore an
unloaded body. Suppressing a carry-release branch can retain obsolete keys
or ownership after map travel. No examined mod provides a transactional
rollback/save contract. This research does not change or characterize the
game's save files; existing save/load and WORLD_READY requirements remain.

## Exact boundary for a later implementation

The following is an **inferred design**, conditional on the missing native
contracts and live checks. It defines refusals now; it is not an implemented
API, newly approved manifest capability or configuration key.

1. **Read `game.travel.destinations()`:** return copied unlocked native map
   destinations only. A later provider must witness the authoritative
   per-save/native unlocked icon collection while its existing ownership is
   valid, resolve its actual localized names and compose the native node
   position. Never iterate all scene definitions and label them unlocked,
   call the side-effecting 681 as a filter, or trigger cache materialization.
   Reject unknown icon kinds rather than map arbitrary actor keys to points.
   Copy bounded POD/string data within the proven native read phase; release
   all native ownership before publishing the copied snapshot on FRAME.
   Existing guarded-copy, finite-value, checked-arithmetic, exact-build and
   declaration rules still apply. Double reads detect change but grant no
   lifetime or bounded lock acquisition. If that native publication phase
   cannot be established, this read remains unavailable.
2. **Output contract:** each later result contains an opaque session token
   `id`, copied native localized `name`, and copied `{x,y,z}` position in the
   checked native world coordinate convention. Bind the token internally to
   the complete native selection identity, controlled full key and world/
   save/catalog generation. Do not expose addresses or promise persistent
   scene/node IDs, metre units, names guessed from filenames, or coordinates
   valid across generations. Bound entries and name lengths explicitly in
   that implementation; refuse truncation that would make identity ambiguous.
3. **Request `game.request.fast_travel(id)`:** an approved Changes-tier,
   typed client action through the game's own map/UI action and builder is
   the candidate category, analogous in approval/queue semantics to equip.
   It is **not** a typed policy and is not permission to invoke 685 directly.
   Require a fresh token, declared IDs, exact build, current controlled actor
   and native UI ownership, a proven action adapter and its proven calling
   phase. Keep native unlock/range/state/quest/combat checks and ordinary
   confirmation. Do not fabricate a modal token or synthesize an unknown
   callback ABI. If the map cannot naturally accept this action, refuse it.
4. **Single intervention:** after the missing adapter is verified, enqueue
   one selected destination identity for one ordinary native action; adjust
   no eligibility return, field, transform, packet or cleanup branch.
   Observe that action's 685/335 pair with a bounded token-scoped sender
   correlation. Match actor, packet ID, session and native generation;
   zero/multiple sends or a native fault are uncertain, never retried.
   Report only `requested` on witnessed queue acceptance. Preserve native
   failure results and original calls exactly. Completion needs a separate
   correlated travel/lifecycle trace, not SAVE_LOADED or a sender success.
5. **Cancellation/cleanup:** invalidate copied catalog tokens and queued
   work on map ownership change, load/new world, character switch, script
   stop/reload/error and plugin teardown. Native scopes, allocators, modal
   destruction, streaming/input/camera state, server dispatch and carry
   cleanup remain native. Never restore cached map/body pointers or replay
   an uncertain send after cancellation. An already accepted native action
   cannot be cancelled by resetting a Lua token; do not promise rollback.
6. **Save consequences:** no host writes to unlock flags, destination rows,
   CoSave or native save APIs. Rebuild tokens from a fresh authoritative
   catalog after loading and confirmed lifecycle readiness. Whether ordinary
   travel persists a point/unlock or resumes correctly is a live acceptance
   check; neither 173's return nor the new IDs prove it.

There is **no checked single site** where a safe scalar change enables this
feature. The existing typed-policy framework requires a typed native hook,
default-off named gate, one owner, atomic scalar publication, native fallback
and teardown reset. Pointer caches, coordinates, dialogs and multi-site catch
patches cannot be smuggled through that framework. Arbitrary-coordinate
teleport remains excluded until a native request with complete construction,
identity, calling phase and cleanup is independently proven safe.

## Required live acceptance and remaining evidence

All items below require a separately authorized run; none was performed here.

- Observe ordinary map open, locked/unlocked icon selection, cancellation
  and accepted travel with bounded scalar details at the checked sites.
  Establish the collection producer, stable names, position conversion and
  native reference/lock phase; include unloaded definitions and map closure.
- Correlate current controlled full key, the second scope, map owner and
  server actor for Kliff/Damiane/Oongka, switch/possession, title/load and
  teardown. Reject mismatches; never substitute a remembered actor key.
- Record native thread IDs, caller/frame ordering, lock ownership and
  reentrancy for selection, 681, 680, 173, setup, 685, 335 and 686. Check
  native rejection, allocation failure and dispatcher fallback separately.
- Preserve native restrictions in combat, quest/instance state, unavailable
  points and invalid positions. Trace one ordinary action to its native
  confirmation, one expected request and the later input/camera/streaming
  readiness, including failure after acceptance. Never force success.
- Save/load, new game, death/respawn, travel during loading and script/plugin
  reload must invalidate tokens; old or duplicate tokens cause zero sends.
  Check accepted-action teardown without double cleanup or automatic retry.
- Leave carried bounties, mounts, other actors, collision and natural release
  behavior unchanged. Test ordinary native travel as the baseline; the raw
  coordinate mods and catch patches are not acceptance oracles.

Offline signature/DB/docs/Python checks validate this research artifact.
They do not establish runtime thread safety, playable travel or save safety.
