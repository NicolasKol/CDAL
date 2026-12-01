// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <string>
#include <string_view>
#include <vector>
namespace bsx::lua {
struct Manifest {
    std::string name, version;
    std::vector<std::string> ids, plugins, packs, uses, requires;
    bool changes = false;
    bool native = false;
    bool data_only = false;
    int lua_api = 1;  // 2 adds cdal.value/player; 3 inventory/save/requests; 4 uses/handles/bus; 5 API 5
};
Manifest parse_manifest(std::string_view);
} // namespace bsx::lua
