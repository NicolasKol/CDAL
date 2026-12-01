// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// bsx-lua-run: runs BSX Lua scripts offline, without the game, so an author can see a script start,
// get its events and log, before copying it into the game.
//
//   bsx-lua-run <script folder | scripts folder> [--seconds N] [--no-save] [--mock-world] [--fast] [--set Section/Key=value]...
//
// It copies the script folder(s) to a temporary folder (the originals and their data/ stay as they
// are), starts the real BSX Lua host with a stand-in for BSX, sends PLUGINS_LOADED and about 60 FRAME
// events a second, and a save load (SAVE_LOAD, then SAVE_LOADED) after one second.
// Without --mock-world, every CDAL ID is unavailable and Changes/Native approvals are refused.
// With --mock-world, a stand-in game world answers snapshot/gameplay/camera/appearance queries,
// emits WORLD_READY, auto-approves Changes (never Native), and prints a UI panel summary.
// Exit code: 0 when every script ended "on", 1 otherwise, 2 for a bad command line.
#include "../host.hpp"
#include "../filesystem.hpp"
#include <bsx/hotkeys.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {
struct CoSaveReg {
    bsx_cosave_handle handle = 0;
    bsx_cosave_callbacks cb{};
};

struct Offline {
    struct Subscription { uint32_t event; bsx_event_fn fn; void* user; bool active = true; };
    struct Deferred { void (*fn)(void*); void* user; };
    std::vector<std::shared_ptr<Subscription>> subscriptions;
    std::vector<Deferred> deferred;
    std::recursive_mutex gate;
    std::map<std::string, int32_t> settings;
    std::map<std::string, std::string> strings;
    std::map<std::string, void*> services;
    std::vector<CoSaveReg> cosave_regs;
    bsx_cosave_handle next_cosave = 1;
    uint64_t next_hotkey = 1;
    bool world_ready_sent = false;
    static Offline* current;
    static void print(const char* text) { std::printf("%s\n", text); std::fflush(stdout); }
    bsx_interface api{sizeof(bsx_interface), BSX_API_VERSION, "offline", reinterpret_cast<bsx_plugin*>(this), ".",
        [](bsx_plugin*, bsx_log_level level, const char* s) {
            static const char* const names[] = {"debug", "info ", "warn ", "error"};
            std::printf("%s [BSX.Lua] %s\n", names[level <= BSX_LOG_ERROR ? level : 1], s); std::fflush(stdout);
        },
        [](bsx_plugin* p, uint32_t event, bsx_event_fn fn, void* user) {
            auto& self = *reinterpret_cast<Offline*>(p);
            std::lock_guard<std::recursive_mutex> lock(self.gate);
            self.subscriptions.push_back(std::make_shared<Subscription>(Subscription{event, fn, user}));
            return BSX_OK;
        },
        nullptr, nullptr, [](const char*) { return 0; },
        [](bsx_plugin* p, uint32_t event, bsx_event_fn fn) {
            auto& self = *reinterpret_cast<Offline*>(p);
            std::lock_guard<std::recursive_mutex> lock(self.gate);
            const auto before = self.subscriptions.size();
            self.subscriptions.erase(std::remove_if(self.subscriptions.begin(), self.subscriptions.end(), [&](const auto& s) {
                if (s->event != event || s->fn != fn) return false;
                s->active = false; return true;
            }), self.subscriptions.end());
            return before == self.subscriptions.size() ? BSX_E_NOT_FOUND : BSX_OK;
        },
        [](bsx_plugin* p, void (*fn)(void*), void* user) {
            auto& self = *reinterpret_cast<Offline*>(p);
            std::lock_guard<std::recursive_mutex> lock(self.gate);
            self.deferred.push_back({fn, user}); return BSX_OK;
        },
        [](bsx_plugin* p, const char* section, const char* key, int32_t fallback) {
            const auto& all = reinterpret_cast<Offline*>(p)->settings;
            const auto found = all.find(std::string(section ? section : "") + "/" + key);
            return found == all.end() ? fallback : found->second;
        },
        [](bsx_plugin* p, const char* section, const char* key, const char* fallback, char* out, size_t capacity) {
            const auto& all = reinterpret_cast<Offline*>(p)->strings;
            const auto found = all.find(std::string(section ? section : "") + "/" + key);
            const char* text = found == all.end() ? (fallback ? fallback : "") : found->second.c_str();
            const auto length = std::strlen(text);
            if (out && capacity) {
                const auto copied = (std::min)(length, capacity - 1);
                if (copied) std::memcpy(out, text, copied);
                out[copied] = 0;
            }
            return length + 1;
        },
        [](bsx_plugin*, const char* text) { if (text) std::printf("status: %s\n", text); },
        [](bsx_plugin* p, const char* name, void* value) {
            reinterpret_cast<Offline*>(p)->services[name] = value; return BSX_OK;
        },
        [](const char* name) -> void* {
            const auto it = current->services.find(name);
            return it == current->services.end() ? nullptr : it->second;
        }};
    bsx_hotkeys_service_v1 mock_hotkeys{
        sizeof(bsx_hotkeys_service_v1), 1u,
        [](bsx_plugin* p, uint32_t vk, uint32_t, bsx_event_fn, void*, const char*, uint64_t* token) -> bsx_result {
            if (!p || !vk || !token) return BSX_E_ARGS;
            auto& self = *reinterpret_cast<Offline*>(p);
            *token = self.next_hotkey++;
            return BSX_OK;
        },
        [](bsx_plugin* p, uint64_t token) -> bsx_result {
            return (p && token) ? BSX_OK : BSX_E_ARGS;
        }};
    bsx_cosave_service_v1 mock_cosave{
        sizeof(bsx_cosave_service_v1), 1u,
        [](bsx_plugin* owner, const char* name, const bsx_cosave_callbacks* cb, bsx_cosave_handle* out) -> bsx_result {
            if (!owner || !name || !*name || !cb || !out) return BSX_E_ARGS;
            auto& self = *reinterpret_cast<Offline*>(owner);
            const bsx_cosave_handle h = self.next_cosave++;
            self.cosave_regs.push_back({h, *cb});
            *out = h;
            if (self.world_ready_sent && cb->load) {
                bsx_cosave_reader r{sizeof(bsx_cosave_reader), BSX_COSAVE_MISSING, nullptr, 0};
                cb->load(cb->user, &r);
            }
            return BSX_OK;
        },
        [](bsx_plugin* owner, bsx_cosave_handle handle) -> bsx_result {
            if (!owner || !handle) return BSX_E_ARGS;
            auto& self = *reinterpret_cast<Offline*>(owner);
            const auto before = self.cosave_regs.size();
            self.cosave_regs.erase(
                std::remove_if(self.cosave_regs.begin(), self.cosave_regs.end(),
                               [&](const CoSaveReg& r) { return r.handle == handle; }),
                self.cosave_regs.end());
            return before == self.cosave_regs.size() ? BSX_E_NOT_FOUND : BSX_OK;
        },
        [](bsx_plugin* owner, bsx_cosave_handle handle) -> int {
            if (!owner || !handle) return 0;
            const auto& self = *reinterpret_cast<Offline*>(owner);
            if (!self.world_ready_sent) return 0;
            for (const auto& r : self.cosave_regs) {
                if (r.handle == handle) return 1;
            }
            return 0;
        }};
    Offline() { current = this; }
    ~Offline() { current = nullptr; }
    void enable_mock_services() {
        services[BSX_HOTKEYS_SERVICE] = &mock_hotkeys;
        services[BSX_COSAVE_SERVICE] = &mock_cosave;
    }
    void notify_cosave_world_ready() {
        world_ready_sent = true;
        auto regs = cosave_regs;
        bsx_cosave_reader reader{sizeof(bsx_cosave_reader), BSX_COSAVE_MISSING, nullptr, 0};
        for (const auto& reg : regs) {
            if (reg.cb.load) reg.cb.load(reg.cb.user, &reader);
        }
    }
    void send(uint32_t event, const void* data = nullptr) {
        std::vector<std::shared_ptr<Subscription>> snapshot;
        std::vector<Deferred> work;
        {
            std::lock_guard<std::recursive_mutex> lock(gate);
            snapshot = subscriptions;
            if (event == BSX_EVENT_FRAME) work.swap(deferred);
        }
        for (const auto& w : work) w.fn(w.user);
        for (const auto& s : snapshot) if (s->active && s->event == event) s->fn(event, data, s->user);
    }
};
Offline* Offline::current = nullptr;

// No game: every ID is unavailable, with a reason that says so.
std::string no_ids(void*, const std::vector<std::string>& names) {
    return names.empty() ? std::string() : names.front() + " (offline run: no game)";
}
bsx::lua::Address no_address(void*, std::string_view) { return {0, "offline run: no game"}; }
bsx::lua::Value no_value(void*, std::string_view) { return {false, 0, "offline run: no game"}; }

struct MockWorld {
    bsx::lua::WorldSnapshot world;
    bsx::lua::MapMarkerSnapshot marker{true, -10450.0f, 612.0f, -4350.0f, 1u, 10u};
    bsx::lua::TargetSnapshot target{1002u, 1u, 10u, true};
    float time_scale = 1.0f;
    bool interact_hold_active = false;
    float interact_hold_seconds = 0.0f;
    float durability_wear = 1.0f;
    int32_t gather_mult = 1;
    float damage_dealt = 1.0f;
    float damage_taken = 1.0f;
    float skill_xp_mult = 1.0f;
    bool ammo_saving = false;
    int32_t infinite_items = 0;
    float stamina_cost_scale = 1.0f;
    float mp_cost_scale = 1.0f;
    bool flight_freedom = false;
    bool no_timewrap_cooldown = false;
    float parry_window_scale = 1.0f;
    bool menu_time_scale_active = false;
    float menu_time_scale = 0.3f;
    bool camera_fov_active = false;
    float camera_fov = 60.0f;
    bool free_fly = false;
    float fly_speed = 25.0f;
    float move_speed = 1.0f;
    float jump_scale = 1.0f;
    bool game_speed_active = false;
    float game_speed = 1.0f;
    bool stealth = false;
    bool no_wanted = false;
    float shop_price_scale = 1.0f;
    float camera_roll_deg = 0.0f;
    bool free_cam = false;
    float free_cam_speed = 20.0f;
    float cam_x = -10502.1f, cam_y = 614.2f, cam_z = -4375.7f;
    bsx::lua::CameraDofConfig dof{false, false, 5.0f, 35.0f, 2.8f, 4.0f, true, false, 5.0f, 35.0f, 2.8f, 4.0f};
    float map_zoom = 1.0f;
    float map_zoom_scale = 1.0f;
    float craft_cost_scale = 1.0f;
    float item_cooldown_scale = 1.0f;
    float loot_drop_scale = 1.0f;
    std::vector<bsx::lua::ActiveBuffEntry> active_buffs{
        {2u, 0xFFFFu, 0u, 1, false, "Buff_Test", 1001u},
    };
    float attack_speed_scale = 1.0f;
    float move_speed_stat_scale = 1.0f;
    float action_speed_scale = 1.0f;
    float knockback_scale = 1.0f;
    float life_steal = 0.0f;
    float groggy_scale = 1.0f;
    float hp_regen_scale = 1.0f;
    float stamina_regen_scale = 1.0f;
    float mp_regen_scale = 1.0f;
    bool no_fall_damage = false;
    float day_speed = 1.0f;
    bool fast_travel_anywhere = false;
    bool res_scale_active = false;
    float res_scale = 1.0f;
    std::map<uint32_t, int64_t> stat_bonuses;
    uint32_t next_buff_uid = 1002u;
    int32_t groggy_stacks = 0;
    std::vector<uint64_t> audio_objects{100ULL, 200ULL};
    uint32_t next_audio_playing_id = 1u;
    bsx::lua::UiStateSnapshot ui_state{true, false, false, false, 1.0f, 1u};
    std::vector<bsx::lua::AudioCatalogEntry> audio_catalog{
        {1001u, "Play_Magic_Fire_Cast"},
        {1002u, "Play_Magic_Fire_Impact"},
        {1003u, "Play_Magic_Fire_Loop"},
        {1004u, "Play_Magic_Frost_Cast"},
        {1005u, "Play_Magic_Frost_Impact"},
        {1006u, "Play_Magic_Lightning_Cast"},
        {1007u, "Play_Magic_Lightning_Impact"},
        {1008u, "Play_Magic_Wind_Cast"},
        {1009u, "Play_Magic_Heal_Cast"},
        {1010u, "Play_Weapon_Sword_Hit_Fire"},
        {1011u, "Play_Explosion_Meteor_Impact"},
    };
    std::vector<bsx::lua::AudioObservedEvent> audio_observed{
        {1001u, "Play_Magic_Fire_Cast", 100ULL, 2u},
    };
    std::vector<bsx::lua::QuestStatusEntry> quests{
        {1001u, true, 0u, 2u, true, false, 0ULL, "Q001_Prologue", "Awakening"},
        {1002u, true, 1u, 5u, true, true, 123456ULL, "Q002_Arrival", "First Camp"},
    };
    std::vector<bsx::lua::SubLevelEntry> sublevels{
        {101u, 3, true, 1, 10},
    };
    std::vector<bsx::lua::EquippedItemDyes> equipped_dyes{
        {0u, 1981u, {{0xFF336699u, 0u, 0u, {10u, 20u, 30u, 0u, 0u, 0u}}}},
    };
    std::vector<bsx::lua::VisualEquipSlotEntry> visual_items{
        {0u, {{1981u, 0u}}},
    };
    std::vector<bsx::lua::AppearancePartEntry> parts{
        {101u, "Hair", -1, 1.0f},
        {102u, "Cape", -1, 1.0f},
        {103u, "Helmet", -1, 1.0f},
        {104u, "Armor", -1, 1.0f},
        {105u, "Gloves", -1, 1.0f},
        {106u, "Boots", -1, 1.0f},
    };
    bsx::lua::CustomizationRecord customization{true, {{1u, 3u}, {2u, 1u}}, {{7u, 2u}}};
    std::vector<std::string> observed_panels{"InventoryEquipmentPanel", "WorldMapView", "SkillTreePanel"};
    std::map<uint16_t, std::pair<int64_t, uint16_t>> item_tweaks{
        {1980u, {10, 100}},
        {1981u, {1, 120}},
    };
    std::map<uint16_t, std::array<int64_t, 3>> item_cooldowns{
        {1980u, {5000, 5000, 5000}},
        {1981u, {12000, 12000, 12000}},
    };
    std::map<uint16_t, bsx::lua::StoreTweakFields> store_tweaks{
        {1u, {true, 100, true, 10, true, 10, true, false, true, false, true, 1, true, 6}},
    };
    std::map<uint16_t, bsx::lua::BuffTweakFields> buff_tweaks{
        {1u, {true, 1, true, 5, true, false}},
    };
    std::map<uint16_t, bsx::lua::CraftToolTweakFields> craft_tool_tweaks{
        {1u, {true, false, true, 1980u}},
    };
    std::map<uint16_t, bsx::lua::RecipeTweakFields> recipe_tweaks{
        {1u, {true, 1u, true, 0u, true, true, true, 1.0f, {4, 2}}},
    };
    int32_t catch_quantity_scale = 1;
    int32_t fish_catch_mult = 1;
    int32_t bug_catch_mult = 1;
    float trap_chance_scale = 1.0f;
    float parry_range_scale = 1.0f;
    float wind_scale = 1.0f;
    float conquest_gauge_scale = 1.0f;
    float boss_rush_limit_scale = 1.0f;
    bool pet_loose_loot_blocked = false;
    bool pet_body_loot_blocked = false;
    bool dragon_anywhere = false;
    bool mount_display_stamina_lock = false;
    bool ignore_wanted_surcharge = false;
    bool minigame_ban_bypass = false;
    bool trails_enabled = true;
    uint32_t minigame_ban_days = 1;
    std::map<uint16_t, int32_t> sublevel_max_levels{{101u, 10}, {0u, 5}};
    std::map<uint16_t, float> character_scales{{77u, 1.0f}, {0u, 1.0f}};
    std::vector<bsx::lua::DyeColorGroupEntry> dye_groups{
        {0u, 10u, "DyeGroup_Basic", false, 8u},
    };
    std::vector<bsx::lua::DyeTexturePaletteEntry> dye_palettes{
        {0u, 100u, "Palette_Cloth", false, 0u, 4u},
    };
    std::vector<bsx::lua::ObservedPetEntry> observed_pets{
        {88001ULL, 2001u, "summon"},
    };
    uint32_t enabled_w21_mask = 0;
    std::vector<bsx::lua::Wave21EventRecord> wave21_queue;
    bool cap_kb = false, cap_mouse = false, cap_cam = false;
    bool weapon_out = false;

