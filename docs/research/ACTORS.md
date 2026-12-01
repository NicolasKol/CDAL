# Offline actor mapping

The d6-scope follow-up (`bsx/lua/READS_CONTRACT.md`) rechecks five-build native scopes and lock paths: acquisition can block after its initial spin loop, release can invoke destruction, and FRAME identity does not establish a bounded snapshot phase. The Lua queries therefore retain explicit refusals; `where_am_i` measures only those refusal paths. No native actor provider or new ID is added.

IDs 300-319 were checked by signature resolution and disassembly on game builds 1.0.0.2976, 3392, 3424, 3446 and 3460. Their stored status is `resolved`; none of this mapping has an in-game verdict. These are address and layout contracts, not callable BSX or Lua helpers.

| IDs | Names | What they establish |
|---|---|---|
| 300-303 | `ClientActorManager::ActorRegistry`, `ClientActorRegistry::Actors`, `ActorCount`, `ClientActorManager::ActorListRead` | Manager+8 registry, registry+0x48 pointer array, +0x50 uint32 count, native traversal with manager read lock held |
| 304-306 | `ClientActorManager::FindActorScope`, `ClientActorScope::Release`, `Actor::Key` | Reference-owning lookup by full transient uint32 key; 0x20-byte scope and required cleanup |
| 307-308 | `pa::ClientNormalInGameActor::vftable`, `pa::ServerNormalInGameActor::vftable` | Exact RTTI class identity; neither class alone means hostile, mount or NPC |
| 309-311 | `ActorComponents::TransformSync`, `CommonTransformSyncActorComponent::GetPackedPosition`, `TransformSnapshot` | Component pointer, relative-aware packed position, full 0x78-byte transform snapshot |
| 312-313 | `PhysicsBody::Position`, `LinearVelocity` | Body-relative vectors, distinct from actor fields; physics phase and units need live checks |
| 314-317 | `CommonStatusActorComponent::BaseFaction`, `FactionOverrides`, `FactionOverrideCount`, `DeadFlag` | Faction fields and one death flag; no complete hostility or alive predicate |
| 318 | `ServerTransformSyncActorComponent::TeleportWithDescriptor` | Native six-argument server teleport core; descriptor construction and execution context remain incomplete |
| 319 | `ReadLockScope::Acquire` | Native read-lock acquisition with the matching virtual release contract |

For a future native actor query:

1. Require every ID the query uses. Reach the client manager through `WorldSystem::sInstance` and `WorldSystem::ActorManager`; ID 194 alone only reaches the controlled actor.
2. Use a CDAL mid-hook at `ActorListRead` to copy a bounded batch of keys into preallocated host storage. RDI is the manager and its read lock is held there. Do not invoke Lua, reenter the manager, modify the array or retain actor pointers from this hook. The array covers registered client actors; unloaded and server-only actors are not established by this mapping.
3. After leaving that hook, reacquire each actor with `FindActorScope(manager, scope, key)`. Allocate 0x20 bytes aligned to 8. Require both scope+8 actor and scope+0x10 validity. Always release the constructed scope, including failed lookups; never bit-copy it or keep it over a world transition.
4. A reference keeps the actor alive but does not lock its fields. Acquire an eight-byte read-lock scope with ID 319 and the lock pointer at actor+8. Release the lock on the same thread through lock vfunc+0x20, RCX=lock and DL=1, before releasing the actor scope. Do not yield or call scripts while either scope is held. Lock affinity and callback phase still need an in-game trace.
5. Under that lock, read `Actor::Components` then `ActorComponents::TransformSync`. `GetPackedPosition(component, out)` writes 16 bytes: three floats and two signed int16 cells. World X/Z equal local X/Z plus 1000 times their cells; Y is unchanged. Copy plain values into the result. For ID 134, copy the full 0x78-byte source snapshot first: its output is 0x28 bytes, and its source includes relative-frame state. Rotation ordering is not yet a public helper contract.
6. Read faction fields from the status component, not the stat-container object. Base/override/count move from +0x342/+0x348/+0x350 on 2976 to +0x36C/+0x370/+0x378 later. The last eight-byte override record supplies a uint16 faction at +4. Equality does not establish hostility. A zero `DeadFlag` does not establish life: the native condition also consults a class-dependent virtual method.

Do not implement a teleport by writing ID 312 or by calling the per-tick `PhysicsBody::IntegratePosition` or `CharacterMovement::SolveMotion`. ID 318 is the native server path worth tracing, but it takes a constructed descriptor of at least 0xE0 bytes, server/TLS context, an error output and three flags. Position/quaternion move from descriptor+0/+0xC on 2976 to +0xC0/+0xB0 later. Auxiliary ownership, defaults, cleanup and flag meanings are not complete. A zero-filled descriptor or a three-float argument is not a supported call.

Display-name row offsets, the full death/hostility predicates, generic visibility, rotation conventions and a safe script teleport remain research questions. Test actor creation/destruction, possession, mounts, unloads, loading screens, negative cell coordinates and physics/transform synchronization before exposing helpers.
