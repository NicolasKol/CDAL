# Native input map and passive hotkeys

IDs **400-414** are checked offline by signature resolution and disassembly on
**2976, 3392, 3424, 3446 and 3460**. Each signature has one match on each image.
Stored status is `resolved`, not `verified`. The mapping itself adds no input
capture. The separate BSX API-3 implementation below adds passive key/hotkey
delivery using Windows APIs, with no new game IDs or game-code claims. Thread
identity, hook coexistence and gameplay behavior still need an in-game trace.

## What reads input

**Checked:** the game registers its own window procedure (400), loads a borrowed
dispatch owner from a global slot (401), and calls its five-argument message
handler (402). That handler processes `WM_INPUT`, `WM_KEYDOWN/UP`,
`WM_SYSKEYDOWN/UP`, `WM_CHAR`, mouse and activation messages. Keyboard messages
become native events, pass through the keyboard listener (406), and then reach
device/action binding logic. Some native events also sample `GetAsyncKeyState`
through constructor 405; suppressing messages does not suppress those reads.

**Checked:** the four witnessed direct `RegisterRawInputDevices` call sites on
each build register usage page 1, usage 2 (**mouse**), one 16-byte descriptor,
with `RIDEV_INPUTSINK` (`0x100`). Consumer 403 calls `GetRawInputData`, accepts
mouse type 0 and converts absolute/relative motion. This is not evidence of a
raw keyboard path. The message handler normally returns -1 after dispatching
`WM_INPUT`, and 400 consequently calls `DefWindowProcW`.

**Checked:** the main import table contains `XINPUT1_4.dll` ordinals 2 and 3
(`XInputGetState` and `XInputSetState`). Poller 404 reads controller state;
unchanged state and disconnection can both return false. Separate code references
`XInput9_1_0.dll`, `XInput1_4.dll`, `XInput1_3.dll`, dynamically resolves controller
functions, and requests `SteamInput006`. HID imports are present too. **Inferred:**
controller coverage may extend beyond 404; intercepting that one poller is not a
complete controller-capture design.

**Checked, bounded negative:** normal/delay imports and case-insensitive ASCII /
UTF-16 searches of these five images did not identify `GameInputCreate`,
`gameinput.dll`, `DirectInput8Create`, `dinput8.dll` or `DirectInputCreate`.
This does not exclude an indirectly loaded middleware path or prove the absence
of all GameInput/DirectInput use.

## From device events to game actions

**Checked:** 410 accepts a native event only when the context's `AcceptEvents`
byte (411) is nonzero, the event is unconsumed, and its device/index field matches
the context. It looks up reverse bindings using a device/control key, updates
actions, marks some events consumed and invokes synchronous listeners. This is
downstream of OS input and device polling, where bindings begin to matter.

The context has an action hash table (bucket count `+0x70`, size `+0x74`, bucket
storage `+0x80`, node pointers `+0x88`) and a separate reverse binding table
(`+0xA0/+0xA4/+0xB0/+0xB8`). A binding key in 410 is
`(uint8(event+0x45) << 16) | uint32(event+0x2C)`, with the event's `+0x28` field
compared to context `+0x13C`. These layouts are **checked on all five builds**;
the human names for these private types and fields are **inferred** from use.
There is no complete action-name enumeration or supported rebind/write API.

**Checked:** 407 copies and lowercases an action name before hashing it. Reader
408 resolves that hash to a borrowed two-float vector; a missing action returns
a shared zero vector. Reader 409 returns cached action-active state, not a key
edge. Their vtable slots are `+0x48` and `+0x40`, respectively, in table 414.
Turning off event acceptance does not itself clear the values these readers see.

**Checked:** native activation handling resets devices and writes 411. Its
offset changes from `0x140` on 2976 to `0x141` on the other four builds. A plugin
cannot safely treat this byte as a persistent menu ownership flag.

## The movement gate is narrower than input capture

**Checked:** native input update first calls 412 to recompute two block bytes.
A control-reason entry of type 0 sets both, type 1 sets only the adjacent byte,
and type 2 does not set either. The second byte's complete meaning is unresolved.

The first byte, `MoveBlocked` (413), is at component `+0x168` on 2976 and
`+0x178` on later checked builds. Nonzero writes a zero movement vector to
component `+0x48`. When it is zero and a controller exists, the update reaches
existing ID 185, `ClientInputActorComponent::ControlGateBranch`:

- Mode 5 on 2976, or mode 8 on later builds, proceeds to read movement.
- A different mode retains the previous movement vector; it does not zero it.
- With no controller, the update bypasses that comparison and still reads
  movement. The gate does not describe every input-update path.