    struct MockVfxItem {
        uint64_t id = 0;
        std::string path;
        std::uintptr_t attach_actor = 0;
        std::string bone;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float offset_x = 0.0f, offset_y = 0.0f, offset_z = 0.0f;
        float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
        float scale = 1.0f;
        float scale_x = 1.0f, scale_y = 1.0f, scale_z = 1.0f;
        bool has_duration = false;
        float remaining = 0.0f;
        float age = 0.0f;
        float duration = 2.5f;
        float rate = 1.0f;
        bool looping = false;
        bool paused = false;
        bool pure_gpu = false;
        uint32_t emitter_count = 2;
        uint32_t gpu_emitter_count = 0;
        std::uintptr_t target_actor = 0;
        std::string target_bone;
    };
    uint64_t next_vfx_id = 1;
    std::vector<MockVfxItem> active_vfx;
    std::vector<bsx::lua::VfxCatalogEntry> vfx_catalog{
        {101u, "effect/magic/fireball_loop.level.effect", "level"},
        {102u, "effect/magic/fireball_hit.action.effect", "action"},
        {103u, "effect/magic/ice_frost_nova.action.effect", "action"},
        {104u, "effect/magic/lightning_arc.action.effect", "action"},
        {105u, "effect/magic/shadow_vortex.level.effect", "level"},
        {106u, "effect/magic/holy_shield_aura.level.effect", "level"},
        {107u, "effect/weapon/fire_blade_aura.level.effect", "level"},
        {108u, "effect/wind/tornado_burst.action.effect", "action"},
        {109u, "effect/gpu/pure_gpu_embers.system.effect", "system"},
    };

    static bool is_pure_gpu_effect_path(std::string_view p) {
        return p == "effect/gpu/pure_gpu_embers.system.effect" || p.find("pure_gpu") != std::string_view::npos;
    }

    MockWorld() {
        world.sequence = 1;
        world.controlled = 0x1001;
        world.controlled_key = 1001u;
        world.total_count = 3;
        world.has_controlled_dead = true;
        world.controlled_dead = false;
        world.has_cutscene = true;
        world.in_cutscene = false;
        world.has_controlled_character_row = true;
        world.controlled_character_row = 77;
        world.has_controlled_character_name = true;
        world.controlled_character_name = "Hero_Kliff";
        world.has_controlled_display_name = true;
        world.controlled_display_name = "Kliff";
        world.has_controlled_faction = true;
        world.controlled_faction = 1;
        world.has_in_safe_zone = true;
        world.in_safe_zone = true;
        world.has_in_town = true;
        world.in_town = false;
        world.has_weather_mask = true;
        world.weather_mask = 0;
        world.has_weapon_out = true;
        world.weapon_out = false;

        bsx::lua::SnapshotActor a0{};
        a0.address = 0x1001; a0.key = 1001u; a0.controlled = true; a0.kind = 1;
        a0.has_dead = true; a0.dead = false;
        a0.has_position = true; a0.position[0] = -10500.0; a0.position[1] = 612.0; a0.position[2] = -4375.0;
        a0.has_yaw = true; a0.yaw_deg = 90.0;
        a0.has_character_row = true; a0.character_row = 77;
        a0.has_character_name = true; a0.character_name = "Hero_Kliff";
        a0.has_display_name = true; a0.display_name = "Kliff";
        a0.has_faction = true; a0.faction = 1;

        bsx::lua::SnapshotActor a1{};
        a1.address = 0x1002; a1.key = 1002u; a1.controlled = false; a1.kind = 1;
        a1.has_dead = true; a1.dead = false;
        a1.has_position = true; a1.position[0] = -10490.0; a1.position[1] = 612.0; a1.position[2] = -4370.0;
        a1.has_yaw = true; a1.yaw_deg = 180.0;
        a1.has_character_row = true; a1.character_row = 10;
        a1.has_character_name = true; a1.character_name = "Npc_Guard";
        a1.has_display_name = true; a1.display_name = "Guard";

        bsx::lua::SnapshotActor a2{};
        a2.address = 0x1003; a2.key = 1003u; a2.controlled = false; a2.kind = 1;
        a2.has_dead = true; a2.dead = false;
        a2.has_position = true; a2.position[0] = -10485.0; a2.position[1] = 612.0; a2.position[2] = -4360.0;
        a2.has_yaw = true; a2.yaw_deg = 270.0;
        a2.has_character_row = true; a2.character_row = 12;
        a2.has_character_name = true; a2.character_name = "Npc_Merchant";
        a2.has_display_name = true; a2.display_name = "Merchant";

        world.actors = {a0, a1, a2};
    }

