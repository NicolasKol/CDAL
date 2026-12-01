# Host-owned Lua policies

Lua publishes bounded values on FRAME. A fixed, compiled C++ adapter adjusts a
native function's result on its existing caller thread after forwarding the
CDAL hook chain exactly once. No Lua callback runs on that thread. Policies are
**off by default** and require explicit opt-in in `BSX.Lua.dll.ini` independently of Changes approval.

## Precipitation

`game.weather` in Lua API 3 is now a callable table. `game.weather()` still
returns the existing raw `{rain_base, snow_base}` snapshot and has the same
declaration/read checks. An approved Changes script additionally gets:

| Function | Result |
|---|---|
| `game.weather.scale_precipitation(rain_factor, snow_factor)` | `true`, or `nil, reason`. Exactly two numeric, finite factors in **0..1**, inclusive. No strings, booleans, extra arguments or clamping. |
| `game.weather.reset_precipitation()` | `true`, or `nil, reason`. No arguments. Relinquishes this script's ownership; an unowned reset succeeds. Never installs a hook. |

Declare `Weather::GetRainIntensity`, `Weather::GetSnowIntensity`,
`WorldSystem::sInstance`, `WorldSystem::RenderManager` and
`RenderManager::WeatherState` in `needs_ids`. Raw weather reads additionally
need `WeatherState::Resource`, `WeatherResource::Climate`, `Climate::RainBase`
and `Climate::SnowBase`. An undeclared or unresolved requirement refuses the
operation; a missing manifest requirement already leaves the script off at load.

To opt in (using for example [weather_dial](examples/weather_dial), which cycles 100%, 50%, 0%, 100% on **Ctrl+Shift+F5**):

1. Approve the `lua_api: 3`, `changes: true` script in `BSX.Lua.dll.ini` following [Changes approval](README.md#changing-the-game).
2. Also set the player-owned switch in `BSX/plugins/BSX.Lua.dll.ini` and restart:

   ```ini
   [Policies]
   precipitation=1
   ```

   Missing values, zero and values other than `1` keep the policy off. Script `settings.ini` cannot opt in.

The bounds constrain the multiplier, not the engine's weather range. Finite
negative or above-one native intensities are multiplied without a 0..1 clamp.
NaN/inf, unavailable context, or a context other than the currently published
world's weather object forward unchanged. This changes getter results only:
no climate writes, arbitrary FRAME getter calls, weather-controller requests,
wind/cloud/calendar changes or raw native access.

## Framework and lifetime

The compiled registry is `PolicyId` / `Policies` in `policies.hpp`. Each native
adapter owns one CDAL function hook with owner **BSX.Lua**, priority **0**.
Precipitation needs two such adapters because rain and snow have separate
getters (141 and 142); they share one owner and one atomically published pair.
There is no script-selectable address, function pointer, arbitrary rule or hook
registration API.

Only Changes-approved API-3 scripts can publish. Native approval alone and the
interactive console do not get these methods. Retained method references
recheck permission, stop/failure state and the FRAME thread. The per-name INI
gate, exact checked build, declarations and resolved IDs are checked before
lazy installation. Missing hooks or CDAL conflicts produce `nil, reason`.
If only one of the paired installs succeeds, its rule stays disabled and that
hook forwards. Retrying can complete the pair without installing twice.

`PolicySlot<T>` holds one lock-free 64-bit value: two floats for precipitation,
or a reserved disabled value. Publishing replaces the entire immutable value.
The hook's read has no shared-pointer operation, allocation, lock, loop, log,
Lua access or script pointer. Ownership metadata is separate and FRAME-owned.
A second folder's setter or reset returns exactly `nil, "owned by <folder>"`.
Even factor 1 retains ownership until reset or stop.

Stop, removal, reload and unhandled callback error disable all of that script's
policies **before** unload callbacks or freeing Lua. File notifications revoke
the value immediately, before the reload debounce interval and queued work.
An INI gate becoming false in the host snapshot clears the value at the next
FRAME. Reset works without a live world, available IDs or the gate, because it
only relinquishes a claim. Another owner's value is never cleared by a script.

Detours and their small native binding stay for process lifetime, including a
partial installation. The binding retains the scalar store, not Runtime or a
Script. After original returns, the adapter takes one current scalar snapshot.
A replacement/reset while original runs is seen at that point. A snapshot
already taken can finish its one calculation after reset; it cannot access an
old script. Rain and snow calls separated by a FRAME publication can naturally
see different versions, but one pair can never tear during a snapshot.

The context check reads the current world slot and two pointer members through
bounded SEH-protected token reads, then rechecks the chain. Resolved addresses
and offsets are retained; borrowed world, manager and weather objects are not.
The supplied getter context is compared, never dereferenced by the adapter.
Null, unreadable, changed or foreign chains forward unchanged. These checks do
not acquire native ownership, prevent address reuse, establish world readiness,
or guarantee synchronization against engine teardown. Original native faults
are not swallowed.

## Adding a later policy

1. Prove one exact native site, all arguments/returns, caller live-register
   assumptions and an identifying context on each supported binary. Document
   the verified contract and use assigned IDs. If context or ABI cannot
   be proven, return an unavailable reason without installing.
2. Add a fixed `PolicyId`, a typed value/validator and `PolicySlot<T>` in
   `Policies`. Values must fit the existing eight-byte publication and exclude
   its disabled sentinel. Do not silently introduce pointers, heap snapshots
   or reader locks for a larger policy; that requires its own reviewed design.
3. Add its per-name `[Policies]` gate (also as a known key in `schema("bsx.lua.dll.ini")` in `bsx/src/settings.hpp`, or BSX warns about it as unknown and drops it) and explicit typed Lua methods. Reuse
   `policy_access`, check all declarations even after installation, validate
   before claiming, and report an existing owner's folder. Native-only and
   console access stay refused. Add reset to `Policies::release` and gate
   revocation to FRAME so all lifecycle paths cancel it.
4. Extend the fixed production install switch. Require the exact checked build
   and every ID before one lazy CDAL hook, retaining disabled partial installs.
   The detour must forward once, preserve the native ABI, and apply only a
   bounded finite result in its proven context. Never enter Lua on that thread.
5. Add unit tests covering forwarding, foreign contexts, bounds, approvals,
   ownership, cleanup, and exception propagation, and document the opt-in
   setting and behavior.
