-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Requires separate Native approval of this folder's logged SHA-256.
-- Reads the declared pointer slot with FFI. No game writes, patches or native calls.
local ffi = require("ffi")
local slot, why = cdal.address("WorldSystem::sInstance")
if not slot then return bsx.log(why) end
-- A guarded read first reports an unavailable page without an FFI dereference.
local value, reason = mem.read_ptr(slot)
if value == nil then return bsx.log(reason) end
bsx.log("native_hello: pointer slot = " .. tostring(ffi.cast("const uintptr_t*", slot)[0]))