    bsx::lua::Requirements requirements() {
        bsx::lua::Requirements r;
        r.user = this;
        r.require_ids = [](void*, const std::vector<std::string>&) -> std::string { return {}; };
        r.address = [](void*, std::string_view) -> bsx::lua::Address {
            return {0, "mock world: raw memory unavailable offline"};
        };
        r.value = [](void*, std::string_view) -> bsx::lua::Value {
            return {false, 0, "mock world: raw offsets unavailable offline"};
        };
        r.exact_build = [](void*) -> uint32_t { return 3732u; };
        r.install_snapshot = [](void*, std::string&) -> bool { return true; };
        r.snapshot_world = [](void* p, uint32_t max_actors, bsx::lua::WorldSnapshot& out, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            ++m.world.sequence;
            m.world.has_weapon_out = true;
            m.world.weapon_out = m.weapon_out;
            out = m.world;
            if (out.actors.size() > max_actors) out.actors.resize(max_actors);
            return true;
        };
        r.snapshot_stat = [](void*, std::uintptr_t, uint32_t stat_id, bsx::lua::StatSnapshot& out, std::string&) -> bool {
            out = {};
            out.stat_id = stat_id;
            if (stat_id == 0) { out.current = 4500; out.stored = 4500; out.base_max = 5000; out.max = 5000; }
            else if (stat_id == 25) { out.current = 800; out.stored = 800; out.base_max = 1000; out.max = 1000; }
            else if (stat_id == 26) { out.current = 300; out.stored = 300; out.base_max = 400; out.max = 400; }
            else { out.current = 100; out.stored = 100; out.base_max = 100; out.max = 100; }
            return true;
        };
        r.read_map_marker = [](void* p, bsx::lua::MapMarkerSnapshot& out, std::string&) -> bool {
            out = static_cast<MockWorld*>(p)->marker;
            return true;
        };
        r.reset_map_marker = [](void* p) {
            static_cast<MockWorld*>(p)->marker.valid = false;
        };
        r.read_target = [](void* p, bsx::lua::TargetSnapshot& out, std::string&) -> bool {
            out = static_cast<MockWorld*>(p)->target;
            return true;
        };
        r.install_server_queue = [](void*, std::string&) -> bool { return true; };
        r.queue_stat_add = [](void*, uint32_t, int64_t, std::string&) -> bool { return true; };
        r.queue_actor_stat_add = [](void*, uint32_t, uint32_t, int64_t, std::string&) -> bool { return true; };
        r.queue_equip = [](void*, uint16_t, uint16_t, uint16_t, std::string&) -> bool { return true; };
        r.queue_unequip = [](void*, uint16_t, std::string&) -> bool { return true; };
        r.queue_inventory_add = [](void*, uint16_t, int64_t, std::string&) -> bool { return true; };
        r.queue_inventory_remove = [](void*, uint16_t, int16_t, int64_t, std::string&) -> bool { return true; };
        r.queue_set_time = [](void*, uint8_t, uint8_t, uint8_t, bool, std::string&) -> bool { return true; };
        r.queue_set_weather = [](void*, float, float, float, float, float, float, float, std::string&) -> bool { return true; };
        r.queue_reset_weather = [](void*, std::string&) -> bool { return true; };
        r.queue_teleport = [](void* p, float x, float y, float z, bool has_yaw, float yaw_deg, bool, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            if (!m.world.actors.empty()) {
                m.world.actors[0].position[0] = x;
                m.world.actors[0].position[1] = y;
                m.world.actors[0].position[2] = z;
                if (has_yaw) m.world.actors[0].yaw_deg = yaw_deg;
            }
            return true;
        };
        r.set_time_scale = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->time_scale = s; return true;
        };
        r.get_time_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->time_scale; };
        r.set_interact_hold = [](void* p, bool active, float sec, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            m.interact_hold_active = active;
            m.interact_hold_seconds = active ? sec : 0.0f;
            return true;
        };
        r.get_interact_hold = [](void* p, float& sec) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            if (!m.interact_hold_active) return false;
            sec = m.interact_hold_seconds; return true;
        };
        r.set_durability_wear = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->durability_wear = s; return true;
        };
        r.get_durability_wear = [](void* p) -> float { return static_cast<MockWorld*>(p)->durability_wear; };
        r.set_gather_multiplier = [](void* p, int32_t v, std::string&) -> bool {
            static_cast<MockWorld*>(p)->gather_mult = v; return true;
        };
        r.get_gather_multiplier = [](void* p) -> int32_t { return static_cast<MockWorld*>(p)->gather_mult; };
        r.set_damage_dealt = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->damage_dealt = s; return true;
        };
        r.get_damage_dealt = [](void* p) -> float { return static_cast<MockWorld*>(p)->damage_dealt; };
        r.set_damage_taken = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->damage_taken = s; return true;
        };
        r.get_damage_taken = [](void* p) -> float { return static_cast<MockWorld*>(p)->damage_taken; };
        r.set_skill_xp_multiplier = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->skill_xp_mult = s; return true;
        };
        r.get_skill_xp_multiplier = [](void* p) -> float { return static_cast<MockWorld*>(p)->skill_xp_mult; };
        r.set_ammo_saving = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->ammo_saving = en; return true;
        };
        r.get_ammo_saving = [](void* p) -> bool { return static_cast<MockWorld*>(p)->ammo_saving; };
        r.set_infinite_items = [](void* p, int32_t mode, std::string&) -> bool {
            static_cast<MockWorld*>(p)->infinite_items = mode; return true;
        };
        r.get_infinite_items = [](void* p) -> int32_t { return static_cast<MockWorld*>(p)->infinite_items; };
        r.set_stamina_cost_scale = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->stamina_cost_scale = s; return true;
        };
        r.get_stamina_cost_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->stamina_cost_scale; };
        r.set_mp_cost_scale = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->mp_cost_scale = s; return true;
        };
        r.get_mp_cost_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->mp_cost_scale; };
        r.set_flight_freedom = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->flight_freedom = en; return true;
        };
        r.get_flight_freedom = [](void* p) -> bool { return static_cast<MockWorld*>(p)->flight_freedom; };
        r.set_no_timewrap_cooldown = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->no_timewrap_cooldown = en; return true;
        };
        r.get_no_timewrap_cooldown = [](void* p) -> bool { return static_cast<MockWorld*>(p)->no_timewrap_cooldown; };
        r.set_parry_window_scale = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->parry_window_scale = s; return true;
        };
        r.get_parry_window_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->parry_window_scale; };
        r.set_menu_time_scale = [](void* p, bool active, float s, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            m.menu_time_scale_active = active;
            m.menu_time_scale = active ? s : 0.3f;
            return true;
        };
        r.get_menu_time_scale = [](void* p, float& s) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            if (!m.menu_time_scale_active) return false;
            s = m.menu_time_scale; return true;
        };
        r.set_camera_fov = [](void* p, bool active, float deg, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            m.camera_fov_active = active;
            m.camera_fov = active ? deg : 60.0f;
            return true;
        };
        r.get_camera_fov = [](void* p, float& deg) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            if (!m.camera_fov_active) return false;
            deg = m.camera_fov; return true;
        };
        r.set_free_fly = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->free_fly = en; return true;
        };
        r.get_free_fly = [](void* p) -> bool { return static_cast<MockWorld*>(p)->free_fly; };
        r.set_fly_speed = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->fly_speed = s; return true;
        };
        r.get_fly_speed = [](void* p) -> float { return static_cast<MockWorld*>(p)->fly_speed; };
        r.set_move_speed = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->move_speed = s; return true;
        };
        r.get_move_speed = [](void* p) -> float { return static_cast<MockWorld*>(p)->move_speed; };
        r.set_jump_scale = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->jump_scale = s; return true;
        };
        r.get_jump_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->jump_scale; };
        r.set_game_speed = [](void* p, bool active, float s, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            m.game_speed_active = active;
            m.game_speed = active ? s : 1.0f;
            return true;
        };
        r.get_game_speed = [](void* p, float& s) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            if (!m.game_speed_active) return false;
            s = m.game_speed; return true;
        };
        r.set_stealth = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->stealth = en; return true;
        };
        r.get_stealth = [](void* p) -> bool { return static_cast<MockWorld*>(p)->stealth; };
        r.set_no_wanted = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->no_wanted = en; return true;
        };
        r.get_no_wanted = [](void* p) -> bool { return static_cast<MockWorld*>(p)->no_wanted; };
        r.set_shop_price_scale = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->shop_price_scale = s; return true;
        };
        r.get_shop_price_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->shop_price_scale; };
        r.get_camera_pose = [](void* p, bsx::lua::CameraPoseSnapshot& out, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            const double tan_y = std::tan((static_cast<double>(m.camera_fov) * 3.14159265358979323846 / 180.0) * 0.5);
            const float proj_y = (tan_y > 1e-4) ? static_cast<float>(1.0 / tan_y) : 1.732f;
            const float proj_x = proj_y / (16.0f / 9.0f);
            out = bsx::lua::CameraPoseSnapshot{
                true, m.cam_x, m.cam_y, m.cam_z,
                0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
                m.camera_fov, m.camera_roll_deg, true, proj_x, proj_y};
            return true;
        };
        r.set_camera_roll = [](void* p, float deg, std::string&) -> bool {
            static_cast<MockWorld*>(p)->camera_roll_deg = deg; return true;
        };
        r.get_camera_roll = [](void* p) -> float { return static_cast<MockWorld*>(p)->camera_roll_deg; };
        r.set_free_cam = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->free_cam = en; return true;
        };
        r.get_free_cam = [](void* p) -> bool { return static_cast<MockWorld*>(p)->free_cam; };
        r.set_free_cam_speed = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->free_cam_speed = s; return true;
        };
        r.get_free_cam_speed = [](void* p) -> float { return static_cast<MockWorld*>(p)->free_cam_speed; };
        r.set_free_cam_pos = [](void* p, float x, float y, float z, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            m.cam_x = x; m.cam_y = y; m.cam_z = z;
            return true;
        };
        r.set_camera_dof = [](void* p, bool ov, bool en, float focus, float focal, float ap, float bokeh, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            m.dof.override_active = ov;
            if (ov) {
                m.dof.enabled = en; m.dof.focus_distance = focus; m.dof.focal_length = focal;
                m.dof.aperture = ap; m.dof.bokeh_size = bokeh;
            }
            return true;
        };
        r.get_camera_dof = [](void* p, bsx::lua::CameraDofConfig& out) -> bool {
            out = static_cast<MockWorld*>(p)->dof; return true;
        };
        r.query_ground_height = [](void*, float x, float z, float& out_y, std::string&) -> bool {
            out_y = 610.7f + 0.001f * (x - z); return true;
        };
        r.query_raycast = [](void* p, float max_dist, bsx::lua::RaycastHit& out, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            const float d = (std::min)(max_dist, 24.0f);
            out = bsx::lua::RaycastHit{true, m.cam_x, m.cam_y - 2.0f, m.cam_z + d, d};
            return true;
        };
        r.query_raycast_segment = [](void* p, float x1, float y1, float z1, float x2, float y2, float z2,
                                     uint32_t layer_mask, bsx::lua::RaycastSegmentResult& out, std::string& err) -> bool {
            out = bsx::lua::RaycastSegmentResult{};
            if (!std::isfinite(x1) || !std::isfinite(y1) || !std::isfinite(z1) ||
                !std::isfinite(x2) || !std::isfinite(y2) || !std::isfinite(z2)) {
                err = "raycast segment coordinates must be finite";
                return false;
            }
            if (layer_mask >= 0x200u) {
                err = "raycast layer_mask must be < 0x200";
                return false;
            }
            double dx = static_cast<double>(x2) - static_cast<double>(x1);
            double dy = static_cast<double>(y2) - static_cast<double>(y1);
            double dz = static_cast<double>(z2) - static_cast<double>(z1);
            double seg_len = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (!std::isfinite(seg_len) || seg_len <= 1e-4) {
                err = "raycast segment length must exceed 1e-4";
                return false;
            }
            if (seg_len > 1000.0) {
                const double scale = 1000.0 / seg_len;
                dx *= scale;
                dy *= scale;
                dz *= scale;
                seg_len = 1000.0;
            }
            const uint32_t eff_mask = (layer_mask == 0u) ? 0x55u : layer_mask;
            double best_t = 2.0;
            double best_nx = 0.0, best_ny = 0.0, best_nz = 0.0;
            uint32_t best_actor_key = 0;
            bool best_hit = false;

            const auto try_hit = [&](double t, double nx, double ny, double nz, uint32_t actor_key) {
                if (t >= 0.0 && t <= 1.0 && t < best_t) {
                    best_t = t;
                    best_nx = nx;
                    best_ny = ny;
                    best_nz = nz;
                    best_actor_key = actor_key;
                    best_hit = true;
                }
            };
            const auto intersect_aabb = [&](const double bmin[3], const double bmax[3]) {
                const double orig[3] = {x1, y1, z1};
                const double dir[3] = {dx, dy, dz};
                double t_min = -1.0e30;
                double t_max = 1.0e30;
                int hit_axis = -1;
                double hit_sign = 0.0;
                for (int i = 0; i < 3; ++i) {
                    if (std::abs(dir[i]) < 1e-9) {
                        if (orig[i] < bmin[i] || orig[i] > bmax[i]) return;
                    } else {
                        double t1 = (bmin[i] - orig[i]) / dir[i];
                        double t2 = (bmax[i] - orig[i]) / dir[i];
                        double s = -1.0;
                        if (t1 > t2) {
                            std::swap(t1, t2);
                            s = -s;
                        }
                        if (t1 > t_min) {
                            t_min = t1;
                            hit_axis = i;
                            hit_sign = s;
                        }
                        if (t2 < t_max) t_max = t2;
                        if (t_min > t_max) return;
                    }
                }
                if (hit_axis >= 0 && t_min >= 0.0 && t_min <= 1.0) {
                    double n[3] = {0.0, 0.0, 0.0};
                    n[hit_axis] = hit_sign;
                    try_hit(t_min, n[0], n[1], n[2], 0u);
                }
            };

            if ((eff_mask & 0x01u) != 0u) {
                // Global ground plane y = 0.0
                if (std::abs(dy) > 1e-8 && std::abs(static_cast<double>(y1)) > 1e-6) {
                    const double t = (0.0 - static_cast<double>(y1)) / dy;
                    if (t >= 0.0 && t <= 1.0) {
                        try_hit(t, 0.0, (y1 > 0.0f ? 1.0 : -1.0), 0.0, 0u);
                    }
                }
                // Player-zone terrain slab (top y = 612.0)
                const double terrain_min[3] = {-10600.0, 608.0, -4450.0};
                const double terrain_max[3] = {-10400.0, 612.0, -4300.0};
                intersect_aabb(terrain_min, terrain_max);
                // Player-zone wall/shield ahead (+Z) at z = -4356
                const double pwall_min[3] = {-10506.0, 612.0, -4356.0};
                const double pwall_max[3] = {-10496.0, 618.0, -4354.0};
                intersect_aabb(pwall_min, pwall_max);
                // Origin-zone wall at x = 18
                const double owall_min[3] = {18.0, 0.0, -5.0};
                const double owall_max[3] = {20.0, 6.0, 5.0};
                intersect_aabb(owall_min, owall_max);
            }

            if ((eff_mask & 0x04u) != 0u) {
                const auto& m = *static_cast<MockWorld*>(p);
                constexpr double kActorRadius = 0.9;
                const double a_coef = dx * dx + dy * dy + dz * dz;
                for (const auto& actor : m.world.actors) {
                    if (!actor.has_position || actor.controlled) continue;
                    const double cx = actor.position[0];
                    const double cy = actor.position[1] + 1.0;
                    const double cz = actor.position[2];
                    const double ocx = static_cast<double>(x1) - cx;
                    const double ocy = static_cast<double>(y1) - cy;
                    const double ocz = static_cast<double>(z1) - cz;
                    const double b_coef = 2.0 * (ocx * dx + ocy * dy + ocz * dz);
                    const double c_coef = ocx * ocx + ocy * ocy + ocz * ocz - kActorRadius * kActorRadius;
                    if (c_coef <= 0.0) continue; // ignore if starting inside sphere
                    const double disc = b_coef * b_coef - 4.0 * a_coef * c_coef;
                    if (disc < 0.0) continue;
                    const double t = (-b_coef - std::sqrt(disc)) / (2.0 * a_coef);
                    if (t >= 0.0 && t <= 1.0) {
                        const double hx = static_cast<double>(x1) + dx * t;
                        const double hy = static_cast<double>(y1) + dy * t;
                        const double hz = static_cast<double>(z1) + dz * t;
                        try_hit(t, (hx - cx) / kActorRadius, (hy - cy) / kActorRadius, (hz - cz) / kActorRadius, actor.key);
                    }
                }
            }

            if (best_hit) {
                out.hit = true;
                out.x = static_cast<float>(static_cast<double>(x1) + dx * best_t);
                out.y = static_cast<float>(static_cast<double>(y1) + dy * best_t);
                out.z = static_cast<float>(static_cast<double>(z1) + dz * best_t);
                out.nx = static_cast<float>(best_nx);
                out.ny = static_cast<float>(best_ny);
                out.nz = static_cast<float>(best_nz);
                out.distance = static_cast<float>(best_t * seg_len);
                out.fraction = static_cast<float>(best_t);
                out.actor_key = best_actor_key;
            }
            return true;
        };
        r.get_map_zoom = [](void* p, float& out_zoom, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            out_zoom = m.map_zoom * m.map_zoom_scale; return true;
        };
        r.set_map_zoom_scale = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->map_zoom_scale = s; return true;
        };
        r.get_map_zoom_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->map_zoom_scale; };
        r.set_craft_cost_scale = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->craft_cost_scale = s; return true;
        };
        r.get_craft_cost_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->craft_cost_scale; };
        r.get_appearance_parts = [](void* p, std::vector<bsx::lua::AppearancePartEntry>& out, std::string&) -> bool {
            out = static_cast<MockWorld*>(p)->parts; return true;
        };
        r.set_part_visibility = [](void* p, uint32_t key, int8_t mode, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            for (auto& pt : m.parts) {
                if (pt.key == key) { pt.override_mode = mode; return true; }
            }
            m.parts.push_back({key, {}, mode, -1.0f});
            return true;
        };
        r.clear_part_overrides = [](void* p, std::string&) -> bool {
            for (auto& pt : static_cast<MockWorld*>(p)->parts) pt.override_mode = -1;
            return true;
        };
        r.get_customization_state = [](void* p, bsx::lua::CustomizationRecord& out, std::string&) -> bool {
            out = static_cast<MockWorld*>(p)->customization; return true;
        };
        r.queue_open_ui_panel = [](void*, std::string_view, std::string&) -> bool { return true; };
        r.queue_close_ui_panel = [](void*, std::string_view, std::string&) -> bool { return true; };
        r.get_observed_ui_panels = [](void* p, std::vector<std::string>& out) -> bool {
            out = static_cast<MockWorld*>(p)->observed_panels; return true;
        };
        r.read_item_tweak = [](void* p, uint16_t row, int64_t& max_stack, uint16_t& max_dur, std::string& err) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            const auto it = m.item_tweaks.find(row);
            if (it == m.item_tweaks.end()) { err = "mock row not found"; return false; }
            max_stack = it->second.first;
            max_dur = it->second.second;
            return true;
        };
        r.write_item_tweak = [](void* p, uint16_t row, bool ss, int64_t s, bool sd, uint16_t d, std::string&) -> bool {
            auto& entry = static_cast<MockWorld*>(p)->item_tweaks[row];
            if (entry.first == 0) entry = {10, 100};
            if (ss) entry.first = s;
            if (sd) entry.second = d;
            return true;
        };
        r.read_item_cooldown = [](void* p, uint16_t row, int64_t out_t[3], int64_t& out_ms, std::string& err) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            const auto it = m.item_cooldowns.find(row);
            if (it == m.item_cooldowns.end()) { err = "mock row has no cooldown storage"; return false; }
            for (int k = 0; k < 3; ++k) out_t[k] = it->second[k];
            out_ms = it->second[0];
            return true;
        };
        r.write_item_cooldown = [](void* p, uint16_t row, const int64_t t[3], std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            m.item_cooldowns[row] = {t[0], t[1], t[2]};
            return true;
        };
        r.search_table = [](void* p, bsx::lua::DataTableKind kind, std::string_view q, std::size_t lim,
                            uint32_t cursor, std::vector<bsx::lua::TableRowHit>& out,
                            uint32_t& next_cursor, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            out.clear();
            next_cursor = 0;
            if (lim == 0) lim = 50;
            std::vector<bsx::lua::TableRowHit> rows;
            if (kind == bsx::lua::DataTableKind::Characters) {
                bsx::lua::TableRowHit h; h.row = 77; h.key = 77; h.internal_name = "Hero_Kliff"; h.display_name = "Kliff";
                h.has_is_farm_animal = true; h.is_farm_animal = false; h.has_status_group_row = true; h.status_group_row = 1;
                rows.push_back(h);
            } else if (kind == bsx::lua::DataTableKind::Skills) {
                bsx::lua::TableRowHit h; h.row = 1; h.key = 101; h.internal_name = "Slash_Basic";
                h.has_apply_type = true; h.apply_type = 0;
                rows.push_back(h);
            } else if (kind == bsx::lua::DataTableKind::Buffs) {
                for (const auto& [br, bf] : m.buff_tweaks) {
                    bsx::lua::TableRowHit h; h.row = br; h.key = br; h.internal_name = "Buff_Test";
                    h.has_min_level = true; h.min_level = bf.min_level;
                    h.has_max_level = true; h.max_level = bf.max_level;
                    h.has_use_global_timer = true; h.use_global_timer = bf.use_global_timer;
                    rows.push_back(h);
                }
            } else if (kind == bsx::lua::DataTableKind::Quests) {
                bsx::lua::TableRowHit h; h.row = 1; h.key = 1001; h.internal_name = "Quest_Prologue";
                rows.push_back(h);
            } else if (kind == bsx::lua::DataTableKind::Stores) {
                for (const auto& [sr, sf] : m.store_tweaks) {
                    bsx::lua::TableRowHit h; h.row = sr; h.key = sr; h.internal_name = "Store_Merchant";
                    h.has_sell_percents = true; h.sell_percents = sf.sell_percents;
                    h.has_sellable_stock_count = true; h.sellable_stock_count = sf.sellable_stock_count;
                    h.has_buyable_stock_count = true; h.buyable_stock_count = sf.buyable_stock_count;
                    h.has_is_blocked = true; h.is_blocked = sf.is_blocked;
                    h.has_fixed_price = true; h.fixed_price = sf.fixed_price;
                    h.has_store_type = true; h.store_type = 1;
                    h.has_reset_day = true; h.reset_day = sf.reset_day;
                    h.has_reset_hour = true; h.reset_hour = sf.reset_hour;
                    rows.push_back(h);
                }
            } else if (kind == bsx::lua::DataTableKind::CraftTools) {
                for (const auto& [cr, cf] : m.craft_tool_tweaks) {
                    bsx::lua::TableRowHit h; h.row = cr; h.key = cr; h.internal_name = "Tool_Alchemy";
                    h.has_is_blocked = true; h.is_blocked = cf.is_blocked;
                    h.has_craft_tool_group_row = true; h.craft_tool_group_row = 1;
                    h.has_fail_item_row = true; h.fail_item_row = cf.fail_item_row;
                    rows.push_back(h);
                }
            } else if (kind == bsx::lua::DataTableKind::Recipes) {
                for (const auto& [rr, rf] : m.recipe_tweaks) {
                    bsx::lua::TableRowHit h; h.row = rr; h.key = 9000u + rr;
                    h.internal_name = "Recipe_Arrow"; h.display_name = "Iron Arrow";
                    h.has_craft_tool_row = true; h.craft_tool_row = rf.craft_tool_row;
                    h.has_required_knowledge_row = true; h.required_knowledge_row = rf.required_knowledge_row;
                    h.has_item_consume_type = true; h.item_consume_type = 0;
                    h.has_apply_enchant_level = true; h.apply_enchant_level = rf.apply_enchant_level;
                    h.has_fixed_material_count = true; h.fixed_material_count = 4;
                    rows.push_back(h);
                }
            } else if (kind == bsx::lua::DataTableKind::Items) {
                auto add_item = [&](uint32_t row, uint32_t key, const char* nm, const char* disp,
                                    uint16_t cat, uint8_t itype, int64_t ms, uint16_t md, bool dye) {
                    bsx::lua::TableRowHit h; h.row = row; h.key = key;
                    h.internal_name = nm; h.display_name = disp;
                    h.has_category_row = true; h.category_row = cat;
                    h.has_item_type = true; h.item_type = itype;
                    h.has_max_stack = true; h.max_stack = ms;
                    h.has_max_durability = true; h.max_durability = md;
                    h.has_dyeable = true; h.dyeable = dye;
                    rows.push_back(std::move(h));
                };
                add_item(42, 42, "Sword_Iron", "Iron Sword", 3, 3, 1, 100, true);
                add_item(55, 55, "Armor_Leather", "Leather Jerkin", 4, 4, 1, 80, true);
                add_item(100, 100, "Potion_Health", "Health Potion", 2, 2, 99, 0xFFFFu, false);
                add_item(2075, 2075, "Money_Copper", "Copper", 1, 1, 999999999, 0xFFFFu, false);
            } else if (kind == bsx::lua::DataTableKind::Categories) {
                auto add_cat = [&](uint32_t row, const char* nm) {
                    bsx::lua::TableRowHit h; h.row = row; h.key = row; h.internal_name = nm;
                    rows.push_back(std::move(h));
                };
                add_cat(1, "Category_Currency");
                add_cat(2, "Category_Consumable");
                add_cat(3, "Category_Weapon");
                add_cat(4, "Category_Armor");
            }
            for (const auto& h : rows) {
                if (h.row < cursor) continue;
                if (q.empty() || h.internal_name.find(q) != std::string::npos ||
                    h.display_name.find(q) != std::string::npos || std::to_string(h.row) == q) {
                    if (out.size() >= lim) { next_cursor = h.row; break; }
                    out.push_back(h);
                }
            }
            return true;
        };
        r.read_table_row = [](void* p, bsx::lua::DataTableKind kind, uint32_t row,
                              bsx::lua::TableRowHit& out, std::string& err) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            out = {};
            if (kind == bsx::lua::DataTableKind::Characters && row == 77) {
                out.row = 77; out.key = 77; out.internal_name = "Hero_Kliff"; out.display_name = "Kliff";
                out.has_is_farm_animal = true; out.is_farm_animal = false; out.has_status_group_row = true; out.status_group_row = 1;
                return true;
            }
            if (kind == bsx::lua::DataTableKind::Skills && row == 1) {
                out.row = 1; out.key = 101; out.internal_name = "Slash_Basic"; out.has_apply_type = true; out.apply_type = 0;
                return true;
            }
            if (kind == bsx::lua::DataTableKind::Buffs) {
                const auto it = m.buff_tweaks.find(static_cast<uint16_t>(row));
                if (it != m.buff_tweaks.end()) {
                    out.row = row; out.key = row; out.internal_name = "Buff_Test";
                    out.has_min_level = true; out.min_level = it->second.min_level;
                    out.has_max_level = true; out.max_level = it->second.max_level;
                    out.has_use_global_timer = true; out.use_global_timer = it->second.use_global_timer;
                    return true;
                }
            }
            if (kind == bsx::lua::DataTableKind::Quests && row == 1) {
                out.row = 1; out.key = 1001; out.internal_name = "Quest_Prologue";
                return true;
            }
            if (kind == bsx::lua::DataTableKind::Stores) {
                const auto it = m.store_tweaks.find(static_cast<uint16_t>(row));
                if (it != m.store_tweaks.end()) {
                    out.row = row; out.key = row; out.internal_name = "Store_Merchant";
                    out.has_sell_percents = true; out.sell_percents = it->second.sell_percents;
                    out.has_sellable_stock_count = true; out.sellable_stock_count = it->second.sellable_stock_count;
                    out.has_buyable_stock_count = true; out.buyable_stock_count = it->second.buyable_stock_count;
                    out.has_is_blocked = true; out.is_blocked = it->second.is_blocked;
                    out.has_fixed_price = true; out.fixed_price = it->second.fixed_price;
                    out.has_store_type = true; out.store_type = 1;
                    out.has_reset_day = true; out.reset_day = it->second.reset_day;
                    out.has_reset_hour = true; out.reset_hour = it->second.reset_hour;
                    return true;
                }
            }
            if (kind == bsx::lua::DataTableKind::CraftTools) {
                const auto it = m.craft_tool_tweaks.find(static_cast<uint16_t>(row));
                if (it != m.craft_tool_tweaks.end()) {
                    out.row = row; out.key = row; out.internal_name = "Tool_Alchemy";
                    out.has_is_blocked = true; out.is_blocked = it->second.is_blocked;
                    out.has_craft_tool_group_row = true; out.craft_tool_group_row = 1;
                    out.has_fail_item_row = true; out.fail_item_row = it->second.fail_item_row;
                    return true;
                }
            }
            if (kind == bsx::lua::DataTableKind::Recipes) {
                const auto it = m.recipe_tweaks.find(static_cast<uint16_t>(row));
                if (it != m.recipe_tweaks.end()) {
                    out.row = row; out.key = 9000u + row;
                    out.internal_name = "Recipe_Arrow"; out.display_name = "Iron Arrow";
                    out.has_craft_tool_row = true; out.craft_tool_row = it->second.craft_tool_row;
                    out.has_required_knowledge_row = true; out.required_knowledge_row = it->second.required_knowledge_row;
                    out.has_item_consume_type = true; out.item_consume_type = 0;
                    out.has_apply_enchant_level = true; out.apply_enchant_level = it->second.apply_enchant_level;
                    out.has_fixed_material_count = true; out.fixed_material_count = 4;
                    return true;
                }
            }
            if (kind == bsx::lua::DataTableKind::Items) {
                auto hit_item = [&](uint32_t k, const char* nm, const char* disp,
                                    uint16_t cat, uint8_t itype, int64_t ms, uint16_t md, bool dye) {
                    out.row = row; out.key = k; out.internal_name = nm; out.display_name = disp;
                    out.has_category_row = true; out.category_row = cat;
                    out.has_item_type = true; out.item_type = itype;
                    out.has_max_stack = true; out.max_stack = ms;
                    out.has_max_durability = true; out.max_durability = md;
                    out.has_dyeable = true; out.dyeable = dye;
                };
                if (row == 42) { hit_item(42, "Sword_Iron", "Iron Sword", 3, 3, 1, 100, true); return true; }
                if (row == 55) { hit_item(55, "Armor_Leather", "Leather Jerkin", 4, 4, 1, 80, true); return true; }
                if (row == 100) { hit_item(100, "Potion_Health", "Health Potion", 2, 2, 99, 0xFFFFu, false); return true; }
                if (row == 2075) { hit_item(2075, "Money_Copper", "Copper", 1, 1, 999999999, 0xFFFFu, false); return true; }
            }
            if (kind == bsx::lua::DataTableKind::Categories) {
                if (row == 1) { out.row = 1; out.key = 1; out.internal_name = "Category_Currency"; return true; }
                if (row == 2) { out.row = 2; out.key = 2; out.internal_name = "Category_Consumable"; return true; }
                if (row == 3) { out.row = 3; out.key = 3; out.internal_name = "Category_Weapon"; return true; }
                if (row == 4) { out.row = 4; out.key = 4; out.internal_name = "Category_Armor"; return true; }
            }
            err = "mock row not found";
            return false;
        };
        r.read_store_tweak = [](void* p, uint16_t row, bsx::lua::StoreTweakFields& out, std::string& err) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            const auto it = m.store_tweaks.find(row);
            if (it == m.store_tweaks.end()) { err = "mock store row not found"; return false; }
            out = it->second; return true;
        };
        r.write_store_tweak = [](void* p, uint16_t row, const bsx::lua::StoreTweakFields& in, std::string&) -> bool {
            auto& cur = static_cast<MockWorld*>(p)->store_tweaks[row];
            if (in.set_sell_percents) { cur.set_sell_percents = true; cur.sell_percents = in.sell_percents; }
            if (in.set_sellable_stock_count) { cur.set_sellable_stock_count = true; cur.sellable_stock_count = in.sellable_stock_count; }
            if (in.set_buyable_stock_count) { cur.set_buyable_stock_count = true; cur.buyable_stock_count = in.buyable_stock_count; }
            if (in.set_is_blocked) { cur.set_is_blocked = true; cur.is_blocked = in.is_blocked; }
            if (in.set_fixed_price) { cur.set_fixed_price = true; cur.fixed_price = in.fixed_price; }
            if (in.set_reset_day) { cur.set_reset_day = true; cur.reset_day = in.reset_day; }
            if (in.set_reset_hour) { cur.set_reset_hour = true; cur.reset_hour = in.reset_hour; }
            return true;
        };
        r.read_buff_tweak = [](void* p, uint16_t row, bsx::lua::BuffTweakFields& out, std::string& err) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            const auto it = m.buff_tweaks.find(row);
            if (it == m.buff_tweaks.end()) { err = "mock buff row not found"; return false; }
            out = it->second; return true;
        };
        r.write_buff_tweak = [](void* p, uint16_t row, const bsx::lua::BuffTweakFields& in, std::string&) -> bool {
            auto& cur = static_cast<MockWorld*>(p)->buff_tweaks[row];
            if (in.set_min_level) { cur.set_min_level = true; cur.min_level = in.min_level; }
            if (in.set_max_level) { cur.set_max_level = true; cur.max_level = in.max_level; }
            if (in.set_use_global_timer) { cur.set_use_global_timer = true; cur.use_global_timer = in.use_global_timer; }
            return true;
        };
        r.read_craft_tool_tweak = [](void* p, uint16_t row, bsx::lua::CraftToolTweakFields& out, std::string& err) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            const auto it = m.craft_tool_tweaks.find(row);
            if (it == m.craft_tool_tweaks.end()) { err = "mock craft tool row not found"; return false; }
            out = it->second; return true;
        };
        r.write_craft_tool_tweak = [](void* p, uint16_t row, const bsx::lua::CraftToolTweakFields& in, std::string&) -> bool {
            auto& cur = static_cast<MockWorld*>(p)->craft_tool_tweaks[row];
            if (in.set_is_blocked) { cur.set_is_blocked = true; cur.is_blocked = in.is_blocked; }
            if (in.set_fail_item_row) { cur.set_fail_item_row = true; cur.fail_item_row = in.fail_item_row; }
            return true;
        };
        r.read_player_state = [](void* p, bsx::lua::PlayerStateSnapshot& out, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            out = {};
            out.has_in_battle = true; out.in_battle = false;
            out.has_weapon_out = true; out.weapon_out = m.weapon_out;
            out.has_in_cc_state = true; out.in_cc_state = false;
            out.has_weight_level = true; out.weight_level = 0;
            return true;
        };
        r.read_input_block_flags = [](void* p, bsx::lua::InputBlockFlags& out, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            out = {true, 0, 8, 8, m.cap_kb, m.cap_mouse, m.cap_cam};
            return true;
        };
        r.set_input_capture = [](void* p, bool kb, bool mouse, bool cam, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            m.cap_kb = kb; m.cap_mouse = mouse; m.cap_cam = cam;
            return true;
        };
        r.read_item_dyeable = [](void*, uint16_t row, bool& out, std::string&) -> bool {
            out = (row % 2 == 0);
            return true;
        };
        r.search_items = [](void* p, std::string_view q, std::size_t, std::vector<bsx::lua::ItemSearchHit>& out, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            for (const auto& [row, vals] : m.item_tweaks) {
                const std::string name = row == 1980 ? "Potion_HP_L" : "Sword_Test";
                if (q.empty() || name.find(q) != std::string::npos || std::to_string(row) == q) {
                    const auto cit = m.item_cooldowns.find(row);
                    const int64_t cool = cit != m.item_cooldowns.end() ? cit->second[0] : 0;
                    out.push_back({row, row, name, name, vals.first, vals.second, (row % 2) == 0, cit != m.item_cooldowns.end(), cool});
                }
            }
            return true;
        };
        r.read_active_buffs = [](void* p, uint32_t actor_key, std::vector<bsx::lua::ActiveBuffEntry>& out, std::string&) -> bool {
            if (actor_key != 0) {
                out = {{7u, 0xFFFFu, 1u, 2, false, "Debuff_Burn"}};
                return true;
            }
            out = static_cast<MockWorld*>(p)->active_buffs;
            return true;
        };
        r.read_quest_status = [](void* p, uint32_t id_or_key, bsx::lua::QuestStatusEntry& out, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            for (const auto& q : m.quests) {
                if (q.key == id_or_key || (q.has_row && q.row == id_or_key)) {
                    out = q;
                    return true;
                }
            }
            out = {};
            out.key = id_or_key;
            return true;
        };
        r.read_active_quests = [](void* p, std::vector<bsx::lua::QuestStatusEntry>& out, std::string&) -> bool {
            out = static_cast<MockWorld*>(p)->quests;
            return true;
        };
        r.read_faction_agreement = [](void*, uint16_t a, uint16_t b, uint8_t& out_ag, std::string&) -> bool {
            if (a == 0xFFFFu || b == 0xFFFFu) out_ag = 5;
            else if (a == b) out_ag = 3;
            else out_ag = 4;
            return true;
        };
        r.read_sublevels = [](void* p, std::vector<bsx::lua::SubLevelEntry>& out, std::string&) -> bool {
            out = static_cast<MockWorld*>(p)->sublevels;
            return true;
        };
        r.read_equipped_dyes = [](void* p, std::vector<bsx::lua::EquippedItemDyes>& out, std::string&) -> bool {
            out = static_cast<MockWorld*>(p)->equipped_dyes;
            return true;
        };
        r.read_visual_equip_items = [](void* p, std::vector<bsx::lua::VisualEquipSlotEntry>& out, std::string&) -> bool {
            out = static_cast<MockWorld*>(p)->visual_items;
            return true;
        };
        r.set_item_cooldown_scale = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->item_cooldown_scale = s; return true;
        };
        r.get_item_cooldown_scale = [](void* p) -> float {
            return static_cast<MockWorld*>(p)->item_cooldown_scale;
        };
        r.set_loot_drop_scale = [](void* p, float s, std::string&) -> bool {
            static_cast<MockWorld*>(p)->loot_drop_scale = s; return true;
        };
        r.get_loot_drop_scale = [](void* p) -> float {
            return static_cast<MockWorld*>(p)->loot_drop_scale;
        };
        r.reset_server_queue = [](void* p) {
            auto& m = *static_cast<MockWorld*>(p);
            m.time_scale = 1.0f;
            m.interact_hold_active = false;
            m.durability_wear = 1.0f;
            m.gather_mult = 1;
            m.damage_dealt = 1.0f;
            m.damage_taken = 1.0f;
            m.skill_xp_mult = 1.0f;
            m.ammo_saving = false;
            m.infinite_items = 0;
            m.stamina_cost_scale = 1.0f;
            m.mp_cost_scale = 1.0f;
            m.flight_freedom = false;
            m.no_timewrap_cooldown = false;
            m.parry_window_scale = 1.0f;
            m.menu_time_scale_active = false;
            m.camera_fov_active = false;
            m.free_fly = false;
            m.move_speed = 1.0f;
            m.jump_scale = 1.0f;
            m.game_speed_active = false;
            m.stealth = false;
            m.no_wanted = false;
            m.shop_price_scale = 1.0f;
            m.camera_roll_deg = 0.0f;
            m.free_cam = false;
            m.dof.override_active = false;
            m.map_zoom_scale = 1.0f;
            m.craft_cost_scale = 1.0f;
            m.item_cooldown_scale = 1.0f;
            m.loot_drop_scale = 1.0f;
            m.catch_quantity_scale = 1;
            m.fish_catch_mult = 1;
            m.bug_catch_mult = 1;
            m.trap_chance_scale = 1.0f;
            m.parry_range_scale = 1.0f;
            m.wind_scale = 1.0f;
            m.conquest_gauge_scale = 1.0f;
            m.boss_rush_limit_scale = 1.0f;
            m.pet_loose_loot_blocked = false;
            m.pet_body_loot_blocked = false;
            m.dragon_anywhere = false;
            m.mount_display_stamina_lock = false;
            m.ignore_wanted_surcharge = false;
            m.minigame_ban_bypass = false;
            m.trails_enabled = true;
            m.minigame_ban_days = 1;
            for (auto& pt : m.parts) pt.override_mode = -1;
        };
        // Lua API 7 Wave 20/21 MockWorld callbacks
        r.set_catch_quantity_scale = [](void* p, int32_t mult, std::string&) -> bool {
            static_cast<MockWorld*>(p)->catch_quantity_scale = mult; return true;
        };
        r.get_catch_quantity_scale = [](void* p) -> int32_t {
            return static_cast<MockWorld*>(p)->catch_quantity_scale;
        };
        r.set_fish_catch_multiplier = [](void* p, int32_t mult, std::string&) -> bool {
            static_cast<MockWorld*>(p)->fish_catch_mult = mult; return true;
        };
        r.get_fish_catch_multiplier = [](void* p) -> int32_t {
            return static_cast<MockWorld*>(p)->fish_catch_mult;
        };
        r.set_bug_catch_multiplier = [](void* p, int32_t mult, std::string&) -> bool {
            static_cast<MockWorld*>(p)->bug_catch_mult = mult; return true;
        };
        r.get_bug_catch_multiplier = [](void* p) -> int32_t {
            return static_cast<MockWorld*>(p)->bug_catch_mult;
        };
        r.set_trap_chance_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->trap_chance_scale = scale; return true;
        };
        r.get_trap_chance_scale = [](void* p) -> float {
            return static_cast<MockWorld*>(p)->trap_chance_scale;
        };
        r.set_parry_range_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->parry_range_scale = scale; return true;
        };
        r.get_parry_range_scale = [](void* p) -> float {
            return static_cast<MockWorld*>(p)->parry_range_scale;
        };
        r.set_wind_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->wind_scale = scale; return true;
        };
        r.get_wind_scale = [](void* p) -> float {
            return static_cast<MockWorld*>(p)->wind_scale;
        };
        r.set_conquest_gauge_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->conquest_gauge_scale = scale; return true;
        };
        r.get_conquest_gauge_scale = [](void* p) -> float {
            return static_cast<MockWorld*>(p)->conquest_gauge_scale;
        };
        r.set_boss_rush_limit_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->boss_rush_limit_scale = scale; return true;
        };
        r.get_boss_rush_limit_scale = [](void* p) -> float {
            return static_cast<MockWorld*>(p)->boss_rush_limit_scale;
        };
        r.set_pet_loose_loot_blocked = [](void* p, bool b, std::string&) -> bool {
            static_cast<MockWorld*>(p)->pet_loose_loot_blocked = b; return true;
        };
        r.get_pet_loose_loot_blocked = [](void* p) -> bool {
            return static_cast<MockWorld*>(p)->pet_loose_loot_blocked;
        };
        r.set_pet_body_loot_blocked = [](void* p, bool b, std::string&) -> bool {
            static_cast<MockWorld*>(p)->pet_body_loot_blocked = b; return true;
        };
        r.get_pet_body_loot_blocked = [](void* p) -> bool {
            return static_cast<MockWorld*>(p)->pet_body_loot_blocked;
        };
        r.set_dragon_anywhere = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->dragon_anywhere = en; return true;
        };
        r.get_dragon_anywhere = [](void* p) -> bool {
            return static_cast<MockWorld*>(p)->dragon_anywhere;
        };
        r.set_mount_display_stamina_lock = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->mount_display_stamina_lock = en; return true;
        };
        r.get_mount_display_stamina_lock = [](void* p) -> bool {
            return static_cast<MockWorld*>(p)->mount_display_stamina_lock;
        };
        r.read_sublevel_max_level = [](void* p, uint16_t ordinal, int32_t& out_cap, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            const auto it = m.sublevel_max_levels.find(ordinal);
            out_cap = it != m.sublevel_max_levels.end() ? it->second : 5;
            return true;
        };
        r.write_sublevel_max_level = [](void* p, uint16_t ordinal, int32_t cap, std::string&) -> bool {
            static_cast<MockWorld*>(p)->sublevel_max_levels[ordinal] = cap;
            return true;
        };
        r.set_ignore_wanted_surcharge = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->ignore_wanted_surcharge = en; return true;
        };
        r.get_ignore_wanted_surcharge = [](void* p) -> bool {
            return static_cast<MockWorld*>(p)->ignore_wanted_surcharge;
        };
        r.set_minigame_ban_bypass = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->minigame_ban_bypass = en; return true;
        };
        r.get_minigame_ban_bypass = [](void* p) -> bool {
            return static_cast<MockWorld*>(p)->minigame_ban_bypass;
        };
        r.read_minigame_ban_days = [](void* p, uint32_t& out_days, std::string&) -> bool {
            out_days = static_cast<MockWorld*>(p)->minigame_ban_days; return true;
        };
        r.write_minigame_ban_days = [](void* p, uint32_t days, std::string&) -> bool {
            static_cast<MockWorld*>(p)->minigame_ban_days = days; return true;
        };
        r.set_trails_enabled = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->trails_enabled = en; return true;
        };
        r.get_trails_enabled = [](void* p) -> bool {
            return static_cast<MockWorld*>(p)->trails_enabled;
        };
        r.check_actor_has_aggro = [](void*, uint32_t actor_key, uint32_t, bool& out_has, std::string&) -> bool {
            out_has = (actor_key == 1002u);
            return true;
        };
        r.queue_close_ui_panel = [](void*, std::string_view, std::string&) -> bool {
            return true;
        };
        r.read_character_scale = [](void* p, uint16_t row, float& out_scale, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            const auto it = m.character_scales.find(row);
            out_scale = it != m.character_scales.end() ? it->second : 1.0f;
            return true;
        };
        r.write_character_scale = [](void* p, uint16_t row, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->character_scales[row] = scale;
            return true;
        };
        r.read_dye_palettes = [](void* p, std::size_t limit, std::vector<bsx::lua::DyeColorGroupEntry>& groups,
                                     std::vector<bsx::lua::DyeTexturePaletteEntry>& palettes, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            groups.assign(m.dye_groups.begin(), m.dye_groups.begin() + (std::min)(limit, m.dye_groups.size()));
            palettes.assign(m.dye_palettes.begin(), m.dye_palettes.begin() + (std::min)(limit, m.dye_palettes.size()));
            return true;
        };
        r.read_recipe_tweak = [](void* p, uint16_t row, bsx::lua::RecipeTweakFields& out, std::string& err) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            const auto it = m.recipe_tweaks.find(row);
            if (it == m.recipe_tweaks.end()) { err = "mock recipe row not found"; return false; }
            out = it->second;
            return true;
        };
        r.write_recipe_tweak = [](void* p, uint16_t row, const bsx::lua::RecipeTweakFields& in,
                                    const std::vector<int64_t>* orig_counts, std::string&) -> bool {
            auto& cur = static_cast<MockWorld*>(p)->recipe_tweaks[row];
            if (in.set_craft_tool_row) { cur.set_craft_tool_row = true; cur.craft_tool_row = in.craft_tool_row; }
            if (in.set_required_knowledge_row) { cur.set_required_knowledge_row = true; cur.required_knowledge_row = in.required_knowledge_row; }
            if (in.set_apply_enchant_level) { cur.set_apply_enchant_level = true; cur.apply_enchant_level = in.apply_enchant_level; }
            if (in.set_material_count_scale) { cur.set_material_count_scale = true; cur.material_count_scale = in.material_count_scale; }
            if (orig_counts && !orig_counts->empty()) cur.material_counts = *orig_counts;
            return true;
        };
        r.enable_wave21_event = [](void* p, bsx::lua::Wave21EventKind kind, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            const uint32_t bit = 1u << static_cast<uint32_t>(kind);
            if ((m.enabled_w21_mask & bit) == 0u) {
                m.enabled_w21_mask |= bit;
                bsx::lua::Wave21EventRecord ev{};
                ev.kind = kind;
                if (kind == bsx::lua::Wave21EventKind::FishingResult) {
                    ev.b0 = 1; ev.u32_a = 1001u; ev.u32_b = 50u;
                } else if (kind == bsx::lua::Wave21EventKind::LootPickup) {
                    std::snprintf(ev.text0, sizeof ev.text0, "auto");
                    ev.u32_a = 1001u; ev.u32_b = 7u; ev.u32_c = 2002u; ev.i32_a = 0;
                } else if (kind == bsx::lua::Wave21EventKind::SkillLearned) {
                    ev.u32_a = 500u; ev.i32_a = 2; ev.u32_b = 1u; ev.i32_b = 0;
                } else if (kind == bsx::lua::Wave21EventKind::SkillReset) {
                    ev.u32_a = 0u; ev.i32_a = 0;
                } else if (kind == bsx::lua::Wave21EventKind::PetSummoned) {
                    std::snprintf(ev.text0, sizeof ev.text0, "summon");
                    ev.u64_a = 88001ULL; ev.u32_a = 2001u; ev.i32_a = 0;
                } else if (kind == bsx::lua::Wave21EventKind::QuestDialogue) {
                    ev.u32_a = 3001u; ev.i32_a = 42; ev.i32_b = 1; ev.b0 = 1;
                } else if (kind == bsx::lua::Wave21EventKind::JournalUnlocked) {
                    ev.i32_a = 1; ev.u64_a = 9001ULL; ev.u32_a = 1u; ev.u32_b = 2u; ev.b0 = 0;
                } else if (kind == bsx::lua::Wave21EventKind::MinigameRecord) {
                    ev.u64_a = 101ULL; ev.f32_a = 99.5f; ev.b0 = 1;
                } else if (kind == bsx::lua::Wave21EventKind::BossRushEvent) {
                    std::snprintf(ev.text0, sizeof ev.text0, "play");
                    std::snprintf(ev.text1, sizeof ev.text1, "WaveStart");
                    ev.u32_a = 1u; ev.u32_b = 5u;
                } else if (kind == bsx::lua::Wave21EventKind::AttackHit) {
                    ev.u32_a = 1002u; ev.u32_b = 1001u; ev.u32_c = 10u; ev.i32_a = 250; ev.u64_a = static_cast<uint64_t>(-250000LL);
                } else if (kind == bsx::lua::Wave21EventKind::Kill) {
                    ev.u32_a = 1002u; ev.u32_b = 1001u; ev.u32_c = 10u; ev.u64_a = 5000ULL;
                } else if (kind == bsx::lua::Wave21EventKind::JustAction) {
                    ev.b0 = 1; ev.b1 = 0; ev.f32_a = 1.5f;
                } else if (kind == bsx::lua::Wave21EventKind::GroggyChanged) {
                    ev.u32_a = 1002u; ev.u32_b = 0xFFFFu; ev.i32_a = 100; ev.i32_b = 2; ev.b0 = 1; ev.b1 = 1;
                } else if (kind == bsx::lua::Wave21EventKind::BuffApplied || kind == bsx::lua::Wave21EventKind::BuffRemoved) {
                    ev.u32_a = 1001u; ev.u32_b = 2u; ev.u32_c = 0u; ev.i32_a = 1; ev.i32_b = 0;
                    ev.u64_a = (1001ULL << 32) | 1001ULL; ev.b0 = 1;
                }
                m.wave21_queue.push_back(ev);
            }
            return true;
        };
        r.drain_wave21_events = [](void* p, bsx::lua::Wave21EventRecord* out, std::size_t cap, std::size_t& out_count) {
            auto& m = *static_cast<MockWorld*>(p);
            const std::size_t n = (std::min)(cap, m.wave21_queue.size());
            for (std::size_t i = 0; i < n; ++i) out[i] = m.wave21_queue[i];
            m.wave21_queue.erase(m.wave21_queue.begin(), m.wave21_queue.begin() + static_cast<std::ptrdiff_t>(n));
            out_count = n;
        };
        r.get_observed_pets = [](void* p, std::vector<bsx::lua::ObservedPetEntry>& out, std::string&) -> bool {
            out = static_cast<MockWorld*>(p)->observed_pets;
            return true;
        };
        r.pet_summon = [](void* p, uint64_t merc, std::string&) -> bool {
            static_cast<MockWorld*>(p)->observed_pets.push_back({merc, 2001u, "summon"});
            return true;
        };
        r.pet_dismiss = [](void* p, uint64_t merc, std::string&) -> bool {
            static_cast<MockWorld*>(p)->observed_pets.push_back({merc, 0u, "dismiss"});
            return true;
        };
        r.appearance_set_decoration = [](void*, uint32_t, uint8_t, uint8_t, std::string&) -> bool { return true; };
        r.appearance_rebuild = [](void*, std::string&) -> bool { return true; };
        r.skill_learn = [](void*, uint32_t, int32_t, uint8_t, std::string&) -> bool { return true; };
        r.skill_reset = [](void*, uint8_t, std::string&) -> bool { return true; };
        r.interaction_auto_pickup = [](void*, std::string&) -> bool { return true; };
        r.vfx_availability = [](void*) -> bsx::lua::VfxAvailability {
            return {true, true, true, true, true, true, "", true, true, true, true, false, false};
        };
        r.vfx_catalog = [](void* p, std::string_view filter, uint32_t limit,
                           std::vector<bsx::lua::VfxCatalogEntry>& out, uint32_t& total, std::string&) -> bool {
            out.clear();
            total = 0;
            const auto& m = *static_cast<MockWorld*>(p);
            std::string needle(filter);
            for (char& ch : needle) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            const uint32_t cap = (std::max)(1u, (std::min)(limit, 2000u));
            for (const auto& e : m.vfx_catalog) {
                if (!needle.empty()) {
                    std::string low = e.path;
                    for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    if (low.find(needle) == std::string::npos) continue;
                }
                ++total;
                if (out.size() < cap) out.push_back(e);
            }
            return true;
        };
        r.vfx_sockets = [](void* p, std::uintptr_t actor, std::vector<std::string>& out, std::string& err) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            if (actor != 0) {
                bool found = false;
                for (const auto& a : m.world.actors) {
                    if (a.address == actor) { found = true; break; }
                }
                if (!found) {
                    err = "actor has no active scene node";
                    return false;
                }
            }
            out = {"Bip01_Head", "Bip01_L_Hand", "Bip01_R_Hand", "Bip01_Spine1", "Weapon_L", "Weapon_R"};
            return true;
        };
        r.vfx_socket_transform = [](void* p, std::uintptr_t actor, std::string_view socket_name,
                                    bsx::lua::VfxSocketTransform& out, std::string& err) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            const bsx::lua::SnapshotActor* found_actor = nullptr;
            if (actor != 0) {
                for (const auto& a : m.world.actors) {
                    if (a.address == actor) { found_actor = &a; break; }
                }
                if (!found_actor) {
                    err = "actor has no active scene node";
                    return false;
                }
            } else if (!m.world.actors.empty()) {
                found_actor = &m.world.actors[0];
            }
            const float ax = found_actor ? static_cast<float>(found_actor->position[0]) : 0.0f;
            const float ay = found_actor ? static_cast<float>(found_actor->position[1]) : 0.0f;
            const float az = found_actor ? static_cast<float>(found_actor->position[2]) : 0.0f;
            out = bsx::lua::VfxSocketTransform{};
            out.valid = true;
            out.matched = socket_name.empty() ||
                socket_name == "Bip01_Head" || socket_name == "Bip01_L_Hand" ||
                socket_name == "Bip01_R_Hand" || socket_name == "Bip01_Spine1" ||
                socket_name == "Weapon_L" || socket_name == "Weapon_R";
            out.x = ax + (socket_name == "Weapon_R" ? 0.35f : 0.0f);
            out.y = ay + (socket_name == "Bip01_Head" ? 1.65f : 1.05f);
            out.z = az;
            return true;
        };
        r.vfx_spawn = [](void* p, const bsx::lua::VfxSpawnParams& params, uint64_t& out_id, std::string& err) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            if (params.path.empty()) { err = "effect path must not be empty"; return false; }
            if (params.path.size() > 256 || params.path.find('\0') != std::string::npos) {
                err = "effect path must be <= 256 bytes and NUL-free";
                return false;
            }
            if (params.has_speed && (!std::isfinite(params.speed) || params.speed < 0.0f || params.speed > 100.0f)) {
                err = "speed must be a finite number in 0.0..100.0";
                return false;
            }
            const bool pure_gpu = MockWorld::is_pure_gpu_effect_path(params.path);
            if (pure_gpu && ((params.has_speed && params.speed != 1.0f) || params.paused)) {
                err = "pure GPU-driven effect clock cannot be paused or speed-scaled";
                return false;
            }
            if (pure_gpu && params.has_looping) {
                err = "pure GPU-driven effect cannot override looping";
                return false;
            }
            if (params.attach_actor != 0) {
                bool found_attach = false;
                for (const auto& a : m.world.actors) {
                    if (a.address == params.attach_actor) { found_attach = true; break; }
                }
                if (!found_attach) {
                    err = "target actor has no active scene node";
                    return false;
                }
            }
            if (params.target_actor != 0) {
                bool found_target = false;
                for (const auto& a : m.world.actors) {
                    if (a.address == params.target_actor) { found_target = true; break; }
                }
                if (!found_target) {
                    err = "target actor not found";
                    return false;
                }
            }
            if (m.active_vfx.size() >= 64u) { err = "active VFX limit reached (64)"; return false; }
            const uint64_t id = m.next_vfx_id++;
            MockVfxItem item{};
            item.id = id;
            item.path = params.path;
            item.attach_actor = params.attach_actor;
            item.bone = params.bone;
            item.offset_x = params.offset_x;
            item.offset_y = params.offset_y;
            item.offset_z = params.offset_z;
            if (params.attach_actor != 0) {
                item.x = params.offset_x;
                item.y = params.offset_y;
                item.z = params.offset_z;
            } else {
                item.x = params.x;
                item.y = params.y;
                item.z = params.z;
            }
            if (params.has_rot) {
                item.qx = params.qx;
                item.qy = params.qy;
                item.qz = params.qz;
                item.qw = params.qw;
            }
            item.scale_x = (params.scale_x > 0.0f) ? params.scale_x : 1.0f;
            item.scale_y = (params.scale_y > 0.0f) ? params.scale_y : 1.0f;
            item.scale_z = (params.scale_z > 0.0f) ? params.scale_z : 1.0f;
            item.scale = item.scale_x;
            if (params.duration > 0.0f) {
                item.has_duration = true;
                item.duration = params.duration;
                item.remaining = params.duration;
            } else {
                item.has_duration = false;
                item.duration = 2.5f;
                item.remaining = 0.0f;
            }
            item.rate = params.has_speed ? params.speed : 1.0f;
            item.looping = params.has_looping ? params.looping : false;
            item.paused = params.paused;
            item.pure_gpu = pure_gpu;
            item.emitter_count = pure_gpu ? 1u : 2u;
            item.gpu_emitter_count = pure_gpu ? 1u : 0u;
            item.target_actor = params.target_actor;
            item.target_bone = params.target_bone;
            m.active_vfx.push_back(std::move(item));
            out_id = id;
            return true;
        };
        r.vfx_set_transform = [](void* p, uint64_t id, const bsx::lua::VfxTransformParams& xf, std::string& err) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            for (auto& item : m.active_vfx) {
                if (item.id != id) continue;
                if (xf.has_pos) { item.x = xf.x; item.y = xf.y; item.z = xf.z; }
                if (xf.has_rot) { item.qx = xf.qx; item.qy = xf.qy; item.qz = xf.qz; item.qw = xf.qw; }
                if (xf.has_scale) {
                    item.scale_x = xf.scale_x;
                    item.scale_y = xf.scale_y;
                    item.scale_z = xf.scale_z;
                    item.scale = xf.scale_x;
                }
                return true;
            }
            err = "effect handle is inactive";
            return false;
        };
        r.vfx_set_playback = [](void* p, uint64_t id, bool has_speed, float speed,
                                bool has_paused, bool paused, std::string& err) -> bool {
            if (has_speed && (!std::isfinite(speed) || speed < 0.0f || speed > 100.0f)) {
                err = "speed must be a finite number in 0.0..100.0";
                return false;
            }
            auto& m = *static_cast<MockWorld*>(p);
            for (auto& item : m.active_vfx) {
                if (item.id != id) continue;
                if (item.pure_gpu) {
                    err = "pure GPU-driven effect clock cannot be paused or speed-scaled";
                    return false;
                }
                if (has_speed) item.rate = speed;
                if (has_paused) item.paused = paused;
                return true;
            }
            err = "effect handle is inactive";
            return false;
        };
        r.vfx_restart = [](void* p, uint64_t id, std::string& err) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            for (auto& item : m.active_vfx) {
                if (item.id != id) continue;
                item.age = 0.0f;
                if (item.has_duration) item.remaining = item.duration;
                return true;
            }
            err = "effect handle is inactive";
            return false;
        };
        r.vfx_set_looping = [](void* p, uint64_t id, bool looping, std::string& err) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            for (auto& item : m.active_vfx) {
                if (item.id != id) continue;
                if (item.pure_gpu) {
                    err = "pure GPU-driven effect cannot override looping";
                    return false;
                }
                item.looping = looping;
                return true;
            }
            err = "effect handle is inactive";
            return false;
        };
        r.vfx_set_target = [](void*, uint64_t, std::uintptr_t, std::string_view, std::string& err) -> bool {
            err = "post-spawn set_target is unavailable: EffectComponent::SetTargetRef lacks a safe verified CDAL ID (use spawn-time target_actor/target_bone instead)";
            return false;
        };
        r.vfx_stop = [](void* p, uint64_t id, float, std::string& err) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            for (std::size_t i = 0; i < m.active_vfx.size(); ++i) {
                if (m.active_vfx[i].id == id) {
                    m.active_vfx.erase(m.active_vfx.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            err = "effect handle is inactive";
            return false;
        };
        r.vfx_is_alive = [](void* p, uint64_t id) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            for (const auto& item : m.active_vfx) {
                if (item.id == id) return true;
            }
            return false;
        };
        r.vfx_list_active = [](void* p, const std::vector<uint64_t>& ids, std::vector<bsx::lua::VfxActiveInfo>& out) -> bool {
            out.clear();
            const auto& m = *static_cast<MockWorld*>(p);
            auto push_item = [&](const MockWorld::MockVfxItem& item) {
                bsx::lua::VfxActiveInfo info{};
                info.id = item.id;
                info.path = item.path;
                info.alive = true;
                info.pending = false;
                info.attach_actor = item.attach_actor;
                info.bone = item.bone;
                info.local_x = item.x;
                info.local_y = item.y;
                info.local_z = item.z;
                info.qx = item.qx;
                info.qy = item.qy;
                info.qz = item.qz;
                info.qw = item.qw;
                info.attached = (item.attach_actor != 0);
                if (info.attached) {
                    const bsx::lua::SnapshotActor* parent_actor = nullptr;
                    for (const auto& a : m.world.actors) {
                        if (a.address == item.attach_actor) { parent_actor = &a; break; }
                    }
                    if (!parent_actor && !m.world.actors.empty()) parent_actor = &m.world.actors[0];
                    info.parent_valid = true;
                    info.parent_x = (parent_actor ? static_cast<float>(parent_actor->position[0]) : 0.0f) +
                                    (item.bone == "Weapon_R" ? 0.35f : 0.0f);
                    info.parent_y = (parent_actor ? static_cast<float>(parent_actor->position[1]) : 0.0f) + 1.05f;
                    info.parent_z = parent_actor ? static_cast<float>(parent_actor->position[2]) : 0.0f;
                    info.x = info.parent_x + item.x;
                    info.y = info.parent_y + item.y;
                    info.z = info.parent_z + item.z;
                    info.world_valid = true;
                } else {
                    info.x = item.x;
                    info.y = item.y;
                    info.z = item.z;
                    info.world_valid = true;
                }
                info.scale = item.scale;
                info.prepared = true;
                info.cpu_active = !item.pure_gpu;
                info.gpu_active = item.pure_gpu;
                info.age = item.age;
                info.duration = item.duration;
                info.rate = item.rate;
                info.looping = item.looping;
                info.paused = item.paused;
                info.emitter_count = item.emitter_count;
                info.gpu_emitter_count = item.gpu_emitter_count;
                info.target_actor = item.target_actor;
                info.target_bone = item.target_bone;
                out.push_back(std::move(info));
            };
            if (ids.empty()) {
                for (const auto& item : m.active_vfx) push_item(item);
            } else {
                for (uint64_t id : ids) {
                    for (const auto& item : m.active_vfx) {
                        if (item.id == id) { push_item(item); break; }
                    }
                }
            }
            return true;
        };
        r.vfx_tick = [](void* p, float dt) {
            auto& m = *static_cast<MockWorld*>(p);
            const float clamped_dt = (dt > 0.0f) ? dt : 0.0f;
            for (std::size_t i = m.active_vfx.size(); i > 0; --i) {
                auto& item = m.active_vfx[i - 1];
                if (item.paused) continue;
                const float step = clamped_dt * item.rate;
                item.age += step;
                if (item.has_duration) {
                    item.remaining -= step;
                    if (item.remaining <= 0.0f) {
                        if (item.looping) {
                            if (item.duration > 0.0f) {
                                item.age = std::fmod(item.age, item.duration);
                                item.remaining = item.duration - item.age;
                            } else {
                                item.age = 0.0f;
                                item.remaining = 0.0f;
                            }
                        } else {
                            m.active_vfx.erase(m.active_vfx.begin() + static_cast<std::ptrdiff_t>(i - 1));
                        }
                    }
                } else if (item.looping && item.duration > 0.0f && item.age >= item.duration) {
                    item.age = std::fmod(item.age, item.duration);
                }
            }
        };
        r.vfx_stop_handles = [](void* p, const std::vector<uint64_t>& ids, float fade_sec) {
            auto& m = *static_cast<MockWorld*>(p);
            if (fade_sec < 0.0f) { m.active_vfx.clear(); return; }
            for (uint64_t id : ids) {
                for (std::size_t i = 0; i < m.active_vfx.size(); ++i) {
                    if (m.active_vfx[i].id == id) {
                        m.active_vfx.erase(m.active_vfx.begin() + static_cast<std::ptrdiff_t>(i));
                        break;
                    }
                }
            }
        };
        r.find_stat_by_name = [](void*, std::string_view name, uint32_t& out_id, std::string& out_name, std::string& err) -> bool {
            static const std::pair<uint32_t, const char*> kMockStats[] = {
                {0u, "Hp"}, {25u, "Stamina"}, {26u, "Mp"}, {120u, "AttackSpeedRate"}, {121u, "MoveSpeedRate"}
            };
            std::string low(name);
            for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            for (const auto& [id, sname] : kMockStats) {
                std::string ls(sname);
                for (char& ch : ls) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (ls == low) { out_id = id; out_name = sname; return true; }
            }
            for (const auto& [id, sname] : kMockStats) {
                std::string ls(sname);
                for (char& ch : ls) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (ls.find(low) != std::string::npos) { out_id = id; out_name = sname; return true; }
            }
            err = "stat not found";
            return false;
        };
        r.set_attack_speed_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->attack_speed_scale = scale; return true;
        };
        r.get_attack_speed_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->attack_speed_scale; };
        r.set_move_speed_stat_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->move_speed_stat_scale = scale; return true;
        };
        r.get_move_speed_stat_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->move_speed_stat_scale; };
        r.set_action_speed_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->action_speed_scale = scale; return true;
        };
        r.get_action_speed_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->action_speed_scale; };
        r.trigger_hitstop = [](void*, uint32_t, float, std::string&) -> bool { return true; };
        r.set_knockback_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->knockback_scale = scale; return true;
        };
        r.get_knockback_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->knockback_scale; };
        r.set_life_steal = [](void* p, float ratio, std::string&) -> bool {
            static_cast<MockWorld*>(p)->life_steal = ratio; return true;
        };
        r.get_life_steal = [](void* p) -> float { return static_cast<MockWorld*>(p)->life_steal; };
        r.set_groggy_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->groggy_scale = scale; return true;
        };
        r.get_groggy_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->groggy_scale; };
        r.set_stat_bonus = [](void* p, uint32_t stat_id, int64_t delta, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            if (delta == 0) m.stat_bonuses.erase(stat_id);
            else m.stat_bonuses[stat_id] = delta;
            return true;
        };
        r.clear_stat_bonuses = [](void* p, std::string&) -> bool {
            static_cast<MockWorld*>(p)->stat_bonuses.clear(); return true;
        };
        r.get_stat_bonuses = [](void* p, std::vector<bsx::lua::StatBonusEntry>& out) -> bool {
            out.clear();
            for (const auto& [id, d] : static_cast<MockWorld*>(p)->stat_bonuses) {
                out.push_back({id, d, id == 120u ? "AttackSpeedRate" : (id == 121u ? "MoveSpeedRate" : "MockStat")});
            }
            return true;
        };
        r.queue_apply_buff = [](void* p, uint32_t, uint16_t brow, uint32_t, uint16_t srow, uint32_t slvl, uint32_t bidx, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            const uint32_t uid = m.next_buff_uid++;
            m.active_buffs.push_back({brow, srow, bidx, static_cast<int32_t>(slvl), brow == 0xFFFFu, "Buff_Test", uid});
            return true;
        };
        r.queue_remove_buff = [](void* p, uint32_t, uint32_t uid, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            for (std::size_t i = 0; i < m.active_buffs.size(); ++i) {
                if (m.active_buffs[i].uid == uid) {
                    m.active_buffs.erase(m.active_buffs.begin() + static_cast<std::ptrdiff_t>(i));
                    break;
                }
            }
            return true;
        };
        r.queue_clear_buffs = [](void* p, uint32_t, uint32_t& out_count, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            out_count = static_cast<uint32_t>(m.active_buffs.size());
            m.active_buffs.clear();
            return true;
        };
        r.actor_is_groggy = [](void* p, uint32_t, bool& out_g, std::string&) -> bool {
            out_g = static_cast<MockWorld*>(p)->groggy_stacks > 0; return true;
        };
        r.queue_add_groggy = [](void* p, uint32_t, int32_t amt, uint16_t, std::string&) -> bool {
            static_cast<MockWorld*>(p)->groggy_stacks += amt; return true;
        };
        r.queue_apply_impulse = [](void*, uint32_t, float, float, float, float, uint32_t, std::string&) -> bool { return true; };
        r.set_hp_regen_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->hp_regen_scale = scale; return true;
        };
        r.get_hp_regen_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->hp_regen_scale; };
        r.set_stamina_regen_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->stamina_regen_scale = scale; return true;
        };
        r.get_stamina_regen_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->stamina_regen_scale; };
        r.set_mp_regen_scale = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->mp_regen_scale = scale; return true;
        };
        r.get_mp_regen_scale = [](void* p) -> float { return static_cast<MockWorld*>(p)->mp_regen_scale; };
        r.set_no_fall_damage = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->no_fall_damage = en; return true;
        };
        r.get_no_fall_damage = [](void* p) -> bool { return static_cast<MockWorld*>(p)->no_fall_damage; };
        r.set_day_speed = [](void* p, float scale, std::string&) -> bool {
            static_cast<MockWorld*>(p)->day_speed = scale; return true;
        };
        r.get_day_speed = [](void* p) -> float { return static_cast<MockWorld*>(p)->day_speed; };
        r.set_fast_travel_anywhere = [](void* p, bool en, std::string&) -> bool {
            static_cast<MockWorld*>(p)->fast_travel_anywhere = en; return true;
        };
        r.get_fast_travel_anywhere = [](void* p) -> bool { return static_cast<MockWorld*>(p)->fast_travel_anywhere; };
        r.set_resolution_scale = [](void* p, bool active, float scale, std::string&) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            m.res_scale_active = active;
            m.res_scale = active ? scale : 1.0f;
            return true;
        };
        r.get_resolution_scale = [](void* p, float& scale) -> bool {
            auto& m = *static_cast<MockWorld*>(p);
            scale = m.res_scale;
            return m.res_scale_active;
        };
        r.audio_availability = [](void* p, bsx::lua::AudioAvailability& out) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            out = {true, true, true, true, true, true, true,
                   static_cast<uint32_t>(m.audio_objects.size()),
                   !m.audio_catalog.empty(),
                   static_cast<uint32_t>(m.audio_catalog.size()),
                   static_cast<uint32_t>(m.audio_observed.size())};
            return true;
        };
        r.audio_event_id = [](void*, std::string_view name, uint32_t& out_id, std::string&) -> bool {
            uint32_t h = 2166136261u;
            for (unsigned char c : name) { h ^= static_cast<uint32_t>(std::tolower(c)); h *= 16777619u; }
            out_id = h ? h : 1u;
            return true;
        };
        r.audio_observed_objects = [](void* p, std::vector<uint64_t>& out) -> bool {
            out = static_cast<MockWorld*>(p)->audio_objects; return true;
        };
        r.audio_catalog = [](void* p, std::string_view filter, uint32_t limit,
                             std::vector<bsx::lua::AudioCatalogEntry>& out, uint32_t& total, std::string&) -> bool {
            const auto& m = *static_cast<MockWorld*>(p);
            out.clear(); total = 0;
            std::string needle;
            for (unsigned char c : filter) needle.push_back(static_cast<char>(std::tolower(c)));
            const uint32_t cap = limit == 0u ? 200u : (limit > 2000u ? 2000u : limit);
            for (const auto& e : m.audio_catalog) {
                if (!needle.empty()) {
                    std::string hay;
                    for (unsigned char c : e.name) hay.push_back(static_cast<char>(std::tolower(c)));
                    if (hay.find(needle) == std::string::npos) continue;
                }
                ++total;
                if (out.size() < cap) out.push_back(e);
            }
            return true;
        };
        r.audio_observed_events = [](void* p, std::vector<bsx::lua::AudioObservedEvent>& out) -> bool {
            out = static_cast<MockWorld*>(p)->audio_observed; return true;
        };
        r.read_ui_state = [](void* p, bsx::lua::UiStateSnapshot& out, std::string&) -> bool {
            out = static_cast<MockWorld*>(p)->ui_state; return true;
        };
        r.audio_post = [](void* p, std::string_view, uint32_t, bool, uint64_t, uint32_t& out_pid, std::string&) -> bool {
            out_pid = static_cast<MockWorld*>(p)->next_audio_playing_id++; return true;
        };
        r.audio_stop = [](void*, bool, uint32_t, std::string&) -> bool { return true; };
        r.audio_set_rtpc = [](void*, std::string_view, uint32_t, bool, float, uint64_t, std::string&) -> bool { return true; };
        r.audio_set_state = [](void*, std::string_view, std::string_view, std::string&) -> bool { return true; };
        r.audio_set_switch = [](void*, std::string_view, std::string_view, uint64_t, std::string&) -> bool { return true; };
        r.set_crash_context = [](const char*) noexcept {};
        r.server_diagnostics = [](void*) -> std::string { return "mock-world"; };
        r.reset_world_observers = [](void* p) {
            static_cast<MockWorld*>(p)->active_vfx.clear();
        };
        r.vfx_take_errors = [](void*, std::vector<std::string>& out) { out.clear(); };
        return r;
    }
};

