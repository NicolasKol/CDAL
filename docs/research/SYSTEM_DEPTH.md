# Deeper system map (IDs 1932-2041)

These 110 IDs map game systems below the level most mods touch: how actors are created, registered and cleaned up, how their components are installed, AI target and navigation tasks, quest rows and quest gauges, item transfers and camp donations, skill and knowledge changes, resource loading workers and package file caches, frame events, audio objects, audio bank unloading and the work scheduler.

They come from two offline reviews of build 1.0.0.3479 (a deeper system review and a follow-up of what it left unresolved), which pinned each address on 3479 only. To make them IDs that survive game updates, each address was signed with `cdal pack sign` on 3479, found again with `cdal pack resolve` on the other eight builds, and checked once more with CDAL's own resolver:

| Build | IDs with a value |
|---|---|
| 1.0.0.2976 | 76 |
| 1.0.0.3392, 1.0.0.3424 | 107 |
| 1.0.0.3446 | 108 |
| 1.0.0.3460, 1.0.0.3462 | 109 |
| 1.0.0.3479 | 110 |
| 1.0.0.3527, 1.0.0.3576 | 108 |

On every build, each function found has a `.pdata` range within 25% of its 3479 size. A few entries are jump thunks with no range of their own. No value equals an existing ID's address. One candidate, the quest gauge manager's instance slot, was left out: it is the same address as ID 1894 `QuestGaugeInfo::sInstance`, and on 2976 its pattern matched a different global.

## How to read them

- Each description is the review's own finding. The addresses it mentions are 3479 RVAs, and the description says which builds the ID has a value on.
- Every ID is **address-only**. None has a `prototype` or is in `checked_ids`, and none was used in game. An ID tells you where the code is. It does not tell you the arguments, who owns an object, which thread runs the code or whether calling it is safe.
- `Slot2`, `Slot9` and similar names are vtable slots, not method names the game uses. Where the class changed, the slot can hold another function. Four slot IDs read a function whose code differs from 3479's on the other builds (`Actor::InitializeComponentSlots`, `ResourceLoader::Slot2`, `ServerTargetActorComponent::SendCurrentTargetChangedAck`, `TrocTrPushKnowledgeOnceTimer::Dispatch`), and on 2976 also `ClientActorManager::PopulateActorComponents`, `QuestInfoManager::LoadIndex` and `QuestInfoManager::FormatRowText`. Their sizes match, so the slot is most likely unchanged, but check the function before you hook it on those builds.
- These IDs are research anchors for future BSX events and Lua reads. They do not lift any refusal in the Lua host: actor enumeration, stat changes, storage, theft and sleep policies stay unavailable.

## What was left out

- One offset, `ClientDetectActorComponent::FindDetectTask` (+0x1D0 on 3479), needs a signature of its own first.
- Two functions, `QuestInfoRow::Decode` and `PackageFileWrapperCache::CleanupAtExit`, had no unique pattern on 3479.
- The reviews' proposed contract extensions to existing IDs, and the interpretations they rejected, are not part of CDAL: none of them changes an existing ID's description. Each still needs its runtime check before it does.
