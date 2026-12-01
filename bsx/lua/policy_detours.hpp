// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include "policies.hpp"
#include <atomic>
namespace bsx::lua {
struct PrecipitationBinding { Policies& values; WeatherContext context; };
// Published once before the first detour becomes reachable. Production retains
// this binding and its values for process lifetime, including partial install.
extern const PrecipitationBinding* precipitation_binding;
extern std::atomic<float> wind_dust_scale;
}
extern "C" {
extern void* bsx_lua_rain_next;
extern void* bsx_lua_snow_next;
extern void* bsx_lua_dust_next;
float bsx_lua_rain_detour(void*) noexcept(false);
float bsx_lua_snow_detour(void*) noexcept(false);
float bsx_lua_dust_detour(void*) noexcept(false);
float bsx_lua_precipitation_after(void*, float, unsigned) noexcept;
}