// A path's UTF-8 text, for printing.
std::string text(const fs::path& path) {
    const auto u8 = path.u8string();
    return std::string(u8.begin(), u8.end());
}

int usage() {
    std::fprintf(stderr, "usage: bsx-lua-run <script folder | scripts folder> [--seconds N] [--no-save] "
                         "[--mock-world] [--fast] [--weapon-draw] [--set Section/Key=value]...\n");
    return 2;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) return usage();
    fs::path source = argv[1]; // the ANSI code page on Windows, as argv is
    double seconds = 3;
    bool save = true;
    bool mock_world = false;
    bool fast = false;
    bool weapon_draw = false;
    Offline offline;
    offline.settings["Lua/HotReload"] = 0;
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--seconds" && i + 1 < argc) seconds = std::atof(argv[++i]);
        else if (arg == "--no-save") save = false;
        else if (arg == "--mock-world") mock_world = true;
        else if (arg == "--fast") fast = true;
        else if (arg == "--weapon-draw") weapon_draw = true;
        else if (arg == "--set" && i + 1 < argc) {
            const std::string value = argv[++i];
            const auto eq = value.find('=');
            if (eq == std::string::npos || value.find('/') > eq) return usage();
            const auto key = value.substr(0, eq), text = value.substr(eq + 1);
            offline.strings[key] = text;
            char* end = nullptr;
            const long number = std::strtol(text.c_str(), &end, 10);
            if (end && !*end && !text.empty()) offline.settings[key] = static_cast<int32_t>(number);
        } else return usage();
    }
    if (!(seconds > 0 && seconds <= 600)) return usage();
    std::error_code ec;
    if (!fs::is_directory(source, ec)) { std::fprintf(stderr, "not a folder: %s\n", argv[1]); return 2; }
    const auto pid = static_cast<unsigned long>(GetCurrentProcessId());
    const auto root = fs::temp_directory_path(ec) / ("bsx-lua-run-" + std::to_string(pid));
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    const auto copy = [&](const fs::path& folder) {
        fs::copy(folder, root / folder.filename(), fs::copy_options::recursive, ec);
        if (ec) std::fprintf(stderr, "cannot copy %s: %s\n", text(folder).c_str(), ec.message().c_str());
    };
    if (fs::exists(source / "script.json")) copy(source);
    else for (const auto& entry : fs::directory_iterator(source, ec)) if (entry.is_directory()) copy(entry.path());
    std::printf("%s run of %s (copied to %s), %.0f s%s\n",
                mock_world ? "mock-world" : "offline",
                text(source).c_str(), text(root).c_str(), seconds,
                fast ? " [fast]" : "");

    MockWorld mock;
    bsx::lua::Requirements requirements;
    if (mock_world) {
        if (offline.settings.find("Lua/SnapshotProvider") == offline.settings.end())
            offline.settings["Lua/SnapshotProvider"] = 1;
        if (offline.settings.find("Lua/ServerCommands") == offline.settings.end())
            offline.settings["Lua/ServerCommands"] = 1;
        offline.enable_mock_services();
        for (const auto& entry : fs::directory_iterator(root, ec)) {
            if (!entry.is_directory()) continue;
            const auto folder = text(entry.path().filename());
            try {
                const auto snap = bsx::lua::Directory(entry.path()).changes_snapshot();
                const auto digest = bsx::lua::changes_fingerprint(snap);
                offline.settings["Changes/" + folder] = 1;
                offline.strings["Changes.SHA256/" + folder] = digest;
            } catch (const std::exception& e) {
                std::fprintf(stderr, "warning: could not approve mock Changes for %s: %s\n", folder.c_str(), e.what());
            }
        }
        requirements = mock.requirements();
    } else {
        requirements.require_ids = no_ids;
        requirements.address = no_address;
        requirements.value = no_value;
    }

    bool started = true;
    bool all_on = true;
    {
        bsx::lua::Host host(offline.api, root, requirements, bsx::lua::configured_limits(offline.api));
        if (!host.start()) {
            std::fprintf(stderr, "the host did not start\n");
            started = false;
        } else {
            offline.send(BSX_EVENT_PLUGINS_LOADED);
            const auto start = std::chrono::steady_clock::now();
            const auto frames = (std::max<uint64_t>)(1, static_cast<uint64_t>(std::ceil(seconds * 60.0)));
            const auto trigger_frame = (std::min<uint64_t>)(frames, (fast || frames < 60) ? 5 : 60);
            const auto draw_frame = (std::min<uint64_t>)(frames, trigger_frame + 2);
            const auto sheathe_frame = (std::min<uint64_t>)(frames, trigger_frame + 6);
            for (uint64_t frame = 1; frame <= frames; ++frame) {
                if (mock_world && weapon_draw && frames > trigger_frame + 1) {
                    if (frame == draw_frame) mock.weapon_out = true;
                    if (sheathe_frame > draw_frame && frame == sheathe_frame) mock.weapon_out = false;
                }
                bsx_frame_event e{sizeof e, frame};
                offline.send(BSX_EVENT_FRAME, &e);
                if (frame == trigger_frame) {
                    if (save) {
                        bsx_save_load_event load{sizeof load, 0x7FFFFFFFFFFFFFFFull, 1, 0};
                        offline.send(BSX_EVENT_SAVE_LOAD, &load);
                        bsx_save_loaded_event loaded{sizeof loaded, 1, 1, 0x7FFFFFFFFFFFFFFFull, nullptr};
                        offline.send(BSX_EVENT_SAVE_LOADED, &loaded);
                    }
                    if (mock_world) {
                        offline.notify_cosave_world_ready();
                        bsx_world_ready_event wr{sizeof wr, 1, reinterpret_cast<void*>(mock.world.controlled), 1, save ? 1u : 0u};
                        offline.send(BSX_EVENT_WORLD_READY, &wr);
                    }
                }
                if (!fast) {
                    std::this_thread::sleep_until(start + std::chrono::microseconds(frame * 16667));
                }
            }
            std::printf("\nscripts at the end:\n");
            for (const auto& s : host.status()) {
                std::printf("  %s (%s): %s; peak memory %zu bytes, last callback %.2f ms%s%s\n", s.folder.c_str(),
                            s.name.c_str(), s.state.c_str(), s.peak_memory, s.last_callback_ms,
                            s.error_count ? ", last error: " : "", s.error_count ? s.last_error.c_str() : "");
                if (s.state.rfind("on", 0) != 0) all_on = false;
                if (mock_world && s.error_count > 0) all_on = false;
            }
            if (mock_world) {
                if (auto* ui = host.ui_v2_service()) {
                    std::vector<bsx_lua_ui_panel_v2> panels(BSX_LUA_UI_MAX_PANELS);
                    const auto count = ui->snapshot(ui->context, panels.data(), panels.size());
                    const auto shown = (std::min<std::size_t>)(count, panels.size());
                    std::printf("\nui panels: %zu\n", count);
                    for (std::size_t i = 0; i < shown; ++i) {
                        std::printf("  [%s] %s (%u/%u widgets)\n",
                                    panels[i].owner, panels[i].title,
                                    panels[i].widget_count, BSX_LUA_UI_MAX_WIDGETS);
                    }
                }
                if (auto* toasts = host.toast_service()) {
                    std::vector<bsx_lua_toast_v1> items(BSX_LUA_TOAST_MAX_ACTIVE);
                    const auto count = toasts->snapshot(toasts->context, items.data(), items.size());
                    if (count > 0) {
                        const auto shown = (std::min<std::size_t>)(count, items.size());
                        std::printf("toasts: %zu\n", count);
                        for (std::size_t i = 0; i < shown; ++i) {
                            std::printf("  [%s] %s\n", items[i].owner, items[i].text);
                        }
                    }
                }
            }
        }
    }
    fs::remove_all(root, ec);
    if (!started) return 1;
    std::printf("%s\n", mock_world
        ? "Mock-world run only: simulated snapshot/server state. Verify in game too."
        : "Offline run only: no game, so game reads and changes were refused. Check in game too.");
    return all_on ? 0 : 1;
}
