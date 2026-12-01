// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
struct HostSnapshotFixture : ReadFixture {
    unsigned install_calls = 0, world_calls = 0, stat_calls = 0;
    bool install_ok = true, world_ok = true, stat_ok = true;
    std::string install_error = "hook install failed";
    std::string world_error = "actor snapshot is stale";
    std::string stat_error = "definition row not loaded";
    WorldSnapshot world;
    StatSnapshot stat;
    MapMarkerSnapshot marker;
    TargetSnapshot target;
    unsigned char char_table[0x60]{}, char_row[0x130]{}, char_provider[0x28]{};
    std::uintptr_t char_global = 0, char_empty = 0, char_vtable[1] = {0x9998}, char_rows[3]{}, char_holder = 0;
    char char_text[64] = "Hero_Kliff";
    HostSnapshotFixture() {
        addresses["ClientActorManager::FindActorScope"] = {0x4001, "resolved"};
        addresses["ClientActorScope::Release"] = {0x4002, "resolved"};
        addresses["ReadLockScope::Acquire"] = {0x4003, "resolved"};
        addresses["ClientActor::GetCutsceneHandle"] = {0x4004, "resolved"};
        char_global = at(char_table);
        char_holder = at(char_text);
        set(char_table, 0, at(char_vtable));
        set(char_table, 8, uint32_t(3));
        set(char_table, 0x58, at(char_rows));
        char_rows[2] = at(char_row);
        set(char_row, 8, uint32_t(77));
        set(char_row, 0, at(&char_holder));
        std::memcpy(text_pool + 24, "Kliff (Loc)", 12);
        set(char_provider, 0x18, uint32_t(24));
        set(char_row, 0x110, at(char_provider));
        addresses["CharacterInfoManager::sInstance"] = {at(&char_global), "resolved"};
        addresses["pa::CharacterInfoManager::vftable"] = {at(char_vtable), "resolved"};
        addresses["CharacterInfoManager::sEmptyRow"] = {at(&char_empty), "resolved"};

        world.sequence = 42;
        world.controlled = 0x12340000;
        world.controlled_key = 0xA0100001u;
        world.total_count = 3;
        world.truncated = true;
        world.has_controlled_dead = true;
        world.controlled_dead = false;
        world.has_cutscene = true;
        world.in_cutscene = false;
        world.cutscene_handle = 0;
        world.has_controlled_character_row = true;
        world.controlled_character_row = 77;
        world.has_controlled_character_name = true;
        world.controlled_character_name = "Hero_Kliff";
        world.has_controlled_display_name = true;
        world.controlled_display_name = "Kliff";
        world.has_controlled_faction = true;
        world.controlled_faction = 4;
        world.has_in_safe_zone = true;
        world.in_safe_zone = true;
        world.has_in_town = true;
        world.in_town = false;
        world.has_weather_mask = true;
        world.weather_mask = 2;
        world.has_active_slot = true;
        world.active_slot_key = 0x1001u;
        world.active_slot_occurrence = 2u;
        world.actors = {
            {0x12340000, 0xA0100001u, true, false, true, true, {-100.5, 25.0, 420.25}},
            {0x12350000, 0xA0100002u, false, true, true, true, {-90.0, 25.0, 400.0}},
            {0x12360000, 0xA0100003u, false, false, false, false, {0.0, 0.0, 0.0}},
        };
        world.actors[0].kind = 1;
        world.actors[0].has_yaw = true;
        world.actors[0].yaw_deg = 45.0;
        world.actors[0].has_character_row = true;
        world.actors[0].character_row = 77;
        world.actors[0].has_character_name = true;
        world.actors[0].character_name = "Hero_Kliff";
        world.actors[0].has_display_name = true;
        world.actors[0].display_name = "Kliff";
        world.actors[0].has_faction = true;
        world.actors[0].faction = 4;
        world.actors[1].kind = 2;
        world.actors[1].has_character_row = true;
        world.actors[1].character_row = 12;
        world.actors[1].has_character_name = true;
        world.actors[1].character_name = "Npc_Blacksmith";
        world.actors[1].has_display_name = true;
        world.actors[1].display_name = "Master Blacksmith";

        stat.stat_id = 0;
        stat.current = 295000;
        stat.stored = 294500;
        stat.base_max = 300000;
        stat.override_max = 15000;
        stat.max = 315000;
        stat.remainder = 123;
    }
    Requirements requirements() {
        auto r = ReadFixture::requirements();
        r.user = this;
        r.install_snapshot = [](void* p, std::string& err) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            ++f.install_calls;
            if (!f.install_ok) { err = f.install_error; return false; }
            return true;
        };
        r.snapshot_world = [](void* p, uint32_t max_actors, WorldSnapshot& out, std::string& err) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            ++f.world_calls;
            if (!f.world_ok) { err = f.world_error; return false; }
            out = f.world;
            if (out.actors.size() > max_actors) out.actors.resize(max_actors);
            return true;
        };
        r.snapshot_stat = [](void* p, std::uintptr_t target_actor, uint32_t stat_id, StatSnapshot& out, std::string& err) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            ++f.stat_calls;
            if (!f.stat_ok) { err = f.stat_error; return false; }
            CHECK((target_actor == 0x12340000 || target_actor == 0x12350000) && stat_id == 0);
            out = f.stat;
            return true;
        };
        r.read_map_marker = [](void* p, MapMarkerSnapshot& out, std::string&) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            out = f.marker;
            return true;
        };
        r.read_target = [](void* p, TargetSnapshot& out, std::string&) -> bool {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            out = f.target;
            return true;
        };
        r.character_display_name_offset = [](void*, std::uintptr_t& out) -> bool {
            out = 0x110;
            return true;
        };
        r.reset_map_marker = [](void* p) {
            auto& f = *static_cast<HostSnapshotFixture*>(p);
            f.marker = {};
            f.target = {};
        };
        return r;
    }
};

