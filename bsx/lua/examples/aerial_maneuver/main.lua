-- SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
-- Aerial Maneuver: the Improved Axiom mod's edit, which removes one call from
-- Native tier: requires player approval. Do not run the Improved Axiom ASI at the same time.
local ffi = require("ffi")
local function log(message) bsx.log("aerial_maneuver: " .. message) end
local SITE = "AerialManeuver::UpdateLoopCall"

if not config.bool("AerialManeuver", "Enabled", true) then return log("off") end

-- The call is E8 xx xx xx xx. Its distance differs between builds, but on every
-- checked build it is E8 ?? CF FF FF followed by the loop counter step.
local CALL = {0xE8, nil, 0xCF, 0xFF, 0xFF, 0x48, 0x83, 0xEB, 0x01}
local at = tonumber(ffi.cast("uintptr_t", cdal.address(SITE)))
for i = 1, 9 do
    if CALL[i] and mem.read_u8(at + i - 1) ~= CALL[i] then
        return log("off: the game's bytes are not the checked call")
    end
end
local ok, why = cdal.patch(SITE, string.rep("\x90", 5))  -- five NOPs replace the call
log(ok and "on" or "off: " .. tostring(why))
