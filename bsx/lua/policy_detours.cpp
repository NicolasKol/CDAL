// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "policy_detours.hpp"
#include <cmath>
namespace bsx::lua {
const PrecipitationBinding* precipitation_binding = nullptr;
std::atomic<float> wind_dust_scale{1.0f};
}
extern "C" {
void* bsx_lua_rain_next = nullptr;
void* bsx_lua_snow_next = nullptr;
void* bsx_lua_dust_next = nullptr;
float bsx_lua_precipitation_after(void* context, float original, unsigned snow) noexcept {
    if (snow == 2u) {
        const float sc = bsx::lua::wind_dust_scale.load(std::memory_order_acquire);
        if (!std::isfinite(sc) || std::fabs(sc - 1.0f) <= 1e-4f) return original;
        if (!std::isfinite(original) || original < 0.0f) return original;
        return original * sc;
    }
    const auto* binding = bsx::lua::precipitation_binding;
    return binding ? bsx::lua::precipitation_result(binding->values.precipitation, binding->context,
                                                   context, original, snow != 0) : original;
}
}
