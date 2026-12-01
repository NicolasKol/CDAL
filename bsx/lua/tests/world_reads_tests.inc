// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Separate groups keep the world-reading fixtures inside CTest's normal timeout.
struct WorldReadCases {
    fs::path root;
    unsigned serial = 0;
    const std::string prelude = R"lua(
        local function fails(fn, expected)
            local result, why = fn()
            assert(result == nil and type(why) == 'string' and string.find(why, expected, 1, true), tostring(why))
        end
    )lua";
    explicit WorldReadCases(const fs::path& path) : root(path) {}
    fs::path next() { return root / std::to_string(++serial); }
    void run(ReadFixture& data, const std::string& source, const std::string& json = "") {
        const auto dir = next();
        script(dir,"world",prelude + source,json.empty() ? data.manifest() : json);
        Fake fake; Host host(fake.api,dir,data.requirements()); CHECK(host.start()); fake.frame();
        try { on(host); } catch (...) { for (const auto& log : fake.logs) std::cerr << log << '\n'; throw; }
    }
};

void world_reads(const fs::path& root) {
    WorldReadCases test(root);
    for (uint32_t build : {2976,3392,3424,3446,3460,3462,3479,9999}) {
        ReadFixture d(build);
        test.run(d,R"lua(
            local t=assert(game.time())
            assert(t.day==8 and t.hour==12 and t.minute==34 and t.day_mod_7==1 and t.progress_multiplier==25)
            assert(game.weather.dust_base_unclamped()==3.25)
            fails(function() return game.weather.dust_base_unclamped(1) end,'takes no arguments')
        )lua");
    }
    { ReadFixture d; d.field_time[5]=1 | (0xABu << 8);
      test.run(d,"local t=assert(game.time()); assert(t.day_mod_7==1 and t.progress_multiplier==0)");
      d.field_time[5] |= 0xFFFFu << 16;
      test.run(d,"local t=assert(game.time()); assert(t.day_mod_7==1 and t.progress_multiplier==65535)"); }
    { ReadFixture d; d.values["Climate::DustTermA"].value=0; d.values["Climate::DustTermB"].value=4;
      d.set(d.climate,0x138,INFINITY); d.set(d.climate,0x1AC,INFINITY);
      d.set(d.climate,0,-5.0f); d.set(d.climate,4,2.0f);
      test.run(d,"assert(game.weather.dust_base_unclamped()==-3)");
      d.set(d.climate,0,50.0f); d.set(d.climate,4,40.0f);
      test.run(d,"assert(game.weather.dust_base_unclamped()==90)"); }
    { ReadFixture d; d.set(d.climate,0x138,INFINITY); test.run(d,"fails(game.weather.dust_base_unclamped,'invalid weather dust fields')"); }
    { ReadFixture d; d.set(d.climate,0x1AC,std::numeric_limits<float>::quiet_NaN());
      test.run(d,"fails(game.weather.dust_base_unclamped,'invalid weather dust fields')"); }
    { ReadFixture d; d.set(d.climate,0x138,std::numeric_limits<float>::max());
      d.set(d.climate,0x1AC,std::numeric_limits<float>::max());
      test.run(d,"fails(game.weather.dust_base_unclamped,'invalid weather dust fields')"); }
    { ReadFixture d; d.global=0; test.run(d,"fails(game.weather.dust_base_unclamped,'no world yet')"); }
    { ReadFixture d; d.global=1; test.run(d,"fails(game.weather.dust_base_unclamped,'unreadable')"); }
    { ReadFixture d; d.set(d.resource,0x20,std::uintptr_t(1));
      test.run(d,"fails(game.weather.dust_base_unclamped,'unreadable')"); }
    for (bool root_change : {false, true}) {
        ReadFixture d; DustReadMutation mutation(d,root_change);
        const auto dir=test.next();
        script(dir,"dust_race",test.prelude+"fails(game.weather.dust_base_unclamped,'changed during read')",d.manifest());
        Fake fake; Host host(fake.api,dir,d.requirements()); HostTestAccess::read_query(host,DustReadMutation::query);
        CHECK(host.start()); fake.frame(); on(host); CHECK(mutation.changed);
    }
    { ReadFixture d; test.run(d,"assert(game.time==nil and game.weather==nil)",
      R"({"name":"Reads","version":"1","lua_api":2})"); }
    { ReadFixture d; d.build=0;
      test.run(d,"fails(game.time,'exact checked'); fails(game.weather.dust_base_unclamped,'exact checked')"); }
}