The later builds read `MoveAnalog`; the 2976 path uses its older movement
assembly helper. BSX completion's controlled-actor and mode checks retain their
existing meaning. Do not force a controller mode or alter events 6-8 to open a
menu. Neither 185 nor 413 proves that camera, attacks, inventory or UI input is
blocked.

## Call and ownership contracts

All signatures below use the Windows x64 ABI. Except for 402, there are no stack
arguments beyond the four register positions. `void` identifies listeners whose
native callers do not use a return value. These are mapping contracts, not a
public game SDK or permission to construct the private objects.

| ID | Native contract | Required ownership and result |
|---|---|---|
| 400 | `intptr_t(HWND, uint32 message, uintptr_t wParam, intptr_t lParam)` | Window thread and native message chain; preserve all arguments and full result. Copy bounded metadata only. |
| 401 | Pointer-sized global slot; dereference once | Borrowed, nullable dispatch owner; `+0x80` is HWND. No stable cross-thread acquisition or lifetime guarantee. |
| 402 | `int32(owner, HWND, uint32 message, uintptr_t wParam, intptr_t lParam)` | Fifth argument at entry `RSP+0x28`. Stack events and listeners are synchronous. Signed -1 requests default processing. |
| 403 | `void(mouse, const PlatformRawEvent*)` | Event `+0x30` contains HRAWINPUT. Native dispatch lifetime; consumes raw mouse data and emits device events. Do not retain the handle. |
| 404 | `bool(device, float elapsed, uint32 sampleTag, GamepadState*)` | RCX / XMM1 / R8D / R9. Native poll thread and initialized output, including slot flags through `+0x1F4`; writes buttons, axes, triggers and caches. False is not solely an error. |
| 405 | `Event*(out, typeInfo, borrowedPayload)` | Native event thread; at least 0x28 writable bytes and valid metadata. Returns out; snapshots six modifier/mouse keys, testing the entire `SHORT` for nonzero. |
| 406 | `void(keyboard, const PlatformKeyEvent*)` | Native event thread; event VK byte `+0x28`, special VK_PROCESSKEY handling, borrowed keyboard key records at `+0x30` with 0x18-byte stride. Updates state/emits events. |
| 407 | `uint32(const char* actionName)` | Bounded NUL-terminated ASCII input on native input/update thread pending live confirmation. Allocates/copies/lowercases/hashes/frees; not a pure no-allocation lookup. |
| 408 | `const float*(context, uint32 hash)` | Live context; no lock acquired. Copy two floats immediately on its native input/update thread. Missing and valid zero are indistinguishable. |
| 409 | `bool(context, uint32 hash)` | Same lifetime/thread conditions. Found action `+0x1D == 0 && +0x1C != 0`; missing returns false. |
| 410 | `void(context, InputDeviceEvent*)` | Live borrowed context/event on native event thread. No lock acquired here; may consume event and call listeners. Do not inject a fabricated event. |
| 411 | Byte offset: `0x140` / `0x141` | Event acceptance, owned by native activation processing. Read-only mapping for plugins until reset/release protocol is proven. |
| 412 | `void(ClientInputActorComponent*)` | Existing owning component on native update thread; takes/releases native actor scopes internally and rewrites block bytes. No standalone lifetime acquisition contract. |
| 413 | Byte offset: `0x168` / `0x178` | Recomputed movement block, not all-input capture. Nonzero causes the update to zero its movement vector. |
| 414 | Vtable address itself, no extra dereference | Descriptive type identity inferred from destructor/readers, not RTTI. Identity guard only; not object acquisition. |

**Inferred host rule:** observe in the native call's scope, copy values and release
all native ownership before invoking plugin/Lua callbacks. None of these IDs
establishes arbitrary-thread safety. A guarded memory read does not acquire an
object reference or synchronize its mutable maps. Use one `require()` per
feature, and hook through CDAL with the plugin's owner and default priority.

## Passive hotkeys and menu capture

**Implemented, checked offline:** BSX API 3 appends `BSX_EVENT_KEY` (25),
`BSX.Hotkeys/1`, and safe-tier Lua `bsx.on('key', fn)` /
`bsx.hotkey('ctrl+f5', fn)`. `[BSX] Keys=1` defaults on with lazy attachment.
The Windows observer subclasses an existing process window on its owner thread
using a temporary thread-specific `WH_GETMESSAGE` installation hook and a posted
`WM_NULL`. It forwards through `DefSubclassProc`; it does not hook ID 400 or 406,
register Raw Input, reserve system hotkeys or add any ID in 425-429.
The overlay's two toggle paths now use the shared hotkey service. Its existing
standalone open-UI input handler is attached to that same observer.