void snapshot_provider_test(const fs::path& root) {
    // Default config enables read-only SnapshotProvider=1, while explicit SnapshotProvider=0 disables it.
    {
        Fake cfg_fake;
        CHECK(configured_limits(cfg_fake.api).snapshot_provider);
        cfg_fake.settings["SnapshotProvider"] = 0;
        CHECK(!configured_limits(cfg_fake.api).snapshot_provider);
        cfg_fake.settings["SnapshotProvider"] = 1;
        CHECK(configured_limits(cfg_fake.api).snapshot_provider);
    }
    {
        HostSnapshotFixture f;
        const auto dir = root / "explicit_off";
        script(dir, "snap", R"lua(
            local v, r = game.actors(8)
            assert(v == nil and r:find('not verified', 1, true))
            v, r = game.position(1)
            assert(v == nil and r:find('not verified', 1, true))
            v, r = game.stats.read(1, 0)
            assert(v == nil and r:find('not verified', 1, true))
            v, r = game.in_cutscene()
            assert(v == nil and r:find('not verified', 1, true))
            v, r = game.player_state()
            assert(v == nil and r:find('lock-free', 1, true))
        )lua", f.manifest());
        Fake fake;
        fake.settings["SnapshotProvider"] = 0;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start()); fake.frame(); on(host);
        CHECK(f.install_calls == 0 && f.world_calls == 0 && f.stat_calls == 0);
    }
    // Enabled via [Lua] SnapshotProvider=1: gated by world_ready, tracks movie/battle/reset, returns snapshots.
    {
        HostSnapshotFixture f;
        const auto dir = root / "enabled";
        script(dir, "snap", R"lua(
            step = 0
            bsx.on('frame', function(e)
                step = step + 1
                if e.frame == 1 then
                    local v, r = game.actors(32)
                    assert(v == nil and r == 'world is not ready')
                    v, r = game.player_state()
                    assert(v == nil and r == 'world is not ready')
                    bsx.log('frame1 ok')
                elseif e.frame == 2 then
                    local actors = assert(game.actors(32))
                    assert(#actors == 3 and actors.total == 3 and actors.truncated == true and actors.sequence == 42)
                    assert(actors[1].actor == 0x12340000 and actors[1].key == 0xA0100001 and actors[1].controlled == true and actors[1].dead == false)
                    assert(actors[1].kind == 'normal' and actors[1].yaw_deg == 45.0 and actors[1].distance == 0)
                    assert(actors[1].character_row == 77 and actors[1].character_name == 'Hero_Kliff' and actors[1].display_name == 'Kliff' and actors[1].faction == 4)
                    assert(actors[2].dead == true and actors[2].kind == 'child' and actors[2].character_row == 12 and actors[2].character_name == 'Npc_Blacksmith' and actors[2].display_name == 'Master Blacksmith' and actors[2].faction == nil)
                    assert(game.character_display_name(2) == 'Kliff (Loc)')
                    assert(actors[2].distance and math.abs(actors[2].distance - math.sqrt(10.5 * 10.5 + 20.25 * 20.25)) < 1e-9)
                    assert(actors[3].dead == nil and actors[3].x == nil and actors[3].kind == 'other' and actors[3].distance == nil)
                    local pos = assert(game.position(actors[1].actor))
                    assert(pos.x == -100.5 and pos.y == 25.0 and pos.z == 420.25 and pos.yaw_deg == 45.0)
                    local np, nr = game.position(actors[3].actor)
                    assert(np == nil and nr == 'actor position unavailable')
                    local mp, mr = game.position(0x9999)
                    assert(mp == nil and mr == 'actor is not in the current snapshot')
                    local st = assert(game.stats.read(actors[1].actor, 0))
                    assert(st.stat_id == 0 and st.current == 295000 and st.stored == 294500 and st.max == 315000 and st.base_max == 300000 and st.override_max == 15000 and st.remainder == 123)
                    assert(game.in_cutscene() == false)
                    local ps = assert(game.player_state())
                    assert(ps.world_ready == true and ps.in_movie == false and ps.dead == false and ps.in_cutscene == false and ps.in_battle == nil)
                    assert(ps.character_row == 77 and ps.character_name == 'Hero_Kliff' and ps.display_name == 'Kliff' and ps.faction == 4 and ps.in_safe_zone == true and ps.in_town == false and ps.weather_mask == 2)
                    assert(ps.active_slot_key == 0x1001 and ps.active_slot_occurrence == 2)
                    local mv, mr = game.world.map_marker()
                    assert(mv == nil and mr == 'no map marker set yet')
                    local tv = assert(game.world.target())
                    assert(tv.actor_key == 0 and tv.actor == nil)
                    bsx.log('frame2 ok')
                elseif e.frame == 3 then
                    assert(game.in_cutscene() == true)
                    local ps = assert(game.player_state())
                    assert(ps.in_movie == true and ps.in_cutscene == false and ps.in_battle == true)
                    local pin = assert(game.world.map_marker())
                    assert(pin.x == 123.5 and pin.y == 45.25 and pin.z == -678.0 and pin.sequence == 7 and pin.age_ms == 15)
                    local tv = assert(game.world.target())
                    assert(tv.actor_key == 0xA0100002 and tv.sequence == 4 and tv.age_ms == 22)
                    assert(tv.actor and tv.actor.display_name == 'Master Blacksmith' and tv.actor.character_name == 'Npc_Blacksmith')
                    bsx.log('frame3 ok')
                elseif e.frame == 4 then
                    assert(game.in_cutscene() == false)
                    local ps = assert(game.player_state())
                    assert(ps.in_movie == false and ps.in_battle == false)
                    bsx.log('frame4 ok')
                elseif e.frame == 5 then
                    local v, r = game.actors(8)
                    assert(v == nil and r == 'world is not ready')
                    local mv, _ = game.world.map_marker()
                    assert(mv == nil)
                    local tv, tr = game.world.target()
                    assert(tv == nil and tr == 'world is not ready')
                    bsx.log('frame5 ok')
                end
            end)
        )lua", f.manifest());
        Fake fake; fake.settings["SnapshotProvider"] = 1;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start());
        fake.frame(1); on(host); CHECK(fake.logged("frame1 ok"));
        CHECK(f.install_calls == 1 && f.world_calls == 0);

        bsx_world_ready_event ready{sizeof ready, 0};
        fake.send(BSX_EVENT_WORLD_READY, &ready);
        fake.frame(2); on(host); CHECK(fake.logged("frame2 ok"));

        bsx_movie_event movie{}; movie.struct_size = sizeof movie;
        bsx_battle_state_event battle{sizeof battle, nullptr, 1};
        f.marker = {true, 123.5f, 45.25f, -678.0f, 7, 15};
        f.target = {0xA0100002u, 4u, 22u};
        fake.send(BSX_EVENT_MOVIE, &movie);
        fake.send(BSX_EVENT_BATTLE_STATE, &battle);
        fake.frame(3); on(host); CHECK(fake.logged("frame3 ok"));

        bsx_movie_after_event movie_after{}; movie_after.struct_size = sizeof movie_after;
        bsx_battle_state_after_event battle_after{sizeof battle_after, nullptr, 0};
        fake.send(BSX_EVENT_MOVIE_AFTER, &movie_after);
        fake.send(BSX_EVENT_BATTLE_STATE_AFTER, &battle_after);
        fake.frame(4); on(host); CHECK(fake.logged("frame4 ok"));

        bsx_save_load_event load{sizeof load, 1, 108, 0};
        fake.send(BSX_EVENT_SAVE_LOAD, &load);
        fake.frame(5); on(host); CHECK(fake.logged("frame5 ok"));

        // Wrong-thread check through internal Host state access.
        fake.send(BSX_EVENT_WORLD_READY, &ready);
        CHECK(HostTestAccess::wrong_snapshot_thread(host));
    }
    // Install failure surfaces install_error cleanly without crashing.
    {
        HostSnapshotFixture f;
        f.install_ok = false;
        const auto dir = root / "install_fail";
        script(dir, "snap", R"lua(
            bsx.on('frame', function(e)
                if e.frame == 1 then
                    local v, r = game.actors(8)
                    assert(v == nil and r == 'hook install failed')
                    bsx.log('install fail ok')
                end
            end)
        )lua", f.manifest());
        Fake fake; fake.settings["SnapshotProvider"] = 1;
        Host host(fake.api, dir, f.requirements(), configured_limits(fake.api));
        CHECK(host.start());
        bsx_world_ready_event ready{sizeof ready, 0};
        fake.send(BSX_EVENT_WORLD_READY, &ready);
        fake.frame(1); on(host);
        CHECK(fake.logged("install fail ok") && fake.logged("Lua snapshot provider disabled: hook install failed"));
    }
}
