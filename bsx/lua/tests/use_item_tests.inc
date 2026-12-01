// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Included after request_tests.inc; all targets and inventory data are synthetic.
struct UseItemFixture : RequestFixture {
    static std::int32_t* use(void* holder, std::int32_t* out, void* actor, std::uint16_t bucket,
                             std::uint16_t index, std::uint64_t amount, std::uint16_t parameter,
                             std::uint32_t* auxiliary) {
        auto& f = *current; ++f.builders;
        CHECK(holder == f.holder && actor == f.actor && bucket == 7 && index == 0);
        CHECK(amount == 1 && parameter == 0xFFFF && *auxiliary == 0xFFFF0000);
        *auxiliary = 0x12340001; // A writable POD diagnostic, not an owned object.
        f.packet_id = f.build == 2976 ? 0xB27 : 0xBF4;
        if (f.mode == "builder-fault") write_bad(1);
        emit(); *out = 0; // Deliberately discard queue result, as the game does.
        bsx_quick_slot_use_after_event e{sizeof(e), holder, actor, bucket, index, parameter, amount, out, *out};
        Fake::current->send(BSX_EVENT_QUICK_SLOT_USE_AFTER, &e);
        return out;
    }
    UseItemFixture() { addresses["UsableItem::Use"] = {reinterpret_cast<std::uintptr_t>(&use), "resolved"}; }
};
std::string use_manifest() {
    std::ifstream in(fs::u8path(BSX_LUA_EXAMPLES_DIR) / "quick_potion/script.json");
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
void use_item_requests(const fs::path& root) {
    for (const std::string mode : {"ok", "skip", "wrong", "multiple", "refused", "cross-thread", "install",
                                   "bucket", "builder-fault", "sender-fault", "sender-throw", "nested-send"}) {
        const auto dir = root / mode;
        UseItemFixture f; f.mode = mode; f.send_status = mode == "refused" ? 81 : 0;
        f.install_failure = mode == "install"; if (mode == "bucket") f.derived_bucket = 8;
        script(dir, "request", R"lua(
            saved_request = function(bucket, index) return game.request.use_item(bucket, index) end
            bsx.on('frame', function(e)
                if e.frame ~= 2 then return end
                local ok, queued, why = pcall(game.request.use_item, 7, 0)
                assert(ok); bsx.log(queued and 'use queued' or why)
            end)
        )lua", use_manifest());
        script(dir, "safe", "bsx.on('frame', function() bsx.log('safe continues') end)");
        Fake fake; approve(fake, dir, "request"); Host h(fake.api, dir, f.requirements()); CHECK(h.start()); fake.frame();
        CHECK(HostTestAccess::request_refused(h, "game thread", true));
        CHECK(HostTestAccess::request_refused(h, "permission", false, true));
        CHECK(HostTestAccess::request_refused(h, "unload", false, false, true));
        RequestObservation outer; in_flight_request = &outer;
        CHECK(HostTestAccess::request_refused(h, "already in flight"));
        CHECK(in_flight_request == &outer); in_flight_request = nullptr;
        CHECK(f.installs == 0 && f.builders == 0);
        fake.frame(2); CHECK(in_flight_request == nullptr && fake.logged("safe continues"));
        const bool fault = mode.find("fault") != std::string::npos || mode == "sender-throw";
        if (mode == "ok") CHECK(fake.logged("use queued"));
        else if (fault) CHECK(fake.logged("native item-use request") && h.status()[0].state.find("off:") == 0);
        else {
            on(h, 2);
            const std::map<std::string, std::string> reasons{{"skip","did not send"},{"wrong","unexpected packet"},
                {"multiple","multiple packets"},{"refused","refused the queue"},{"cross-thread","did not send"},
                {"install","fake conflict owner"},{"bucket","different inventory bucket"},{"nested-send","multiple packets"}};
            CHECK(fake.logged(reasons.at(mode)));
        }
        CHECK(f.constructs == 0 && f.copies == 0 && f.destroys == 0);
        const auto calls = f.builders; fake.frame(3); CHECK(f.builders == calls);
    }
    for (auto build : {2976u, 3392u, 3424u, 3446u, 3460u, 3462u, 9999u}) {
        const auto dir = root / std::to_string(build); UseItemFixture f; f.build = build;
        script(dir, "request", R"lua(
            assert(game.request.use_item(7,0))
            assert(game.request.use_item(7,0,2)==nil)
            for _, v in ipairs({-1,0.5,'1',math.huge,0/0,65535}) do
                assert(game.request.use_item(v,0)==nil)
                assert(game.request.use_item(7,v)==nil)
            end
            saved_request=function(bucket,index) return game.request.use_item(bucket,index) end
        )lua", use_manifest());
        Fake fake; approve(fake,dir,"request"); Host h(fake.api,dir,f.requirements()); CHECK(h.start()); fake.frame(); on(h);
        CHECK(f.builders == 1 && f.send_calls == 1 && f.installs == 1);
        f.global = 0; CHECK(HostTestAccess::request_refused(h,"no world")); f.global = f.at(f.world);
        f.set(f.holder,8,std::uintptr_t(1)); CHECK(HostTestAccess::request_refused(h,"owner differs"));
        f.set(f.holder,8,f.at(f.actor));
        f.set(f.slots0,8,std::uint16_t(0xFFFF)); CHECK(HostTestAccess::request_refused(h,"slot is empty"));
        f.set(f.slots0,8,std::uint16_t(1980));
        f.set(f.bucket0,0,std::uintptr_t(1)); CHECK(HostTestAccess::request_refused(h,"unreadable"));
        f.set(f.bucket0,0,f.at(f.slots0));
        f.build=0; CHECK(HostTestAccess::request_refused(h,"exact checked game build"));
        CHECK(f.builders == 1 && f.send_calls == 1);
    }
    for (const std::string mode : {"no-approval", "stale", "undeclared"}) {
        const auto dir = root / mode; UseItemFixture data; Fake fake;
        auto json = use_manifest();
        if (mode == "undeclared") {
            const auto pos = json.find("\"UsableItem::Use\", "); CHECK(pos != std::string::npos);
            json.erase(pos, std::strlen("\"UsableItem::Use\", "));
        }
        script(dir,"request",mode == "undeclared" ?
            "local ok,why=game.request.use_item(7,0); assert(not ok and string.find(why,'not listed',1,true))" :
            "assert(game.request==nil)",json);
        if (mode != "no-approval") approve(fake,dir,"request");
        if (mode == "stale") put(dir/"request/new.txt","approval invalidation");
        Host h(fake.api,dir,data.requirements()); CHECK(h.start()); fake.frame();
        CHECK(h.status()[0].state.find("on") == 0 && data.builders == 0 && data.installs == 0);
    }
}
void use_item_after(const fs::path& root) {
    script(root,"observe",R"lua(
        bsx.on('quick_slot_use_after',function(e)
            assert(e.storage==7 and e.index==0 and e.use_parameter==65535)
            assert(e.amount=='18446744073709551615' and e.result==-91)
            assert(e.actor==nil and e.holder==nil and e.native_result==nil)
            bsx.log('copied item-use return')
        end)
    )lua",R"({"name":"Observe","version":"1","lua_api":3})");
    {
        Fake fake; Host h(fake.api,root); CHECK(h.start()); fake.frame(); on(h);
        bsx_quick_slot_use_after_event e{sizeof(e),reinterpret_cast<void*>(1),reinterpret_cast<void*>(2),7,0,65535,
                                        UINT64_MAX,reinterpret_cast<void*>(3),-91};
        e.struct_size=4; fake.send(BSX_EVENT_QUICK_SLOT_USE_AFTER,&e);
        e.struct_size=sizeof(e);
        std::thread producer([&] { fake.send(BSX_EVENT_QUICK_SLOT_USE_AFTER,&e); }); producer.join();
        e.result=0; CHECK(!fake.logged("copied item-use return"));
        fake.frame(2); on(h); CHECK(fake.logged("copied item-use return"));
    }
    for (const auto api : {2u,3u}) {
        const auto dir=root/std::to_string(api);
        script(dir,"old","assert(not pcall(bsx.on,'quick_slot_use_after',function() end))",
               api==2 ? R"({"name":"Old","version":"1","lua_api":3})" : R"({"name":"Old","version":"1","lua_api":2})");
        Fake old; old.api.api_version=api; Host host(old.api,dir); CHECK(host.start()); old.frame(); on(host);
    }
}
void quick_potion_test(const fs::path& root) {
    for (const std::string mode : {"ok","off","missing-event","timeout","actor-change","save-change","refused","absent"}) {
        const auto dir=root/mode; fs::create_directories(dir);
        fs::copy(fs::u8path(BSX_LUA_EXAMPLES_DIR)/"quick_potion",dir/"quick_potion",fs::copy_options::recursive);
        put(dir/"quick_potion/settings.ini","[QuickPotion]\nItemRow=1980\n");
        UseItemFixture data; if(mode=="refused") data.send_status=9;
        if(mode=="absent") {
            data.set(data.slots0,8,std::uint16_t(1)); data.set(data.slots1,8,std::uint16_t(1));
        }
        Fake fake; if(mode!="off") approve(fake,dir,"quick_potion");
        if(mode=="missing-event") fake.unavailable=BSX_EVENT_QUICK_SLOT_USE_AFTER;
        Host h(fake.api,dir,data.requirements()); CHECK(h.start()); fake.frame();
        bsx_save_loaded_event loaded{sizeof loaded,108,1,5,nullptr};
        fake.send(BSX_EVENT_SAVE_LOADED,&loaded); fake.frame(2);
        bsx_key_event key{}; key.struct_size=sizeof(key); key.virtual_key=117; key.modifiers=5; key.down=1;
        fake.send(BSX_EVENT_KEY,&key); fake.frame(3);
        CHECK(h.status()[0].state.find("on")==0);
        if(mode=="off"||mode=="missing-event"||mode=="absent") { CHECK(data.builders==0); continue; }
        CHECK(data.builders==1);
        if(mode=="refused") { CHECK(fake.logged("refused or uncertain")); fake.frame(4); CHECK(data.builders==1); continue; }
        CHECK(fake.logged("queued row="));
        key.repeat=1; fake.send(BSX_EVENT_KEY,&key); fake.frame(4); CHECK(data.builders==1);
        CHECK(fake.logged("QUICK_SLOT_USE_AFTER (22)") && !fake.logged("row decreased"));
        if(mode=="actor-change") { data.set(data.actor,0x60,std::uint32_t(78)); fake.frame(5); CHECK(fake.logged("player changed")); }
        else if(mode=="save-change") {
            bsx_save_load_event save{sizeof(save),5,108,0}; fake.send(BSX_EVENT_SAVE_LOAD,&save); fake.frame(5);
            CHECK(fake.logged("save request"));
        } else if(mode=="timeout") { fake.frame(605); CHECK(fake.logged("timeout")); }
        else {
            std::int64_t amount=0; std::memcpy(&amount,data.slots0+0x10,8); data.set(data.slots0,0x10,amount-1);
            fake.frame(5); on(h); CHECK(fake.logged("inventory row decreased by one"));
        }
        CHECK(data.builders==1);
    }
}
