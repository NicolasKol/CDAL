# Manual interaction hold mapping

**Result: a safe one-site policy is not established.** This is an offline map, not an implementation of `game.interaction.hold_scale(factor)`. Both native duration writers and a shared threshold consumer are checked on 2976, 3392, 3424, 3446 and 3460. The consumer is a generic UI key-guide button update, with no verified ordinary-manual-action allowlist, controlled-player association or calling-thread contract. Keep the proposed helper unavailable. This does not prove that a safe discriminator cannot exist; it records the missing evidence that prevents enabling one now.

Scope is InstantInteract 178's **shorter manual hold** subset: factor 0.1 through 1.0, an actual user press, native eligibility and range, other actors unchanged. Zero/instant mode, range extension, automatic collection, quest/dialogue acceleration and global-clock scaling are excluded. No BSX Lua host code, public API, runtime opt-in or native hook is added by this mapping.

## Evidence and image identity

“Checked” below means instruction/data inspection in each listed image, not a live-game result. “Inferred” identifies a semantic interpretation or future design. Unknown ownership/thread/behavior is a blocker, not a successful check. All game addresses are **RVAs**; add image base **0x140000000** for a preferred VA (ASLR uses the actual module base). Member offsets are explicitly labelled. ASI addresses use its separate base **0x180000000**.

The permitted 3392 executable was absent, so its supplied normalized memory image was used. Nothing was loaded into the game, dumped, patched or written in the source image/mod directories. Raw executable BSS is not treated as live settings state: defaults below are proven by initializer stores.

| Build / source | PE timestamp | SizeOfImage | Source-file SHA-256 |
|---|---|---|---|
| 2976 / memory image | `0x6AB28F00` | `0x173AB000` | `c2543079f48acf02cc51cf6e165482d379592bc51927a49a06dc813ec3921a9a` |
| 3392 / memory image | `0x6AE2C6A6` | `0x1435A000` | `fc69f3a905f6739700aecf373ef8a6f732c59ec5befdc81b5df1d239cf21a709` |
| 3424 / executable | `0x6AE387F2` | `0x145B9000` | `d4855c08998638f07fa8fae08bd6249261f10c8fec2215effc29cb339e7fa525` |
| 3446 / executable | `0x6AE46DD0` | `0x14268000` | `fec07be1b725a46624d31fcd74bf3730ea809765226cea6bde01607ab2d79f66` |
| 3460 / executable | `0x6AE58024` | `0x13EE0000` | `4e38ce1d8fe98eee7be0e26026a1d24ea6a17e80aa88e906b5f3ed553af11f63` |

Sources: the 2976 and 3392 memory dumps and the 3424, 3446 and 3460 executables. Verification used the repository's PE/dump loader and signature/RTTI resolver, Capstone instruction decoding, and chained unwind records for split functions. The 2976 update and refresh bodies must not be truncated at their first unwind fragment.

## What the supplied mod changes

**Checked in the supplied v1.8 ASI** (`12511-9/files/instantreact v1.8/InstantInteract.asi`; SHA-256 `041d386b22e110dab1a7224c42264f9cc0b8c8c5ae161d6bbf63f9cb0ab210f0`):

- Its masked scan data at ASI RVA `0x91A9` is `C4 E3 71 4A C2 30 C5 FA 11 87 ?? ?? ?? ??`; exact legacy bytes at `0x9207` end in `E0 01 00 00`. These identify `vblendvps xmm0,xmm1,xmm2,xmm3; vmovss [rdi+0x1E0],xmm0` on the mod's target layout.
- Zero `Speed`: ASI `0x1B06`/`0x1B0C` replace the six-byte blend with `vxorps xmm0,xmm0,xmm0; nop; nop`, leaving the store to write zero.
- Nonzero `Speed`: `0x1C28..0x1C55` copy the configured float into an allocated cave and construct `mov rax,<float address>; vmovss xmm0,[rax]; jmp <site+6>`. `0x1C6D..0x1C79` install `jmp rel32; nop` over the blend. **This substitutes a fixed duration; it does not multiply the native duration.** A `Speed=1` value is not proof of native timing, despite the INI's “normal” description. The cave also clobbers RAX; its ABI safety is not established here. Allocation failure at `0x1CA2..0x1CA8` falls back to the zero patch, which the proposed bounded policy must never copy.
- The cleanup path at `0x1623..0x1686` restores saved patch bytes and frees caves. It does not establish restoration of previously written UI object durations. The README's two-copy/+0x1E0 description and disabled range option are historical leads, not current-build constants or range validation.

