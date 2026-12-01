# Trinity equipment and friendship pattern review

This is an offline review of the supplied Trinity source against seven images:
1.0.0.2976, 3392, 3424, 3446, 3460, 3462 and 3479. No game or mod was run.
The old equipment-batch, dye and friendship patterns match none of these
images. They are kept as extra signatures on the IDs below (see
[Old literals kept as signatures](#old-literals-kept-as-signatures)) so that
mod scans recognise them; they resolve nothing on a supported build. The following
identifications use the source's stated operation and calling context together
with native instructions, not an exact old-pattern match.

- The four-argument equipment-batch operation corresponds to
  `Appearance::ApplyEquipmentBatch` (179). On 2976 and 3479, the entry saves
  R8 and RDX after the stack probe, saves RCX and loads its owner at +8; the
  native new-entry traversal uses 0xF0-byte entries. That argument list is
  distinct from the component's equipped-slot table, whose entries have 0xD0
  stride in ID 823. The old pattern specifies different saved registers, and
  Trinity's old 0xC8 table stride must not be reused. On 3479, 179 calls
  `Appearance::BuildEquipmentParts` (1053) at `0xA82EF4`; 1053 has the
  five-argument list-processing shape described for the mod's downstream
  batch helper. That does not independently prove the old helper's complete
  effect-diff interpretation.
- The dye acknowledgement applier corresponds to
  `ItemDye::ApplyDyeListByEquipSlot` (821). On 3479 it consumes RCX, RDX and
  R8 as component, result and payload; it iterates ten 0xC4-byte blocks and
  calls `TrItemValue::UpsertDye` (160) at `0xA9382D`. ID 160's native body
  compares the record's channel byte at +6, overwrites a 16-byte record or
  appends while the count is below 12. Calling the applier without a genuine
  acknowledgement remains unverified.
- The old NPC and pet writers have 2976 counterparts 170 and 171, and the
  later native writers are 752 and 753. The 2976 bodies read the record's
  character word at +4 and use maps at component +0x18 and +0x38. On 3479,
  752 reads that word at +0x64; 753 takes the separate pet key in DX and the
  record in R8. Both later records are 0x78 bytes. Trinity's old two-argument
  hooks and +0x20 trust-field interpretation cannot be carried over to those
  new contracts.

## The ambiguous effect-refresh pattern

The complete literal in Trinity's equipment code matches two function entries
on every supplied image. Its scanner returns the first match in readable
address order, not a unique match; the readable-page state of a running game was
not checked. The first entry is ID 1336, and the second is ID 1337. Both have
their own distinct signatures. Neither is an equipment-effect refresh. ID
1338 identifies an equipment-component method consistent with the intended
operation; its signature is the RTTI vtable slot rather than the old literal.

| Build | Mission-row collector 1336 | Skill-row submitter 1337 |
|---|---:|---:|
| 2976 | `0x659570` | `0xA195A0` |
| 3392 | `0x725320` | `0xB1EE70` |
| 3424 | `0x725A60` | `0xB1F670` |
| 3446 | `0x725A50` | `0xB1F730` |
| 3460 | `0x7263F0` | `0xB20140` |
| 3462 | `0x7263F0` | `0xB20140` |
| 3479 | `0x7263F0` | `0xB20110` |

On 3479, the first entry copies actor-component keys and appends 16-bit values
to the native vector in RDX. Its caller at `0x124554F` iterates those values and
looks them up through the `MissionInfo` loader at `0x4DB1D0`. The corresponding
2976 caller at `0x1098A5F` uses the `MissionInfo` loader at `0x430280`. An
`int*` is not that vector.

The second entry iterates a vector of 16-bit Skill rows, looks each up, passes
the resulting 32-bit keys to a native packet builder and clears the input
vector. The 3479 lookup at `0x3DDAE0` loads the `Skill` definition table; the
builder at `0xD43210` calls ID 335 after native routing and framework checks.
The 2976 counterpart uses the `Skill` lookup at `0x3880A0` and passes the keys
to `0xC13980`. This is not evidence of successful skill application or a safe
standalone request.

## Equipment-component refresh counterpart

ID 1338 is slot 22 (`+0xB0`) of the unique primary RTTI vtable for
`pa::ClientEquipSlotActorComponent` on all seven images. The slot contains an
entry jump, and the ID names that entry, not the jump's destination or the
protector bytes after the jump. The method receives the component in RCX and
writable status in RDX. Its checked body retains both, reads the owner at
component+8, walks equipped slots twice and returns RDX after writing zero.

| Build | Slot-22 entry | Jump target | Per-item helper body shared with ID 179 |
|---|---:|---:|---:|
| 2976 | `0x97FB50` | `0x9B6D390` | `0x9B61530` |
| 3392 | `0xA80730` | `0x98E7820` | `0x98C28F0` |
| 3424 | `0xA80F30` | `0x9A5AC20` | `0x9A4D490` |
| 3446 | `0xA80FF0` | `0x97CB830` | `0x97BB810` |
| 3460 | `0xA81B40` | `0x97C4EA0` | `0x97B68E0` |
| 3462 | `0xA81B40` | `0x98038F0` | `0x97F28C0` |
| 3479 | `0xA81B10` | `0x98BCA50` | `0x98B25D0` |

The first loop searches the component's table, at +0x90 on 2976 or +0xA0
later, for 0xD0-byte records with the current u16 slot tag at +0xC8. It checks
the row at +8 and positive amount at +0x10 before calling the shared per-item
helper. On 3479, these witnesses are `0x98BCAF0`–`0x98BCB4A`; the batch
operation calls the same helper through the `0xA7DE00` entry jump at
`0xA83106`. The second loop and an owner-dependent final branch call additional
native helpers. These observations support the correspondence to the operation
Trinity describes; the source-era binary is still needed to verify the exact
old-pattern-to-body identity. A zero status is not proof of an applied effect,
and the full effect/removal behavior, calling thread and standalone-call safety
remain untested. Do not use either unrelated pattern match as this method.

## Old literals kept as signatures

These old patterns are stored as extra signatures, each with a `source` line
that names the mod and says it matches none of 1.0.0.2976-1.0.0.3479. A tool
that compares a mod's patterns with CDAL's signatures, such as the port scan,
now names the ID. None of them resolves anything on a supported build, and each
was checked to match zero times on all seven images.

| Mod and line | ID |
|---|---|
| Trinity `offsets.h:135` `kSig_StatCommit` | 1001 |
| Trinity `offsets.h:212`, `:215`, `:218` and `:223` `kCharMgrAnchors` | 175 |
| Trinity `offsets.h:369` `kSig_LocoStepper` | 216 (inferred: same pushes and argument use, with a frame 0x10 bytes smaller on the supplied builds) |
| Trinity `offsets.h:383` `kSig_TravelToNode` | 173 |
| Trinity `offsets.h:460` `kSig_TableResolverPrologue` | 1224, and 1225 for its global |
| Trinity `offsets.h:530` `kSig_InvSetExpandSlots` | 169 |
| Trinity `offsets.h:595` `kSig_InvCommit` | 1137 |
| Trinity `offsets.h:615` `kSig_InvCoreGlobal` | 1 |
| Trinity `offsets.h:773` `kSig_TrItemValueCtor` | 145 |
| Trinity `offsets.h:783` `kSig_InvCommitPlacement` | 260 |
| Trinity `offsets.h:789` `kSig_InvFreePlacements` | 1327 |
| Trinity `offsets.h:1052` `kSig_LocStringGet` | 159, and 1326 for its global |
| Trinity `offsets.h:1084` `kSig_GameSpeed` | 1255 |
| Trinity `offsets.h:1150` `kSig_FieldTimeTick` | 158 |
| Trinity `offsets.h:1292` `kSig_EquipBatch` | 179 |
| Trinity `offsets.h:1303` `kSig_DyeApplyBatch` | 821 |
| Trinity `offsets.h:1313` `kSig_DyeUpsert` | 160 |
| Trinity `offsets.h:1461` `kSig_FriendlySetNpc` | 170 (2976 contract; 752 is the later writer) |
| Trinity `offsets.h:1464` `kSig_FriendlySetPet` | 171 (2976 contract; 753 is the later writer) |
| Player Status Modifier `scanner.cpp:545` and `:550` | 18 |
| Player Status Modifier `scanner.cpp:573` and `:578` | 20 |

Player Status Modifier's other durability, mount and spirit patterns were
already stored (IDs 8, 16 and 19); their source lines now say which builds they
match: 292, 517 and 522 match none, and 624 and 629 match 1.0.0.2976 only.
The stat-access patterns at 650 and 651 are current signatures of ID 11.

Not stored, on purpose:

- `kSig_TrItemValueDtor` (`offsets.h:794`) matches the destructor body behind
  the entry jump that `UsableItem::Destroy` (122) names, not 122's own address.
- `kSig_MovR8Rip` (`offsets.h:896`) is a generic seven-byte instruction with
  thousands of matches; the inventory table is ID 110.
- `kSig_TodEngineGlobal` (`offsets.h:1184`) matches an inline lock object on
  current builds, not the engine pointer (ID 178).
- The effect-refresh literal (`offsets.h:1386`) matches IDs 1336 and 1337;
  ID 1338 is the intended method.
- `offsets.h:495` stays unresolved between ID 168 and a neighbouring count
  routine.