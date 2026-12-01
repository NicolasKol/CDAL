// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "policy_detours.hpp"
#include <limits>
extern "C" float bsx_lua_policy_register_leaf(void*);
extern "C" void bsx_lua_policy_register_probe(float (*)(void*), void*, void*);
struct PolicyFixture : ReadFixture {
    static PolicyFixture* current;
    std::shared_ptr<Policies> policies;
    std::unique_ptr<PrecipitationBinding> binding;
    unsigned installs = 0;
    bool install_failure = false, throws = false;
    std::atomic<unsigned> calls{0};
    std::atomic<void*> argument{nullptr};
    float result = 8;
    std::mutex mutex;
    std::condition_variable cv;
    bool block = false, entered = false, resume = false;
    explicit PolicyFixture(uint32_t version = 3460) : ReadFixture(version) {
        current = this;
        for (const char* name : {"Weather::GetRainIntensity", "Weather::GetSnowIntensity"})
            addresses[name] = {reinterpret_cast<std::uintptr_t>(original), "resolved"};
    }
    ~PolicyFixture() { precipitation_binding = nullptr; }
    static float original(void* context) {
        auto& f = *current; ++f.calls; f.argument = context;
        if (f.throws) throw std::runtime_error("original chain exception");
        if (f.block) {
            std::unique_lock<std::mutex> lock(f.mutex);
            f.entered = true; f.cv.notify_one();
            f.cv.wait(lock, [&] { return f.resume; });
        }
        return f.result;
    }
    Requirements requirements() {
        auto req = ReadFixture::requirements();
        req.install_policy = [](void* p, PolicyId id, const std::shared_ptr<Policies>& store, std::string& why) {
            auto& f = *static_cast<PolicyFixture*>(p);
            CHECK(id == PolicyId::precipitation);
            if (f.install_failure) { why = "fake hook conflict"; return false; }
            if (!f.policies) {
                ++f.installs; f.policies = store;
                f.binding = std::make_unique<PrecipitationBinding>(PrecipitationBinding{*store,
                    {at(&f.global), 0xE0, f.build == 2976 ? 0xF68u : 0xF70u}});
                precipitation_binding = f.binding.get();
                bsx_lua_rain_next = reinterpret_cast<void*>(original);
                bsx_lua_snow_next = reinterpret_cast<void*>(original);
            }
            CHECK(f.policies == store);
            return true;
        };
        return req;
    }
    std::string manifest() const {
        auto out = ReadFixture::manifest(); out.insert(1, "\"changes\":true,"); return out;
    }
};
PolicyFixture* PolicyFixture::current = nullptr;
void policy_chain(const fs::path&) {
    PolicyFixture f;
    auto values = std::make_shared<Policies>(); std::string why;
    CHECK(f.requirements().install_policy(&f, PolicyId::precipitation, values, why));
    auto& policy = values->precipitation;
    CHECK(bsx_lua_rain_detour(f.weather) == 8 && f.calls == 1 && f.argument == f.weather);
    policy.publish(&f, "owner", {0.5f, 0.25f});
    CHECK(bsx_lua_rain_detour(f.weather) == 4 && f.calls == 2);
    CHECK(bsx_lua_snow_detour(f.weather) == 2 && f.calls == 3);
    CHECK(bsx_lua_rain_detour(f.actor) == 8 && f.argument == f.actor && f.calls == 4);
    CHECK(bsx_lua_rain_detour(nullptr) == 8 && f.argument == nullptr && f.calls == 5);
    const auto world = f.global;
    for (const auto invalid : {std::uintptr_t(0), std::uintptr_t(1), UINTPTR_MAX}) {
        f.global = invalid; CHECK(bsx_lua_rain_detour(f.weather) == 8);
    }
    f.global = world;
    f.set(f.render, 0xF70, f.at(f.actor)); CHECK(bsx_lua_rain_detour(f.weather) == 8);
    f.set(f.render, 0xF70, f.at(f.weather));
    for (const auto value : {std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
                             std::numeric_limits<float>::quiet_NaN()}) {
        f.result = value; const auto actual = bsx_lua_rain_detour(f.weather);
        CHECK(std::memcmp(&actual, &value, sizeof value) == 0);
    }
    for (const auto value : {-8.f, -0.f, 0.f, std::numeric_limits<float>::max(),
                             std::numeric_limits<float>::min()}) {
        f.result = value; CHECK(bsx_lua_rain_detour(f.weather) == value * 0.5f);
    }
    // Even an invalid internal publication cannot escape bounded adjustment.
    policy.publish(&f, "owner", {2, 0}); f.result = 8;
    CHECK(bsx_lua_rain_detour(f.weather) == 8);
    policy.publish(&f, "owner", {0.5f, 0.5f});
    f.throws = true; bool caught = false;
    try { bsx_lua_rain_detour(f.weather); } catch (const std::exception& e) { caught = std::string(e.what()) == "original chain exception"; }
    CHECK(caught); f.throws = false; // native wrapper has valid unwind metadata

    // Replacement/reset while original is blocked on a different thread. The
    // adapter samples after forwarding, and never accesses ownership strings.
    for (const bool reset : {false, true}) {
        f.block = true; f.entered = false; f.resume = false; float actual = -1;
        std::thread t([&] { actual = bsx_lua_rain_detour(f.weather); });
        { std::unique_lock<std::mutex> lock(f.mutex); f.cv.wait(lock, [&] { return f.entered; }); }
        if (reset) policy.release(&f); else policy.publish(&f, "owner", {0.25f, 0.75f});
        { std::lock_guard<std::mutex> lock(f.mutex); f.resume = true; f.cv.notify_one(); }
        t.join(); CHECK(actual == (reset ? 8 : 2)); f.block = false;
    }
    std::atomic<bool> done{false}, coherent{true};
    std::thread reader([&] {
        while (!done.load()) if (const auto v = policy.snapshot())
            if (!((v->rain == 0.25f && v->snow == 0.75f) || (v->rain == 0.75f && v->snow == 0.25f))) coherent = false;
    });
    for (unsigned i = 0; i < 20000; ++i) policy.publish(&f, "owner", i % 2 ? Precipitation{0.25f,0.75f} : Precipitation{0.75f,0.25f});
    done = true; reader.join(); CHECK(coherent);

    // Actual native wrapper: preserve every original volatile output, upper
    // XMM0 lanes and flags, including R11 used by checked game callers.
    bsx_lua_rain_next = reinterpret_cast<void*>(bsx_lua_policy_register_leaf);
    bsx_lua_snow_next = reinterpret_cast<void*>(bsx_lua_policy_register_leaf);
    std::array<unsigned char, 0xA0> expected{}, actual{};
    bsx_lua_policy_register_probe(bsx_lua_policy_register_leaf, f.weather, expected.data());
    for (auto detour : {bsx_lua_rain_detour, bsx_lua_snow_detour}) {
        policy.clear(); bsx_lua_policy_register_probe(detour, f.weather, actual.data()); CHECK(actual == expected);
        policy.publish(&f, "owner", {0.5f,0.5f});
        bsx_lua_policy_register_probe(detour, f.weather, actual.data());
        float scaled = 0; std::memcpy(&scaled, actual.data() + 0x40, 4); CHECK(scaled == 4);
        std::memcpy(actual.data() + 0x40, expected.data() + 0x40, 4); CHECK(actual == expected);
    }
}
void policies_test(const fs::path& root) {
    unsigned serial = 0;
    for (const uint32_t build : {2976,3392,3424,3446,3460,3462,9999}) {
        const auto dir = root / std::to_string(++serial);
        PolicyFixture data(build); Fake f; f.settings["Policies/precipitation"] = 1;
        script(dir, "owner", R"lua(
            saved_policy = game.weather.scale_precipitation
            assert(type(game.weather) == 'table' and getmetatable(game.weather) == false)
            local raw = assert(game.weather())
            assert(raw.rain_base == 0.25 and raw.snow_base == 0.5)
            assert(game.weather.scale_precipitation(0.5, 0.25))
            local function refused(a, b)
                local ok, reason = game.weather.scale_precipitation(a, b)
                assert(ok == nil and reason:find('finite numbers', 1, true))
            end
            for _, v in ipairs({-0.001,1.001,0/0,math.huge,-math.huge,'0.5',true,{}}) do
                refused(v,0.5); refused(0.5,v)
            end
            refused(nil,nil)
            assert(not game.weather.scale_precipitation(0,0,0))
            assert(not game.weather.reset_precipitation(1))
        )lua", data.manifest());
        approve(f, dir, "owner");
        {
            Host h(f.api, dir, data.requirements()); CHECK(h.start()); f.frame(); on(h);
            CHECK(data.installs == 1 && bsx_lua_rain_detour(data.weather) == 4 && bsx_lua_snow_detour(data.weather) == 2);
            CHECK(HostTestAccess::policy_refused(h, "FRAME", true));
            CHECK(HostTestAccess::policy_refused(h, "approved", false, true));
            CHECK(HostTestAccess::policy_refused(h, "unload", false, false, true));
        }
        CHECK(!data.policies->precipitation.snapshot()); // Host destruction
    }
    for (const std::string mode : {"ini-off","ini-invalid","no-approval","hash","native-only","scan-only","missing","undeclared","hook-failure","conflict","error","reload","removal","ini-revoke","reset"}) {
        const auto dir = root / mode; PolicyFixture data; Fake f;
        if (mode != "ini-off") f.settings["Policies/precipitation"] = mode == "ini-invalid" ? 2 : 1;
        const bool readonly = mode == "no-approval" || mode == "hash" || mode == "native-only";
        std::string source = readonly ? "assert(game.weather.scale_precipitation == nil and game.weather.reset_precipitation == nil)" :
            "local ok, why = game.weather.scale_precipitation(0.5,0.5); bsx.log(tostring(ok)..' '..tostring(why))";
        if (mode == "error") source += "; error('policy owner error')";
        if (mode == "reset") source += "; assert(game.weather.reset_precipitation()); assert(game.weather.reset_precipitation())";
        std::string json = data.manifest();
        if (mode == "undeclared") json = R"({"name":"Policy","version":"1","lua_api":3,"changes":true})";
        if (mode == "native-only") { json = data.ReadFixture::manifest(); json.insert(1, "\"native\":true,"); }
        script(dir, "a", source, json);
        if (mode != "no-approval" && mode != "native-only") approve(f, dir, "a");
        if (mode == "native-only") {
            f.settings["Native/a"] = 1;
            f.strings["Native.SHA256/a"] = changes_fingerprint(Directory(dir / "a").changes_snapshot());
        }
        if (mode == "hash") put(dir / "a/extra.txt", "changed");
        if (mode == "scan-only") data.build = 0;
        if (mode == "missing") data.addresses.erase("Weather::GetSnowIntensity");
        if (mode == "hook-failure") data.install_failure = true;
        if (mode == "conflict") {
            script(dir, "b", "local ok, why = game.weather.scale_precipitation(0,0); assert(ok == nil and why == 'owned by a'); "
                "ok, why = game.weather.reset_precipitation(); assert(ok == nil and why == 'owned by a')", data.manifest());
            approve(f, dir, "b");
        }
        Host h(f.api, dir, data.requirements()); CHECK(h.start()); f.frame();
        if (mode == "missing") { off(h, "needs Weather::GetSnowIntensity"); CHECK(!data.policies); continue; }
        if (mode == "error") { off(h, "policy owner error"); CHECK(data.policies && !data.policies->precipitation.snapshot()); continue; }
        CHECK(h.status()[0].state.find("on") == 0);
        if (readonly) { CHECK(!data.policies); continue; }
        if (mode == "ini-off" || mode == "ini-invalid") { CHECK(!data.policies && f.logged("policy is off")); continue; }
        if (mode == "scan-only") { CHECK(!data.policies && f.logged("exact checked game build")); continue; }
        if (mode == "undeclared") { CHECK(!data.policies && f.logged("needs_ids")); continue; }
        if (mode == "hook-failure") { CHECK(!data.policies && f.logged("fake hook conflict")); continue; }
        CHECK(data.policies);
        if (mode == "reset") { CHECK(!data.policies->precipitation.snapshot()); continue; }
        CHECK(data.policies->precipitation.snapshot());
        if (mode == "reload") {
            script(dir, "a", "assert(game.weather.scale_precipitation == nil)", data.manifest());
            HostTestAccess::settle(h, "a"); f.frame(2);
            CHECK(!data.policies->precipitation.snapshot());
        } else if (mode == "removal") {
            // Move this test-owned folder within its own test root; no deletion.
            fs::rename(dir / "a", dir / "moved"); HostTestAccess::settle(h, "a"); f.frame(2);
            CHECK(!data.policies->precipitation.snapshot());
        } else if (mode == "ini-revoke") {
            f.settings["Policies/precipitation"] = 0; f.frame(2); CHECK(!data.policies->precipitation.snapshot());
        }
    }
}
void weather_dial_test(const fs::path& root) {
    for (const std::string mode : {"on","off","ini-off","reload"}) {
        const auto dir = root / mode; fs::create_directories(dir);
        fs::copy(fs::u8path(BSX_LUA_EXAMPLES_DIR) / "weather_dial", dir / "weather_dial", fs::copy_options::recursive);
        PolicyFixture data; Fake f;
        if (mode != "off") approve(f, dir, "weather_dial");
        if (mode != "ini-off") f.settings["Policies/precipitation"] = 1;
        Host h(f.api, dir, data.requirements()); CHECK(h.start()); f.frame();
        CHECK(h.status()[0].state.find("on") == 0);
        bsx_key_event key{sizeof key, 0x74, 0x3F, 1, 0, 5, 1, 0};
        auto ignored = key; ignored.modifiers = 0; f.send(BSX_EVENT_KEY, &ignored); // plain F5 is not the chord
        ignored = key; ignored.repeat = 1; f.send(BSX_EVENT_KEY, &ignored);
        ignored = key; ignored.down = 0; f.send(BSX_EVENT_KEY, &ignored);
        ignored = key; ignored.flags = BSX_KEY_RESET; f.send(BSX_EVENT_KEY, &ignored);
        f.frame(2); CHECK(!data.policies);
        std::thread producer([&] { f.send(BSX_EVENT_KEY, &key); }); producer.join(); CHECK(!data.policies);
        f.frame(3);
        if (mode != "off" && mode != "ini-off" && !f.logged("policy factor 100%"))
            for (const auto& line : f.logs) std::cerr << line << '\n';
        if (mode == "off") { CHECK(f.logged("changes approval required") && !data.policies); continue; }
        if (mode == "ini-off") { CHECK(f.logged("policy is off") && !data.policies); continue; }
        CHECK(f.logged("policy factor 100%") && data.policies->precipitation.snapshot()->rain == 1);
        CHECK(f.logged("raw rain_base=0.25 snow_base=0.5"));
        f.send(BSX_EVENT_KEY, &key); f.frame(4); CHECK(data.policies->precipitation.snapshot()->rain == 0.5f);
        f.send(BSX_EVENT_KEY, &key);
        if (mode == "reload") {
            put(dir / "weather_dial/extra.txt", "unapproved"); HostTestAccess::settle(h, "weather_dial");
            f.frame(5); CHECK(!data.policies->precipitation.snapshot()); continue;
        }
        f.frame(5); CHECK(data.policies->precipitation.snapshot()->rain == 0);
        f.send(BSX_EVENT_KEY, &key); f.frame(6); CHECK(data.policies->precipitation.snapshot()->rain == 1);
    }
}