**Checked on every supplied game image:** the masked v1.8 pattern has **zero matches across the entire loaded image**, not merely executable sections. Therefore this map cannot claim the retained v1.8 binary successfully patches any of these five builds. The two RBX-based stores below select the same kind of duration and feed the mapped UI consumer; their relationship to the historical mod is **inferred semantic correspondence**, not an exact legacy-signature match. No range-changing site is assigned an ID.

## Native writers and call paths

**Checked on all five builds:** writer A is a key-guide configuration helper; writer B repeats the duration selection inside interaction UI row refresh/event handling. Both select from the same two mutable floats using `vblendvps xmm0,xmm1,xmm2,xmm3`, then store XMM0's low float into the borrowed button at RBX. Neither RBX is an actor. Selector zero chooses the setting initialized to 0.5; another enabled selector chooses the one initialized to 0.25. Selector 2 or the native caller/UI disable gates take a separate path that clears the hold-enable byte and writes `-1.0`. Do not interpret these selector values as a quest/manual-action enum.

| Build | A entry | A blend | A store / 610 | B entry | B blend | B store / 611 |
|---|---|---|---|---|---|---|
| 2976 | `0xCC1460` | `0xCC1610` | `0xCC1616` | `0x10AE360` | `0x10AE5AF` | `0x10AE5B5` |
| 3392 | `0xE42AE0` | `0xE42C9E` | `0xE42CA4` | `0x125D020` | `0x125D15F` | `0x125D165` |
| 3424 | `0xE43320` | `0xE434DE` | `0xE434E4` | `0x125E110` | `0x125E24F` | `0x125E255` |
| 3446 | `0xE433C0` | `0xE4357E` | `0xE43584` | `0x125EB90` | `0x125ECCF` | `0x125ECD5` |
| 3460 | `0xE44820` | `0xE449DE` | `0xE449E4` | `0x12605F0` | `0x126072F` | `0x1260735` |

**Checked callers into A**, shown as `call RVA -> containing entry RVA`. These UI construction/update paths and B's independent write explain why changing only one writer is incomplete. B's containing ABI differs between 2976 and later builds; no cross-build function prototype is asserted.

| Build | Caller 1 | Caller 2 | Caller 3 |
|---|---|---|---|
| 2976 | `0x10B1F5B` -> `0x10B1B70` | `0x10B3A69` -> `0x10B38E0` | `0x10B3B89` -> `0x10B3B30` |
| 3392 | `0x125E485` -> `0x125E120` | `0x125FF95` -> `0x125FE80` | `0x126008A` -> `0x1260020` |
| 3424 | `0x125F575` -> `0x125F210` | `0x1261085` -> `0x1260F70` | `0x126117A` -> `0x1261110` |
| 3446 | `0x125FFF5` -> `0x125FC90` | `0x1261B05` -> `0x12619F0` | `0x1261BFA` -> `0x1261B90` |
| 3460 | `0x1261A5F` -> `0x12616F0` | `0x12635D8` -> `0x12634C0` | `0x1263720` -> `0x12636B0` |

**Checked native data:** the next table gives button member offsets and the final reset function RVA. Duration and elapsed are four-byte floats; hold-enable, active and crossing latch are one-byte fields. The active byte gates timer accumulation; the crossing latch is set by the strict threshold path. The native reset clears elapsed, active and latch and resets visual progress. Its body does not restore a scaled duration field. Labels such as “hold” and “progress” describe the observed producer/consumer relationship; seconds of wall time and complete gameplay action semantics remain **inferred/unverified**.

| Build | Duration / 613 | Elapsed | Hold-enable byte | Active byte | Crossing latch | Native reset RVA |
|---|---|---|---|---|---|---|
| 2976 | `0x1D8` | `0x1E4` | `0x224` | `0x230` | `0x232` | `0xCBDBC0` |
| 3392 | `0x1C8` | `0x1D4` | `0x214` | `0x220` | `0x222` | `0xE3EC30` |
| 3424 | `0x1C8` | `0x1D4` | `0x214` | `0x220` | `0x222` | `0xE3F470` |
| 3446 | `0x1C8` | `0x1D4` | `0x214` | `0x220` | `0x222` | `0xE3F510` |
| 3460 | `0x1C8` | `0x1D4` | `0x214` | `0x220` | `0x222` | `0xE40970` |

**Checked settings/defaults:** each cell contains `global / initializer store / constant` RVAs. The initializer loads the listed constant and stores it into the global. Both writer copies load these globals; changing them is a shared-setting mutation, not the proposed local policy. A memory-image value or an executable's zero-filled storage is not substituted for this initialization evidence.

