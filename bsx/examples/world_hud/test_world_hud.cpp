// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Offline test of Native World HUD with fake BSX.Overlay.UI/1 and BSX.World/1 services.
#include "world_hud.cpp"

#include <iostream>
#include <stdexcept>
#include <string>

#define CHECK(expr) do { if (!(expr)) { throw std::runtime_error("line " + std::to_string(__LINE__) + ": " #expr); } } while (false)

namespace {
bool services_enabled = false;
uint64_t next_wid = 1;
uint64_t created_panel = 0;
bool panel_removed = false;
std::string last_status;
std::string last_pos_text, last_hp_text, last_env_text;
float last_hp_frac = -1.0f;
uint64_t heal_wid = 0;
bsx_overlay_ui_action_fn heal_cb = nullptr;
void* heal_user = nullptr;
int64_t queued_heal_delta = 0;
bsx_event_fn sub_fns[32]{};

bsx_result fk_create_panel(void*, const char*, const char*, uint64_t* out) {
    created_panel = 42;
    *out = created_panel;
    return BSX_OK;
}
bsx_result fk_remove_panel(void*, uint64_t pid) {
    CHECK(pid == created_panel);
    panel_removed = true;
    return BSX_OK;
}
bsx_result fk_clear_panel(void*, uint64_t) { return BSX_OK; }
bsx_result fk_add_text(void*, uint64_t, const char*, uint64_t* out) { *out = next_wid++; return BSX_OK; }
bsx_result fk_add_sep(void*, uint64_t, uint64_t* out) { *out = next_wid++; return BSX_OK; }
bsx_result fk_add_same(void*, uint64_t, uint64_t* out) { *out = next_wid++; return BSX_OK; }
bsx_result fk_add_prog(void*, uint64_t, float, const char*, uint64_t* out) { *out = next_wid++; return BSX_OK; }
bsx_result fk_add_btn(void*, uint64_t, const char*, bsx_overlay_ui_action_fn cb, void* u, uint64_t* out) {
    heal_wid = next_wid++;
    heal_cb = cb;
    heal_user = u;
    *out = heal_wid;
    return BSX_OK;
}
bsx_result fk_add_chk(void*, uint64_t, const char*, uint8_t, bsx_overlay_ui_action_fn, void*, uint64_t* out) { *out = next_wid++; return BSX_OK; }
bsx_result fk_add_sld(void*, uint64_t, const char*, float, float, float, bsx_overlay_ui_action_fn, void*, uint64_t* out) { *out = next_wid++; return BSX_OK; }
bsx_result fk_add_cmb(void*, uint64_t, const char*, const char*, int32_t, bsx_overlay_ui_action_fn, void*, uint64_t* out) { *out = next_wid++; return BSX_OK; }
bsx_result fk_add_inp(void*, uint64_t, const char*, const char*, bsx_overlay_ui_action_fn, void*, uint64_t* out) { *out = next_wid++; return BSX_OK; }
bsx_result fk_add_sec(void*, uint64_t, const char*, uint8_t, uint64_t* out) { *out = next_wid++; return BSX_OK; }
bsx_result fk_end_sec(void*, uint64_t, uint64_t* out) { *out = next_wid++; return BSX_OK; }
bsx_result fk_set_text(void*, uint64_t, uint64_t wid, const char* text) {
    if (wid == g_pos_widget) last_pos_text = text ? text : "";
    else if (wid == g_hp_widget) last_hp_text = text ? text : "";
    else if (wid == g_env_widget) last_env_text = text ? text : "";
    return BSX_OK;
}
bsx_result fk_set_value(void*, uint64_t, uint64_t wid, uint8_t, float f, int32_t) {
    if (wid == g_hp_widget) last_hp_frac = f;
    return BSX_OK;
}

bsx_overlay_ui_service_v1 fake_ui{
    sizeof(bsx_overlay_ui_service_v1), 1, nullptr,
    fk_create_panel, fk_remove_panel, fk_clear_panel,
    fk_add_text, fk_add_sep, fk_add_same, fk_add_prog,
    fk_add_btn, fk_add_chk, fk_add_sld, fk_add_cmb, fk_add_inp,
    fk_add_sec, fk_end_sec, fk_set_text, fk_set_value
};

bsx_result fk_player_state(void*, bsx_world_player_state_v1* out, char*, size_t) {
    out->world_ready = 1;
    out->has_position = 1;
    out->position[0] = 100.0; out->position[1] = 20.0; out->position[2] = -30.0;
    out->has_yaw = 1; out->yaw_deg = 90.0;
    out->in_town = 1;
    out->actor_total_count = 16;
    out->has_character_row = 1; out->character_row = 5;
    return BSX_OK;
}
bsx_result fk_read_stat(void*, uint64_t, uint32_t sid, bsx_world_stat_v1* out, char*, size_t) {
    out->stat_id = sid;
    out->current = 150000;
    out->max = 300000;
    return BSX_OK;
}
bsx_result fk_queue_stat_add(void*, uint32_t sid, int64_t delta, char*, size_t) {
    CHECK(sid == 0);
    queued_heal_delta = delta;
    return BSX_OK;
}

bsx_world_service_v1 fake_world{
    sizeof(bsx_world_service_v1), 1, nullptr,
    fk_player_state, nullptr, nullptr, fk_read_stat, fk_queue_stat_add,
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr
};
} // namespace

