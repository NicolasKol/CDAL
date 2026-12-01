# Inventory definitions, bucket writes and dye: IDs 813-823

These IDs cover inventory, item and dye code that Kaehotic Creations mods use. A static review of mods' byte patterns proposed the sites and names; each identity below was then checked by hand in the disassembly, and every signature was written from the game images. **Nothing here was run in game, and no ID in this guide has an in-game validation.** None of these IDs is a Lua API.

What was dropped from the candidate list, and why:

- 0x230C870 is already ID 732 (`OwnedMercenaryMap::FindByMercenaryNo`).
- A key/flag queue (0x54E310) and an actor stack-policy byte helper (0xCC88A70) could not be named with confidence.
- 0xCC8DE10 is the protector body behind `Inventory::RemoveAtSlot` (ID 261), which already points at the stable entry.
- A placement-vector cleanup (0x8989EA0) lives in mutated protector code. Its bytes differ on every build, which is why a signature matched only on 3462; that is not evidence of new code.

## Builds and values

Images: `dumps\2976.cddump`, `dumps\1.0.0.3392.cddump`, and the 3424/3446/3460/3462 exes in `dumps\`. Values are unique signature results; "none" means no stored value, not necessarily that the function is absent.

| ID | Name | Kind | 2976 | 3392 | 3424 | 3446 | 3460 | 3462 |
|---:|---|---|---|---|---|---|---|---|
| 813 | `BinaryReader::ReadString` | function | 0x141F4C0 | 0x15FC6F0 | 0x15FD820 | 0x15FE3D0 | 0x16014E0 | 0x16014E0 |
| 814 | `InventoryInfo::ReadDefinition` | function | 0x1508740 | 0x170C5F0 | 0x170D720 | 0x170E2D0 | 0x17113E0 | 0x17113E0 |
| 815 | `InventoryInfo::AcceptsItem` | function | 0xCF41370 | 0xBD1A7D0 | 0xBE434C0 | 0xBCC2740 | 0xBB89CD0 | 0xBB9F470 |
| 816 | `InventoryBucket::WriteOrMergeItem` | function | 0xF48C770 | 0xDA76620 | 0xDBE9AD0 | 0xD937AA0 | 0xD8C81B0 | 0xD941AE0 |
| 817 | `pa::ServerInventoryActorComponent::vftable` | vtable | 0x5B2B760 | 0x5EE3830 | 0x5EE5848 | 0x5EE7948 | 0x5EEBB40 | 0x5EECA98 |
| 818 | `ServerInventoryActorComponent::Slot13` | function | 0x2B3E460 | 0x2DCB2C0 | 0x2DCC8F0 | 0x2DCE240 | 0x2DD1D90 | 0x2DD20C0 |
| 819 | `PartPrefabDyeSlotInfo::ReadDefinition` | function | 0x1512220 | 0x1719F00 | 0x171B030 | 0x171BBE0 | 0x171ECF0 | 0x171ECF0 |
| 820 | `PartPrefabDyeSlotInfo::ReadSubMeshList` | function | 0x152FA00 | 0x1738570 | 0x17396A0 | 0x173A250 | 0x173D360 | 0x173D360 |
| 821 | `ItemDye::ApplyDyeListByEquipSlot` | function | 0x9911F0 | 0xA921B0 | 0xA929B0 | 0xA92A70 | 0xA935C0 | 0xA935C0 |
| 822 | `Appearance::SetVisualEquipItem` | function | 0x995B80 | 0xA96A80 | 0xA97280 | 0xA97340 | 0xA97E90 | 0xA97E90 |
| 823 | `Equipment::FindItemRowBySlotTag` | function | 0x20C31C0 | 0x227D030 | 0x227E270 | 0x227F420 | 0x22827E0 | 0x22827E0 |

On 2976, the reader at `0x1508740` references the InventoryInfo `_defaultSlotCount` and `_maxSlotCount` diagnostics and stores the key at output+0 instead of +8. The dye reader at `0x1512220` references its `_subMeshList` and `_meshFileName` diagnostics, uses output+0x18/+0x28 instead of +0x10/+0x20, and calls the 0x38-byte submesh-list reader at `0x152FA00`. ID 816 calls through thunk `0x1AAFD70` to the matching inventory acceptance body at `0xCF41370`; the older row's key and skip flag are +0 and +0x9C, versus +8 and +0x0C later. The added 2976 alternatives and retained later signatures resolve these four entries without disagreement on all seven supplied images. The [gap-review table](BUILD_EVIDENCE.md#older-build-gap-review) includes 3479, the guarded recipes and their limits. Do not reuse later layouts on 2976.

## Definition readers (813, 814, 819, 820)

The game reads its definition tables from binary data through a reader object whose `Read(buffer, size)` vtable slot is +0x08 on 2976 and +0x28 on later builds; it returns AL. When a field fails to read, it logs a Korean message naming the field ("failed to read _x of Class"). Those messages, referenced from each reader, give the class and field names used here.

1. **BinaryReader::ReadString (813)**: RCX = reader, RDX = destination string slot. It reads a u32 length, then that many bytes, and stores a new reference-counted string object in [RDX]. AL = 0 when a read fails. On 2976 it uses a native allocation; later versions use a stack buffer for lengths below 0x800. A shared caller identifies the reader uniquely on all seven supplied builds, including 3479. It has more than 400 call sites: definition readers, the `.paloc` string tables and the game-version map.
2. **InventoryInfo::ReadDefinition (814)**: RCX = reader, RDX = the InventoryInfo row being filled. The messages name `_defaultSlotCount` and `_maxSlotCount`; the u16 `_key` lands at row+0 on 2976, or +0x08 later. Mods patch its field stores to change slot counts as rows load.
3. **PartPrefabDyeSlotInfo::ReadDefinition (819)** reads a dye slot of a part prefab: `_stringKey`, `_key`, `_subMeshList` (into +0x18 on 2976 or +0x10 later, through 820) and `_meshFileName` (a string into +0x28 on 2976 or +0x20 later, through 813).
4. **PartPrefabDyeSlotInfo::ReadSubMeshList (820)** reads a u32 count and that many 0x38-byte sub-mesh records into the vector at RDX. Its signature goes through 819's call, guarded by an `expect`.

## Bucket writes (815, 816)

1. **InventoryBucket::WriteOrMergeItem (816)** places one 0xC8-byte item value into a slot of a bucket:
   - RCX = bucket: item values at +0x00, u16 slot capacity at +0x08, u16 InventoryInfo index at +0x10, u16 used count at +0x12.
   - RDX = int32 status, returned in RAX.
   - R8 = item value: row at +0x08, amount at +0x10.
   - R9W = signed 16-bit slot.
   - Entry RSP+0x28 = an actor-dependent byte.

   It grows the bucket when the slot is past its capacity, then asks 815 whether the bucket's inventory accepts the item, and refuses (a status code) when not. It then merges into an occupied slot (adding the amount, with the value at +0x18 averaged by amount) or copies into an empty one, and updates the used count. `Inventory::ApplyPlannedItem` (ID 260) calls it through a 5-byte stub. The body sits in the protector's `.text` region, so its first signature follows that call and the stub's jump. **Call ID 260, not this**: ownership, thread and rollback are not established for a direct call.
2. **InventoryInfo::AcceptsItem (815)**: RCX = InventoryInfo row, RDX = pointer to the item's u16 row; AL = 1 to accept. The checks run in order: unless the row's skip byte is set, the item's own inventory key (ItemInfo +0x428 on 2976 or +0x240 later) or its alternative key (+0x270 / +0x1B0) must equal the row's key; a match in the excluded list then rejects the item; and it accepts when the allowed list is empty or has a matching element (category byte ItemInfo +0xA3 / +0x37, or an additional item/type test). Patching it to accept everything is a policy override, not a native API.

For either prototype, first check the running build against the catalog's `checked_builds`, then read the [seven-build calling-shape review](PROTOTYPE_REVIEW.md). The new metadata does not establish ownership, thread safety or rollback and does not change the direct-call restrictions above.

## Server inventory component (817, 818)

`pa::ServerInventoryActorComponent` is found by RTTI on all six builds (817). Slot 13 (818) plans and applies item placements with `Inventory::InsertIntoHolder` (ID 146) and `Inventory::ApplyPlannedItem` (ID 260) under actor read scopes, and has the same callees on 2976. It keeps a slot name because the phase it serves (initial fill, migration or another reconciliation) is not established. Its first signature reads the vtable slot through RTTI (`ptr 0x68`).

## Dye and visual equipment (821, 822, 823)

1. **Equipment::FindItemRowBySlotTag (823)** writes to [RDX] the item row equipped in a slot, or 0xFFFF; RAX = RDX.
   - RCX = a component whose equipped-item list is at **+0xA0 on the DLC builds and +0x90 on 2976**. Its records are 0xD0 bytes: an item value followed by a u16 slot tag at +0xC8.
   - R8W = slot tag. R9B = extra checks (not established).

   The signature wildcards the list offset. It has 51 call sites, including IDs 601 and 147.
2. **ItemDye::ApplyDyeListByEquipSlot (821)** is the body that slot 2 of `pa::TrocTrDyeItemListByEquipSlotAck` calls. For each slot in the server's acknowledgement it finds the equipped item in that list and writes the dye records with `TrItemValue::UpsertDye` (ID 160). RCX = component, RDX = status (returned), R8 = the acknowledgement. Calling it without a real acknowledgement is not established as safe.
3. **Appearance::SetVisualEquipItem (822)** sets the visual item shown in an equipment slot. Its callers are `pa::ClientFrameEventSetVisualEquipItem` slot 1 and `pa::TrocTrAddVisualEquipItemAck` slot 2. RCX = component, RDX = descriptor whose first u16 is the item row (0xFFFF = none), R8 = forwarded to `Appearance::VisualEquipChange` (ID 138).

## Reproducing

Copy `db/` to a scratch folder, then run `python -m cdal_tools --db <copy> resolve <image> --build <build>` with `PYTHONPATH=python`. Compare the results with the table and check each alternative as described in the [gap review](BUILD_EVIDENCE.md#older-build-gap-review). Resolve clears checked-ID approvals in the copy; carry back only independently checked missing values.
