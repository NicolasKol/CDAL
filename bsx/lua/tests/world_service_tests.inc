void world_service_test(const fs::path&) {
    // Explicit SnapshotProvider=0 and default ServerCommands=0 keep BSX.World/1 gated off.
    {
        ServerCommandsFixture fix;
        Fake fake;
        fake.settings["SnapshotProvider"] = 0;
        Host host(fake.api, fs::path(), fix.requirements(), configured_limits(fake.api));
        CHECK(host.start());
        fake.frame(1);
        const auto* ws = host.world_service();
        CHECK(ws && ws->struct_size >= sizeof(*ws) && ws->api_version == 1);

        char err[256]{};
        bsx_world_player_state_v1 ps{sizeof(ps)};
        CHECK(ws->snapshot_player_state(ws->context, &ps, err, sizeof(err)) == BSX_E_UNAVAILABLE);
        CHECK(std::string(err).find("SnapshotProvider=1") != std::string::npos);

        CHECK(ws->queue_stat_add(ws->context, 0, 100, err, sizeof(err)) == BSX_E_UNAVAILABLE);
        CHECK(std::string(err).find("ServerCommands=1") != std::string::npos);

        // Wrong struct_size or null args must return BSX_E_ARGS.
        bsx_world_player_state_v1 bad_ps{};
        bad_ps.struct_size = 4;
        CHECK(ws->snapshot_player_state(ws->context, &bad_ps, err, sizeof(err)) == BSX_E_ARGS);
        bsx_world_weather_v1 bad_w{};
        CHECK(ws->snapshot_weather(ws->context, &bad_w, err, sizeof(err)) == BSX_E_ARGS);
        bsx_world_stat_v1 bad_st{};
        CHECK(ws->read_stat(ws->context, 0, 0, &bad_st, err, sizeof(err)) == BSX_E_ARGS);
        CHECK(ws->snapshot_actors(ws->context, nullptr, 4, nullptr, nullptr, err, sizeof(err)) == BSX_E_ARGS);
    }

    // Enabled SnapshotProvider=1 + ServerCommands=1: requires WORLD_READY, game thread, exact build, and valid bounds.
    {
        // Wire server queue callbacks on top of HostSnapshotFixture cleanly using a dedicated local adapter struct.
        struct DualState {
            HostSnapshotFixture snap;
            ServerCommandsFixture srv;
        } state;
        state.snap.world.weather_mask = 5;
        state.snap.world.has_weather_ctrl = 1;
        state.snap.world.weather_override_count = 2;
        state.snap.world.weather_precipitation = 0.7f;
        state.snap.world.weather_humidity = 0.8f;
        state.snap.world.weather_cloudiness = 0.9f;
        state.snap.world.weather_wind_direction = 45.0f;
        state.snap.world.weather_wind_speed = 12.0f;

        auto r = state.snap.requirements();
        r.user = &state;
        r.exact_build = [](void* p) -> uint32_t { return static_cast<DualState*>(p)->srv.build; };
        r.install_snapshot = [](void* p, std::string& e) -> bool {
            auto& d = *static_cast<DualState*>(p);
            ++d.snap.install_calls;
            if (!d.snap.install_ok) { e = d.snap.install_error; return false; }
            return true;
        };
        r.snapshot_world = [](void* p, uint32_t max_a, WorldSnapshot& out, std::string& e) -> bool {
            auto& d = *static_cast<DualState*>(p);
            ++d.snap.world_calls;
            if (!d.snap.world_ok) { e = d.snap.world_error; return false; }
            out = d.snap.world;
            if (out.actors.size() > max_a) out.actors.resize(max_a);
            return true;
        };
        r.snapshot_stat = [](void* p, std::uintptr_t actor, uint32_t sid, StatSnapshot& out, std::string& e) -> bool {
            auto& d = *static_cast<DualState*>(p);
            ++d.snap.stat_calls;
            if (!d.snap.stat_ok) { e = d.snap.stat_error; return false; }
            CHECK(actor == 0x12340000 && sid == 0);
            out = d.snap.stat;
            return true;
        };
        r.install_server_queue = [](void* p, std::string& e) -> bool {
            auto& d = *static_cast<DualState*>(p);
            ++d.srv.install_calls;
            if (!d.srv.install_ok) { e = d.srv.install_error; return false; }
            return true;
        };
        r.queue_stat_add = [](void* p, uint32_t sid, int64_t delta, std::string&) -> bool {
            auto& s = static_cast<DualState*>(p)->srv;
            ++s.queue_calls; s.queued.emplace_back(sid, delta); return true;
        };
        r.queue_inventory_add = [](void* p, uint16_t row, int64_t count, std::string&) -> bool {
            auto& s = static_cast<DualState*>(p)->srv;
            ++s.queue_calls; s.inv_adds.push_back({row, count}); return true;
        };
        r.queue_inventory_remove = [](void* p, uint16_t b, int16_t sl, int64_t c, std::string&) -> bool {
            auto& s = static_cast<DualState*>(p)->srv;
            ++s.queue_calls; s.inv_removes.push_back({b, sl, c}); return true;
        };
        r.queue_set_time = [](void* p, uint8_t h, uint8_t m, uint8_t sec, bool sd, std::string&) -> bool {
            auto& s = static_cast<DualState*>(p)->srv;
            ++s.queue_calls; s.times.push_back({h, m, sec, sd}); return true;
        };
        r.queue_set_weather = [](void* p, float pr, float hu, float cl, float wd, float ws, float rn, float sn, std::string&) -> bool {
            auto& s = static_cast<DualState*>(p)->srv;
            ++s.queue_calls; s.weathers.push_back({pr, hu, cl, wd, ws, rn, sn}); return true;
        };
        r.queue_reset_weather = [](void* p, std::string&) -> bool {
            auto& s = static_cast<DualState*>(p)->srv;
            ++s.queue_calls; ++s.reset_weather_calls; return true;
        };
        r.queue_teleport = [](void* p, float x, float y, float z, bool hy, float yaw, bool snap, std::string&) -> bool {
            auto& s = static_cast<DualState*>(p)->srv;
            ++s.queue_calls; s.teleports.push_back({x, y, z, hy, yaw, snap}); return true;
        };
        r.reset_server_queue = [](void* p) {
            ++static_cast<DualState*>(p)->srv.reset_calls;
        };

        Fake fake;
        fake.settings["SnapshotProvider"] = 1;
        fake.settings["ServerCommands"] = 1;
        Host host(fake.api, fs::path(), r, configured_limits(fake.api));
        CHECK(host.start());
        fake.frame(1);

        const auto* ws = host.world_service();
        char err[256]{};
        bsx_world_player_state_v1 ps{sizeof(ps)};
        CHECK(ws->snapshot_player_state(ws->context, &ps, err, sizeof(err)) == BSX_E_UNAVAILABLE);
        CHECK(std::string(err) == "world is not ready");
        CHECK(ws->queue_teleport(ws->context, 1.0f, 2.0f, 3.0f, 0, 0.0f, err, sizeof(err)) == BSX_E_UNAVAILABLE);
        CHECK(std::string(err) == "world is not ready");

        bsx_world_ready_event ready{sizeof ready, 0};
        fake.send(BSX_EVENT_WORLD_READY, &ready);
        fake.frame(2);

        // Read snapshots on game thread.
        CHECK(ws->snapshot_player_state(ws->context, &ps, err, sizeof(err)) == BSX_OK);
        CHECK(ps.world_ready == 1 && ps.controlled_actor == 0x12340000ULL && ps.character_row == 77);
        CHECK(ps.has_position == 1 && ps.position[0] == -100.5 && ps.has_yaw == 1 && ps.yaw_deg == 45.0);

        bsx_world_actor_v1 actors[8]{};
        size_t count = 0, total = 0;
        CHECK(ws->snapshot_actors(ws->context, actors, 8, &count, &total, err, sizeof(err)) == BSX_OK);
        CHECK(count == 3 && total == 3 && actors[0].controlled == 1 && actors[0].kind == BSX_WORLD_ACTOR_NORMAL);

        bsx_world_weather_v1 weather{sizeof(weather)};
        CHECK(ws->snapshot_weather(ws->context, &weather, err, sizeof(err)) == BSX_OK);
        CHECK(weather.has_weather_ctrl == 1 && weather.override_count == 2 &&
              weather.precipitation > 0.69f && weather.weather_mask == 5);

        bsx_world_stat_v1 st{sizeof(st)};
        CHECK(ws->read_stat(ws->context, 0, 0, &st, err, sizeof(err)) == BSX_OK);
        CHECK(st.stat_id == 0 && st.current == 295000 && st.max == 315000);

        // Bounds checks return BSX_E_ARGS.
        CHECK(ws->queue_stat_add(ws->context, 0, 0, err, sizeof(err)) == BSX_E_ARGS);
        CHECK(ws->queue_inventory_add(ws->context, 2075, 0, err, sizeof(err)) == BSX_E_ARGS);
        CHECK(ws->queue_set_time(ws->context, 24, 0, 0, 1, err, sizeof(err)) == BSX_E_ARGS);
        CHECK(ws->queue_set_weather(ws->context, -1.0f, 0, 0, 0, 0, 0, 0, err, sizeof(err)) == BSX_E_ARGS);
        CHECK(ws->queue_teleport(ws->context, 1e8f, 0.0f, 0.0f, 0, 0.0f, err, sizeof(err)) == BSX_E_ARGS);

        // Valid queue_* calls succeed and reach server command hooks.
        CHECK(ws->queue_stat_add(ws->context, 0, 500, err, sizeof(err)) == BSX_OK);
        CHECK(ws->queue_inventory_add(ws->context, 2075, 250, err, sizeof(err)) == BSX_OK);
        CHECK(ws->queue_inventory_remove(ws->context, 0, 2, 1, err, sizeof(err)) == BSX_OK);
        CHECK(ws->queue_set_time(ws->context, 14, 30, 0, 1, err, sizeof(err)) == BSX_OK);
        CHECK(ws->queue_set_weather(ws->context, 0.8f, 0.8f, 0.9f, 90.0f, 5.0f, 0.9f, 0.0f, err, sizeof(err)) == BSX_OK);
        CHECK(ws->queue_reset_weather(ws->context, err, sizeof(err)) == BSX_OK);
        CHECK(ws->queue_teleport(ws->context, 10.0f, 20.0f, 30.0f, 1, 90.0f, err, sizeof(err)) == BSX_OK);
        CHECK(state.srv.queued.size() == 1 && state.srv.queued[0] == std::make_pair(0u, int64_t(500)));
        CHECK(state.srv.inv_adds.size() == 1 && state.srv.inv_adds[0].row == 2075 && state.srv.inv_adds[0].count == 250);
        CHECK(state.srv.inv_removes.size() == 1 && state.srv.inv_removes[0].slot == 2);
        CHECK(state.srv.times.size() == 1 && state.srv.teleports.size() == 1 && state.srv.reset_weather_calls == 1);

        // Wrong-thread access must refuse safely.
        bsx_result thread_ps_res = BSX_OK, thread_cmd_res = BSX_OK;
        std::thread off_thread([&] {
            char terr[128]{};
            bsx_world_player_state_v1 tps{sizeof(tps)};
            thread_ps_res = ws->snapshot_player_state(ws->context, &tps, terr, sizeof(terr));
            thread_cmd_res = ws->queue_reset_weather(ws->context, terr, sizeof(terr));
        });
        off_thread.join();
        CHECK(thread_ps_res == BSX_E_UNAVAILABLE && thread_cmd_res == BSX_E_UNAVAILABLE);

        // Non-exact build refuses server commands cleanly.
        state.srv.build = 0;
        CHECK(ws->queue_stat_add(ws->context, 0, 100, err, sizeof(err)) == BSX_E_UNAVAILABLE);
        CHECK(std::string(err).find("exact game build") != std::string::npos);
    }
}