void world_requirements(const fs::path& root, bool terms) {
    WorldReadCases test(root);
    const auto ids = terms
        ? std::vector<std::string>{"WeatherResource::Climate", "Climate::DustTermA", "Climate::DustTermB"}
        : std::vector<std::string>{"WorldSystem::RenderManager", "RenderManager::WeatherState", "WeatherState::Resource"};
    for (const auto& id : ids) {
        ReadFixture d; const auto saved=d.values.at(id); const auto declared=d.manifest();
        d.values.erase(id); const auto unlisted=d.manifest(); d.values[id]=saved;
        test.run(d,"fails(game.weather.dust_base_unclamped,'not listed')",unlisted);
        d.values[id]={false,0,"unresolved"}; test.run(d,"fails(game.weather.dust_base_unclamped,'unresolved')");
        d.values[id]=saved; d.values[id].status="scanned"; test.run(d,"fails(game.weather.dust_base_unclamped,'scanned')");
        d.values.erase(id); const auto dir=test.next();
        script(dir,"missing","error('must not run')",declared);
        Fake fake; Host host(fake.api,dir,d.requirements()); CHECK(host.start()); fake.frame(); off(host,"needs "+id);
    }
    if (!terms) return;
    { ReadFixture d; d.addresses["FieldTime::sClientTime"].status="scanned"; test.run(d,"fails(game.time,'scanned')"); }
    { ReadFixture d; d.addresses["WorldSystem::sInstance"].status="scanned";
      test.run(d,"fails(game.weather.dust_base_unclamped,'scanned')"); }
    { ReadFixture d; d.addresses["WorldSystem::sInstance"]={0,"unresolved"};
      test.run(d,"fails(game.weather.dust_base_unclamped,'unresolved')"); }
    { ReadFixture d; d.global=1;
      test.run(d,"fails(game.weather.dust_base_unclamped,'not listed')",
        R"({"name":"Reads","version":"1","lua_api":3})");
      const auto declared=d.manifest(); d.addresses.erase("WorldSystem::sInstance");
      const auto dir=test.next(); script(dir,"missing","error('must not run')",declared);
      Fake fake; Host host(fake.api,dir,d.requirements()); CHECK(host.start()); fake.frame();
      off(host,"needs WorldSystem::sInstance"); }
    { ReadFixture d; const auto a=d.values.at("Climate::DustTermA"), b=d.values.at("Climate::DustTermB");
      d.values.erase("Climate::DustTermA"); d.values.erase("Climate::DustTermB");
      const auto without_dust=d.manifest(); d.values["Climate::DustTermA"]=a; d.values["Climate::DustTermB"]=b;
      test.run(d,"local w=assert(game.weather()); assert(w.rain_base==0.25 and w.snow_base==0.5); "
                 "fails(game.weather.dust_base_unclamped,'not listed')",without_dust); }
    { ReadFixture d; const auto a=d.values.at("Climate::DustTermA");
      d.values.erase("Climate::DustTermA"); const auto unlisted=d.manifest();
      d.values["Climate::DustTermA"]=a; d.global=1;
      test.run(d,"fails(game.weather.dust_base_unclamped,'not listed')",unlisted);
      d.values["Climate::DustTermA"].status="scanned"; test.run(d,"fails(game.weather.dust_base_unclamped,'scanned')"); }
}
