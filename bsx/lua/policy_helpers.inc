// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Included inside modules.cpp, beside Walk. Only FRAME publishes policy values.
const char* policy_access(Script& s) {
    if (!s.changes_allowed || !s.manifest.changes || s.manifest.lua_api < 3 || s.console)
        return "policies require an approved Lua API 3+ changes script";
    if (s.stopping || !s.native_failure.empty()) return "policies are unavailable during unload or failure";
    if (std::this_thread::get_id() != s.owner.game_thread) return "policies require FRAME";
    return nullptr;
}
int scale_precipitation(lua_State* L) {
    auto& s = script(L);
    if (const auto why = policy_access(s)) return failure(L, why);
    if (lua_gettop(L) != 2 || lua_type(L, 1) != LUA_TNUMBER || lua_type(L, 2) != LUA_TNUMBER ||
        !valid_precipitation(lua_tonumber(L, 1), lua_tonumber(L, 2)))
        return failure(L, "rain_factor and snow_factor must be finite numbers from 0 through 1");
    if (!s.owner.api.config_int || s.owner.api.config_int(s.owner.api.self, "Policies", precipitation_policy_name, 0) != 1) {
        s.owner.policies->precipitation.release(&s);
        return failure(L, "precipitation policy is off; enable [Policies] precipitation=1 in BSX.Lua.dll.ini");
    }
    s.error = s.owner.policies->precipitation.conflict(&s);
    if (!s.error.empty()) return failure(L, s.error.c_str());
    // Check every declaration even after another script has installed the hooks.
    Walk w(s); uint32_t build = 0; std::uintptr_t unused = 0;
    if (!(w.build(build) && w.address("Weather::GetRainIntensity", unused) &&
          w.address("Weather::GetSnowIntensity", unused) && w.address("WorldSystem::sInstance", unused) &&
          w.value("WorldSystem::RenderManager", unused) && w.value("RenderManager::WeatherState", unused)))
        return w.result(L, 0);
    if (!s.owner.requirements.install_policy) return failure(L, "policy hooks unavailable in this host");
    s.error.clear();
    bool installed = false;
    try {
        installed = s.owner.requirements.install_policy(s.owner.requirements.user, PolicyId::precipitation,
                                                        s.owner.policies, s.error);
    } catch (...) { s.error = "policy hook installation failed"; }
    if (!installed) return failure(L, s.error.empty() ? "policy hook installation failed" : s.error.c_str());
    s.owner.policies->precipitation.publish(&s, s.folder,
        {static_cast<float>(lua_tonumber(L, 1)), static_cast<float>(lua_tonumber(L, 2))});
    lua_pushboolean(L, true); return 1;
}
int reset_precipitation(lua_State* L) {
    auto& s = script(L);
    if (const auto why = policy_access(s)) return failure(L, why);
    if (lua_gettop(L) != 0) return failure(L, "reset_precipitation takes no arguments");
    s.error = s.owner.policies->precipitation.conflict(&s);
    if (!s.error.empty()) return failure(L, s.error.c_str());
    // Reset never installs a hook or needs a live game/context/ID. It also works
    // after an opt-in is revoked, and relinquishes the ownership claim.
    s.owner.policies->precipitation.release(&s);
    lua_pushboolean(L, true); return 1;
}
int weather_call(lua_State* L) { lua_remove(L, 1); return game_weather(L); }
void setup_weather_policy(lua_State* L) {
    lua_newtable(L);
    lua_pushcfunction(L, weather_dust_base_unclamped); lua_setfield(L, -2, "dust_base_unclamped");
    if (script(L).changes_allowed && !script(L).console) {
        lua_pushcfunction(L, scale_precipitation); lua_setfield(L, -2, "scale_precipitation");
        lua_pushcfunction(L, reset_precipitation); lua_setfield(L, -2, "reset_precipitation");
    }
    lua_newtable(L);
    lua_pushcfunction(L, weather_call); lua_setfield(L, -2, "__call");
    lua_pushboolean(L, false); lua_setfield(L, -2, "__metatable");
    lua_setmetatable(L, -2);
}