| Build | Default 0.5: global / store / constant | Default 0.25: global / store / constant |
|---|---|---|
| 2976 | `0x6CCA778` / `0x129963` / `0x5D72F34` | `0x6CCA7C8` / `0x129A43` / `0x5D72E50` |
| 3392 | `0x7108D38` / `0x142B83` / `0x61307B8` | `0x7108D88` / `0x142C83` / `0x61306D8` |
| 3424 | `0x710AB68` / `0x142B83` / `0x61327F8` | `0x710ABB8` / `0x142C83` / `0x6132718` |
| 3446 | `0x710DB58` / `0x142B83` / `0x6134878` | `0x710DBA8` / `0x142C83` / `0x6134798` |
| 3460 | `0x7111DA8` / `0x142F63` / `0x6138B50` | `0x7111DF8` / `0x143063` / `0x6138A74` |

## Shared consumer and dispatch boundary

**Checked on all five builds:** the primary `pa::UIGamePlayControl_Common_KeyGuideButton` vtable points to the update routine at slot 35 on 2976, slot 36 later. When the active byte is set, it accumulates the incoming delta, loads the duration, keeps a separate negative-duration path, compares **elapsed > duration** (`vcomiss` then `jbe` for the other path), and latches the crossing. The progress path uses elapsed/duration. A first crossing and the subsequent UI notification path are distinct; forcing a final boolean or immediately invoking the receiver would skip native ordering.

| Build | Update entry | Duration load | After load / 612 | Elapsed compare | Group dispatch call -> target |
|---|---|---|---|---|---|
| 2976 | `0xCBC0C0` | `0xCBC0F3` | `0xCBC0FB` | `0xCBC118` | `0xCBC447` -> `0xCC3E00` |
| 3392 | `0xE3D350` | `0xE3D391` | `0xE3D399` | `0xE3D3A7` | `0xE3D6CF` -> `0xE47780` |
| 3424 | `0xE3DB90` | `0xE3DBD1` | `0xE3DBD9` | `0xE3DBE7` | `0xE3DF0F` -> `0xE47FC0` |
| 3446 | `0xE3DC30` | `0xE3DC71` | `0xE3DC79` | `0xE3DC87` | `0xE3DFAF` -> `0xE48060` |
| 3460 | `0xE3F090` | `0xE3F0D1` | `0xE3F0D9` | `0xE3F0E7` | `0xE3F40F` -> `0xE494C0` |

At 612, **RCX is the borrowed button and XMM0 low float is the native duration**. On 2976 the next instruction is `vaddss xmm2,xmm1,[rcx+0x1E4]`; XMM1 still holds the incoming delta. Later builds have already stored accumulated elapsed from XMM1; the next instruction is `vxorps xmm6,xmm6,xmm6`. Thus a future adapter must not assume identical elapsed-register state or move the hook before the load. On 2976 there is also a duration reload at `0xCBC44C`, used for a separate negative-duration animation branch. It is not a second positive hold threshold; leaving it native is part of the candidate design.

**Checked UI boundary:** the group-dispatch calls above use the group at button+0x160, the button and a scalar state. The update also issues a virtual UI notification through button+0x28, with R9B=9, at `0xCBC1E7 / 0xE3D476 / 0xE3DCB6 / 0xE3DD56 / 0xE3F1B6` respectively. This numeric UI notification is not BSX WORLD_READY, a gameplay completion event or permission to initiate collection. The receiver depends on the actual UI object's vptr. If it is the common interaction script, its corresponding virtual slot is 113 on 2976 / 115 later, resolving to the action receiver below. This is a conditional type/call-path association, not proof that every generic button has this owner.

| Build | Button vtable / 614 | Common interaction vtable / 615 | Common UI action receiver | Calling thread |
|---|---|---|---|---|
| 2976 | `0x564B0D8` | `0x56EA8C0` | `0x10AF5E0` | Unverified; UI-update caller inferred |
| 3392 | `0x59D3DE8` | `0x5A74EF8` | `0x125B3D0` | Unverified; UI-update caller inferred |
| 3424 | `0x59D5840` | `0x5A77410` | `0x125C4C0` | Unverified; UI-update caller inferred |
| 3446 | `0x59D78C0` | `0x5A78F68` | `0x125CF40` | Unverified; UI-update caller inferred |
| 3460 | `0x59DBE18` | `0x5A7D060` | `0x125E8A0` | Unverified; UI-update caller inferred |

