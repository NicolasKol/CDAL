/* SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0 */
#ifndef BSX_HOTKEYS_H
#define BSX_HOTKEYS_H
#include "bsx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSX_HOTKEYS_SERVICE "BSX.Hotkeys/1"
/* get_service(BSX_HOTKEYS_SERVICE), on BSX API 3. Check size/version/functions.
 * Callbacks receive BSX_EVENT_KEY and bsx_key_event, once per non-repeat down
 * with EXACT modifiers. Conflicting registrations are logged; all still fire.
 * label is optional (e.g. a Lua script folder), copied, at most 128 bytes.
 * token is written only on success. Up to 128 registrations per plugin.
 * Registration is allowed during load; callbacks wait for successful load.
 * remove cancels pending snapshots and drains other-thread callbacks like
 * unsubscribe. Removal during the callback is supported. Plugin failure cancels
 * its hotkeys. No registration consumes input or permits game mutation.
 * register_key returns ARGS for invalid VK/modifiers/callback/token/owner/limit,
 * UNAVAILABLE for disabled/unavailable keys, or OK (also on conflicts).
 * remove returns ARGS, NOT_FOUND (including another owner's token), or OK. */
typedef struct bsx_hotkeys_service_v1 {
    uint32_t struct_size;
    uint32_t api_version;
    bsx_result (*register_key)(bsx_plugin* self, uint32_t virtual_key, uint32_t modifiers,
                              bsx_event_fn fn, void* user, const char* label, uint64_t* token);
    bsx_result (*remove)(bsx_plugin* self, uint64_t token);
} bsx_hotkeys_service_v1;

#ifdef __cplusplus
}
#endif
#endif