int main() {
    try {
        const auto* info = bsx_plugin_query();
        CHECK(info && info->min_api_version == 3 && std::string(info->name) == "Native World HUD");

        bsx_interface api{};
        api.struct_size = sizeof(api);
        api.api_version = BSX_API_VERSION;
        api.bsx_version = "0.3.2";
        api.self = reinterpret_cast<bsx_plugin*>(1);
        api.log = [](bsx_plugin*, bsx_log_level, const char*) {};
        api.subscribe = [](bsx_plugin*, uint32_t ev, bsx_event_fn fn, void*) -> bsx_result {
            if (ev < 32) sub_fns[ev] = fn;
            return BSX_OK;
        };
        api.set_status = [](bsx_plugin*, const char* s) { last_status = s ? s : ""; };
        api.get_service = [](const char* name) -> void* {
            if (!services_enabled) return nullptr;
            if (std::strcmp(name, BSX_OVERLAY_UI_SERVICE_V1) == 0) return &fake_ui;
            if (std::strcmp(name, BSX_WORLD_SERVICE_V1) == 0) return &fake_world;
            return nullptr;
        };

        // Loads cleanly even when BSX.Overlay/BSX.Lua services are not yet registered.
        services_enabled = false;
        CHECK(bsx_plugin_load(&api) == 1);
        CHECK(created_panel == 0 && last_status.find("waiting:") != std::string::npos);

        // Resolves services and builds panel on BSX_EVENT_PLUGINS_LOADED.
        services_enabled = true;
        sub_fns[BSX_EVENT_PLUGINS_LOADED](BSX_EVENT_PLUGINS_LOADED, nullptr, nullptr);
        CHECK(created_panel == 42 && heal_cb != nullptr && last_status == "on: overlay panel + world service");

        // Updates HUD widgets on FRAME 1.
        bsx_frame_event fe{sizeof(fe), 1};
        sub_fns[BSX_EVENT_FRAME](BSX_EVENT_FRAME, &fe, nullptr);
        CHECK(last_pos_text.find("100.0") != std::string::npos);
        CHECK(last_hp_text == "HP: 150000 / 300000" && last_hp_frac > 0.49f && last_hp_frac < 0.51f);
        CHECK(last_env_text == "Actors: 16 | Zone: town | Row: 5");

        // Full Heal button action queues exact missing HP delta via BSX.World/1.
        heal_cb(created_panel, heal_wid, BSX_OVERLAY_UI_BUTTON, 0, 0.0f, 0, nullptr, heal_user);
        CHECK(queued_heal_delta == 150000);

        // Clean panel teardown on unload.
        bsx_plugin_unload();
        CHECK(panel_removed);
        std::cout << "PASS world_hud: service binding, FRAME snapshot updates, deferred heal, unload cleanup\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        return 1;
    }
}