The timer, latch, UI dispatch and native reset are checked. A complete ordinary-action allowlist, quest/dialogue exclusion, target ownership/range path and final client-request/completion chain are **not established** by these sites. Preserve the original native paths; do not substitute a direct component function, a packet fabricated from UI fields, or a request accepted result for completion. The [client request contract](REQUEST_PIPELINE.md) remains applicable. UI class names and the presence of a hold are not sufficient eligibility checks.

## Controlled-player identity and thread

**Checked native scope witness on all five images:** the existing `ClientUserActor::ControlledActorOffset` (191) pattern reaches a getter that reads manager+0x58, acquires the user actor through its virtual +0xC0 entry with selectors 4 and 0x10, reads user+0xD8, and acquires that controlled actor through the same virtual slot/selectors. It writes the controlled pointer at output+8 and the validity byte at output+0x10, and releases the temporary user reference. These are native reference-owning scopes, not a raw pointer lookup to repeat inside a hook.

| Build | Native getter entry | manager+0x58 witness | user+0xD8 instruction | Connection to button at 612 |
|---|---|---|---|---|
| 2976 | `0x8B4570` | `0x8B465B` | `0x8B465F` | Not established |
| 3392 | `0x99C250` | `0x99C33B` | `0x99C33F` | Not established |
| 3424 | `0x99CA80` | `0x99CB6B` | `0x99CB6F` | Not established |
| 3446 | `0x99CB40` | `0x99CC2B` | `0x99CC2F` | Not established |
| 3460 | `0x99D690` | `0x99D77B` | `0x99D77F` | Not established |

The role names use the existing ID-191 controlled-character contract; the pointer/scoping instructions above are freshly checked. No new actor-getter ID or callable prototype is added. Neither the button nor its UI recipient is the controlled actor. A button vptr, menu focus, cached player pointer, or borrowed manager+0x50 pointer is not a replacement for a proven live owner/target chain. Do not acquire native actor scopes from the proposed timer hook or assume FRAME is a valid scope/lock phase.

**Calling thread is unknown on all five builds.** Static virtual dispatch suggests a native UI-update caller; no OS thread identity, FRAME equality, reentrancy or lock phase was witnessed. The offline code does not authorize calling the update, configuration helper, scope getter or interaction request from FRAME/Lua. A future hook must execute only on the natural native call and must first establish object lifetime and concurrent-callback safety.

## Exact decision for the later policy job

**Current decision: refuse.** No tested one-site implementation can be specified with a working semantic filter from this evidence. If a later change exposes the name before closing the gaps, its only authorized behavior here is the normal unavailable-policy result, for example `nil, "manual interaction ownership and hold context are not verified"`, without installing a hook, reading game objects, writing durations or invoking game code. No such stub is implemented.

The smallest **conditional design**, after all gates below pass, is one priority-0 CDAL mid-hook owned by `BSX.Lua` at **612**. It is preferable to two writer hooks or mutating the shared setting globals because it consumes each native duration once, covers either writer, and stores no altered object state. This is a design inference, not runtime hook/relocation acceptance:

1. FRAME validates the approved API-3 changes script, separate default-off policy opt-in, exact checked build, declared IDs and exclusive script ownership. Publish only the framework's immutable bounded scalar state. Reject non-number, non-finite or out-of-range factor; accept 0.1 through 1.0. Factor 1 retains the owner and forwards the original duration bit-for-bit. A second script cannot replace the owner. No new config key or host binding is introduced in this mapping.
2. At the natural native call, fail closed unless a **newly proven, bounded, lifetime-safe discriminator available at this same site** identifies the current local controlled player's permitted ordinary manual hold, its current target/generation and unchanged native eligibility. It must exclude quest/dialogue, menus/unrelated buttons, other actors, title/loading/cutscene and stale UI state. IDs 614/615 are type witnesses only and do not implement this discriminator. If proving it requires a second observing hook, unbounded walks, actor-scope acquisition or stale cross-thread pointers, this one-site design is still blocked and needs a separate design review.
3. For an eligible call, compute only `effective_duration = original_duration * factor` in the low float lane of XMM0. Require finite positive original and finite positive product; if arithmetic would produce zero, NaN or infinity, forward unchanged. Keep zero, negative sentinels and unknown states unchanged. Preserve all other vector lanes/registers, integer registers, stack slots, flags and floating-point control state. Execute the displaced native instruction exactly once and continue the existing sign test, threshold, progress, latch and dispatch. Do not change elapsed/delta, global settings, object fields, system clocks, input or request results.
4. For policy configuration, the native callback reads only immutable scalar state; no Lua, allocations, logs, locks, new native calls or FRAME callbacks from it. Hook conflicts refuse without patch fallback. Missing IDs, unexpected bytes, unknown builds and an unproven discriminator keep the policy unavailable. Positive multiplication does not itself prove gameplay safety or wall-clock proportionality.
5. Reset, stop, error, removal, hot reload and approval/file invalidation revoke the scalar before old unload code, following the policy framework. Use a process-lifetime inert detour/binding rather than freeing a callback under native execution. Retained Lua methods revalidate the owner/token. No UI object or actor pointer is retained.

