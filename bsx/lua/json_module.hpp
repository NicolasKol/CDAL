// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
extern "C" {
#include <lua.h>
}

namespace bsx::lua {
void setup_json_module(lua_State* L);
} // namespace bsx::lua