The producer copies virtual key, scan code, down/up, repeat/count, extended flag
and message-time modifiers into 256 fixed slots. It does not allocate, wait for
FRAME, or invoke plugin/Lua callbacks. Focus loss, destruction and overflow
invalidate pending input; FRAME sends RESET ups for delivered held keys then a
VK-0 RESET marker. Reentrant/wrong-thread FRAME calls do not drain the queue.
Lua copies the payload again, processes reloads first, and cancels script hotkey
tokens before replacing state. Exact-modifier non-repeat downs fire all
registered matches, with conflicts logged. See the [public contract and live
check](../../bsx/EVENTS.md#key-events-and-hotkeys-api-3).

This mechanism was checked with fake messages and a hidden test-owned Windows
window, including forwarding and the optional overlay-like handler. It adds no
new disassembly claims for 2976/3392/3424/3446/3460; the native mapping above is
the earlier offline evidence. **Inferred, awaiting live checks:** the selected
game window's normal messages will supply gameplay hotkeys. Another subclass
may consume messages first, so this does not promise every physical keystroke.
Installation follows Microsoft's [owner-thread restriction](https://learn.microsoft.com/en-us/windows/win32/api/commctrl/nf-commctrl-setwindowsubclass),
and modifiers use [GetKeyState message-time state](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getkeystate).

Avoid `RegisterHotKey` and additional raw-input registration for passive
observation. Windows permits only one raw-input target window per device class
inside a process; a library registration can displace the game's target.
`GetAsyncKeyState`'s low bit is unreliable, and the game itself tests the entire
SHORT in 405. Polling is not an equivalent no-interference observer. See
[Raw Input registration](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerrawinputdevices)
and [GetAsyncKeyState](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getasynckeystate).

**Proposed, not ready to enable:** menu capture needs a host-owned lease over
identified gameplay contexts, downstream of device polling at 410, plus a proven
way to neutralize cached actions and drain releases. Readers 408/409 and the
movement path 412/413 are useful witnesses, not proof of every consumer. Keep
device/focus/disconnect processing alive. Merely skipping a poll, suppressing
WndProc, or writing 411 to zero can leave stale held input or miss other paths.

A later implementation must establish which contexts belong to gameplay versus
the game's own UI, where every action is consumed, how cached presses/axes are
neutralized, and how release/reconnect/focus recovery works. Its OS-facing menu
layer must preserve lifecycle messages and the foreground `WM_INPUT` cleanup
obligation; do not swallow raw handles without the required default processing.
See [WM_INPUT](https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-input).
Cursor clipping, recentering and ownership also remain live-test requirements.

The earlier design proposal's passive part is implemented as event 25 in API 3;
its broader gameplay-context capture proposal remains unimplemented.

## Archived mod findings

These are **checked binary observations of the named archived files**, not a
claim about other versions or proof of gameplay behavior. No mod was loaded.

| Archive | Keyboard/menu path found | Other input evidence |
|---|---|---|
| Quick Menu Hotkeys 1.11.0, file 15220 | `GetAsyncKeyState` polling plus `SetWindowLongPtrA` WndProc subclass | Registers two Raw Input HID usages (page 1, joystick 4 / gamepad 5), not a raw keyboard; decodes `WM_INPUT`. |
| Trinity 0.19.3, file 15894 | Configured toggle-key high-bit polling with an edge latch; WndProc subclass forwards UI messages | XInput controller state path; no static Raw Input import found. |

## Required live probes

1. Trace window, event-dispatch, input-update and FRAME thread IDs; verify hook
   coexistence with these archived menus and an upstream WndProc consumer.
2. Exercise press/release/repeat, left/right modifiers, layout/IME, Alt+Tab,
   minimize, focus loss, window recreation and queue overflow. No phantom hotkey
   may fire on resynchronization or reload.
3. Identify gameplay versus UI contexts; trace keyboard, raw mouse, XInput and
   Steam Input into bindings and every consumer before offering capture.
4. Open/close a menu while holding movement, camera, attack, a chord and an
   analog stick. Verify zero actions while captured, correct releases and no
   replayed press on close. Test disconnect/reconnect and failure cleanup.
5. Test cursor clipping/recentering and text input, then native/Lua callback
   faults, unsubscribe, reload and simultaneous capture owners. No game pointer
   or raw handle may survive a callback boundary into Lua.

No game process was opened, launched or modified for this map.