The policy framework is [`bsx/lua/POLICIES.md`](../../bsx/lua/POLICIES.md). Its FRAME-published scalar, exclusive ownership, native-caller execution, approval/opt-in and revocation rules are prerequisites, not evidence that the interaction discriminator is solved.

### Cleanup and rebuild

**Inferred for the conditional transient-value design:** revocation changes the next eligible evaluation back to the original loaded duration; no altered duration was stored, so no saved-original map, UI reconstruction or definition rebuild is needed to remove scaling. Native release/cancellation/reset continues to own elapsed and latches. Do not clear those fields or replay an action during cleanup. An action already latched/dispatched cannot be undone by reset; factor changes or revocation partway through a hold may change progress/next crossing and require explicit live acceptance. Do not promise immediate cancellation of an in-flight callback or already dispatched action.

**Checked distinction:** patching either writer or the shared globals would leave values already stored in buttons; restoring instruction bytes alone does not restore those values. B may rewrite them again. Such a design would need separately proven writer ownership, original-value restoration and native refresh/lifetime rules; none is supplied here. Do not rebuild UI by calling A/B from Lua to work around that gap.

## IDs and acceptance gates

Only **610-615** are allocated; **616-619 remain unused**. Values are `resolved` (checked offline), never an in-game `verified` claim. Signatures resolve uniquely to the checked sites on every build: 610/611 use their distinct store/disabled-path neighborhoods; 612 uses the old/later load neighborhoods plus `add 8`; 613 extracts the displacement with `read u32 4`; 614/615 resolve primary RTTI vtables. Alternate 2976/later patterns each produce one match on their applicable images and zero on the others. No function prototypes are added: these IDs are code sites, a member offset and vtables, and the surrounding callable contracts are not complete.

The later job must close these gates before enabling anything:

- **Semantic owner gate:** trace the real button -> native action descriptor/target -> current controlled actor association on all five builds. Establish an explicit ordinary-manual-action allowlist and lifetime/generation checks at 612; prove why quest/dialogue and unrelated key guides cannot pass it. Do not infer eligibility from a tooltip, matching name or vptr.
- **Native path gate:** follow accepted and refused actions through the original selected-action/condition/range checks and client request/completion. Keep locked, inaccessible, inventory-full, out-of-range and quest refusals intact. Prove manual press/release/repeat behavior and other-actor isolation. No autocollect request is authorized.
- **Thread/hook gate:** observe actual calling threads, FRAME relation, reentrancy and teardown. Check real CDAL relocation/forwarding at 612 on each instruction variant, existing hook conflicts, native faults and exact-build failure. Offline signature resolution does not validate a running detour.
- **Fake adapter tests in the implementation job:** both writers reaching the consumer; factor endpoints/1.0 bit identity; non-finite/underflow rejection; strict threshold equality/crossing and native latch ordering; negative/zero duration; excluded/unknown/stale owner; unchanged registers/flags/lanes and native forwarding; multiple owners, reload, revocation and conflicts. Fake tests cannot close native ownership/thread gates.
- **Live checks, only in a separately authorized game session:** compare baseline, 1.0, 0.5 and 0.1 on permitted loot/search holds; test talk/quest/menu holds as exclusions; cancel with release, focus loss, target/range change and loading; try locked targets, full inventory, companion/NPC activity and autoloot coexistence. Check keyboard/controller, different frame rates, pause, repeat presses and actor/control changes. Test reset/reload/error halfway through a hold and during UI destruction/recreation, with no phantom/repeated action, stale pointer or changed rejection. Record original/effective duration, thread, owner/target generation and actual completion separately from UI notification. Timing ratios in frames alone do not prove seconds or gameplay completion.

## Offline verification

A read-only verifier, run outside the repository, re-resolved all 30 values from the database against the five hashed images, checked the store/load/strict-compare/progress/reset/default-initializer and scope witnesses, followed split unwind bodies, and checked that the ASI's legacy pattern is absent from each image. No native build, runtime hook, visible UI or gameplay pass is implied.