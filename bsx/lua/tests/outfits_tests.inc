// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
struct SnapshotHotkeys {
    struct Key { uint32_t code, modifiers; bsx_event_fn fn; void* user; bool active=true; };
    std::vector<Key> keys;
    unsigned removed=0;
    bsx_hotkeys_service_v1 api{sizeof(bsx_hotkeys_service_v1),1,
        [](bsx_plugin* self,uint32_t key,uint32_t modifiers,bsx_event_fn fn,void* user,const char*,uint64_t* token) {
            auto& f=*reinterpret_cast<Fake*>(self);
            auto& s=*static_cast<SnapshotHotkeys*>(f.services.at("snapshot-keys"));
            CHECK(modifiers==(BSX_KEY_MOD_CTRL|BSX_KEY_MOD_SHIFT) && key>=0x76 && key<=0x78);
            s.keys.push_back({key,modifiers,fn,user}); *token=s.keys.size(); return BSX_OK;
        },
        [](bsx_plugin* self,uint64_t token) {
            auto& f=*reinterpret_cast<Fake*>(self);
            auto& s=*static_cast<SnapshotHotkeys*>(f.services.at("snapshot-keys"));
            CHECK(token>0 && token<=s.keys.size()); s.keys[token-1].active=false; ++s.removed; return BSX_OK;
        }};
    void attach(Fake& f) { f.services["snapshot-keys"]=this; f.services[BSX_HOTKEYS_SERVICE]=&api; }
    void press(uint32_t key) {
        for(const auto& k:keys) if(k.active && k.code==key) {
            bsx_key_event e{sizeof e,key,0,1,0,k.modifiers,1,0}; k.fn(BSX_EVENT_KEY,&e,k.user); return;
        }
        CHECK(false);
    }
};
struct OutfitFixture : SnapshotFixture {
    static OutfitFixture* current_outfit;
    struct Sent { bool equip; uint16_t tag,index,row; uint64_t item_no; };
    std::vector<Sent> sent;
    static const void* item(void* holder,uint16_t bucket,int16_t index) {
        auto& d=*current_outfit; CHECK(holder==d.holder && bucket==7 && index>=0 && index<4);
        return d.slots0+index*0xC8;
    }
    static uint16_t* bucket(void* holder,uint16_t* out,uint16_t row,uint8_t selector) {
        CHECK(holder==current_outfit->holder && (row==1980 || row==43) && selector==0); *out=7; return out;
    }
    static int32_t* equip_item(void* actor,int32_t* out,const void* view,uint16_t tag) {
        auto& d=*current_outfit; CHECK(actor==d.actor && (tag==3 || tag==4));
        uint16_t index=0,row=0; uint64_t no=0;
        std::memcpy(&index,static_cast<const unsigned char*>(view)+0xCA,2);
        std::memcpy(&row,static_cast<const unsigned char*>(view)+8,2); std::memcpy(&no,view,8);
        CHECK(index<4 && view!=d.slots0+index*0xC8 && std::memcmp(view,d.slots0+index*0xC8,0xC8)==0);
        d.sent.push_back({true,tag,index,row,no}); ++d.builders;
        d.packet_id=d.build==2976?0x86D:0x87B; emit(); *out=0; return out;
    }
    static int32_t* unequip_item(void* actor,int32_t* out,uint16_t tag) {
        auto& d=*current_outfit; CHECK(actor==d.actor && tag==3);
        uint16_t row=0; uint64_t no=0; std::memcpy(&row,d.equipped+8,2); std::memcpy(&no,d.equipped,8);
        d.sent.push_back({false,tag,0,row,no}); ++d.builders;
        d.packet_id=d.build==2976?0x848:0x92F; emit(); *out=0; return out;
    }
    OutfitFixture() {
        current_outfit=this;
        set(slots0,0x10,int64_t(0)); set(slots1,0x10,int64_t(0));
        addresses["Inventory::GetItem"]={reinterpret_cast<std::uintptr_t>(&item),"resolved"};
        addresses["Inventory::GetBucketForItemRow"]={reinterpret_cast<std::uintptr_t>(&bucket),"resolved"};
        addresses["ActorEquipment::RequestEquipItem"]={reinterpret_cast<std::uintptr_t>(&equip_item),"resolved"};
        addresses["ActorEquipment::RequestUnequipItem"]={reinterpret_cast<std::uintptr_t>(&unequip_item),"resolved"};
    }
    void change_outfit(bool two=false) {
        set(slots0,0,uint64_t(333)); set(slots0,0x10,int64_t(1));
        if(two) {
            set(equipped,8,uint16_t(0xFFFF)); set(equipped,0xD0+8,uint16_t(0xFFFF));
            set(slots0,3*0xC8,uint64_t(444)); set(slots0,3*0xC8+8,uint16_t(43)); set(slots0,3*0xC8+0x10,int64_t(1));
        } else set(equipped,0,uint64_t(999));
    }
    void apply_last() {
        const auto& s=sent.back(); const auto at=(s.tag-3)*0xD0;
        if(s.equip) {
            set(equipped,at,s.item_no); set(equipped,at+8,s.row); set(equipped,at+0x10,int64_t(1));
            set(slots0,s.index*0xC8+0x10,int64_t(0));
        } else set(equipped,at+8,uint16_t(0xFFFF));
    }
    void applied(Fake& f, bool controlled=true, uint64_t generation=1) {
        const auto& s=sent.back(); bsx_equipment_applied_event e{};
        e.struct_size=sizeof e; e.generation=generation; e.tag=s.tag; e.row=s.row; e.item_word0=s.item_no; e.count=1;
        e.player_flags=BSX_PLAYER_KNOWN|(controlled?BSX_PLAYER_CONTROLLED:0);
        f.send(s.equip?BSX_EVENT_EQUIP_APPLIED:BSX_EVENT_UNEQUIP_APPLIED,&e);
    }
};
OutfitFixture* OutfitFixture::current_outfit=nullptr;
void outfits_test(const fs::path& root) {
    for(const std::string mode:{"ok","two","off","missing-event","uncertain","timeout","unrelated","wrong-generation",
            "actor","save","queued-save","instance","location","reload","duplicate","empty"}) {
        const auto dir=root/mode; copy_example(dir,"outfits"); OutfitFixture d; Fake f; SnapshotHotkeys keys; keys.attach(f);
        if(mode!="off") approve(f,dir,"outfits");
        if(mode=="missing-event") f.unavailable=BSX_EVENT_EQUIP_APPLIED;
        if(mode=="empty") d.set(d.storage,0x10,uint32_t(0));
        Host h(f.api,dir,d.requirements()); CHECK(h.start());
        auto frame=[&](uint64_t n) {
            HostTestAccess::reset_log_window(h); f.frame(n);
            if(h.status()[0].state.find("on")!=0) std::cerr<<mode<<": "<<h.status()[0].state<<'\n';
            CHECK(h.status()[0].state.find("on")==0);
        };
        frame(1); CHECK(keys.keys.size()==2 && keys.keys[0].code==0x76 && keys.keys[1].code==0x77);
        bsx_save_loaded_event loaded{sizeof loaded,108,1,5,nullptr}; f.send(BSX_EVENT_SAVE_LOADED,&loaded); frame(2);
        keys.press(0x76); frame(3);
        if(mode=="missing-event") { CHECK(!f.logged("saved 2")); CHECK(d.builders==0); continue; }
        CHECK(f.logged(mode=="empty"?"saved 0":"saved 2"));
        if(mode=="empty") { keys.press(0x77); frame(4); CHECK(f.logged("restored 0") && d.builders==0); continue; }
        d.change_outfit(mode=="two");
        if(mode=="uncertain") d.mode="skip";
        if(mode=="duplicate") { d.set(d.slots1,0,uint64_t(333)); d.set(d.slots1,0x10,int64_t(1)); }
        keys.press(0x77);
        if(mode=="queued-save") { bsx_save_load_event load{sizeof load,5,109,0}; f.send(BSX_EVENT_SAVE_LOAD,&load); }
        frame(4);
        if(mode=="off" || mode=="duplicate" || mode=="queued-save") { CHECK(d.builders==0); continue; }
        CHECK(d.builders==1);
        keys.press(0x77); frame(5); CHECK(d.builders==1); // held/extra key never repeats a pending or uncertain request
        if(mode=="uncertain") { CHECK(f.logged("refused or uncertain")); continue; }
        if(mode=="reload") {
            const auto main=dir/"outfits/main.lua";
            std::ifstream in(main); std::string text((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>()); in.close();
            keys.press(0x77); put(main,text+"\n-- changed static snapshot\n"); HostTestAccess::settle(h,"outfits"); frame(6);
            CHECK(keys.removed==2 && d.builders==1); continue;
        }
        if(mode=="actor") { d.set(d.actor,0x60,uint32_t(78)); frame(6); CHECK(f.logged("generation changed")); continue; }
        if(mode=="save") { loaded.generation=2; f.send(BSX_EVENT_SAVE_LOADED,&loaded); frame(6); CHECK(f.logged("save replaced")); continue; }
        if(mode=="timeout" || mode=="unrelated" || mode=="wrong-generation") {
            d.apply_last();
            if(mode!="timeout") d.applied(f,mode!="unrelated",mode=="wrong-generation"?2:1);
            frame(6); CHECK(d.builders==1); frame(605); CHECK(f.logged("timeout")); keys.press(0x77); frame(606); CHECK(d.builders==1); continue;
        }
        d.applied(f); frame(6); CHECK(d.builders==1); // APPLIED alone cannot advance before matching state
        d.apply_last(); frame(7); CHECK(d.builders==1);
        if(mode=="instance") d.set(d.slots0,0,uint64_t(777)); // same row, bucket and index; different item
        if(mode=="location") {
            std::memcpy(d.slots0+3*0xC8,d.slots0,0xC8); d.set(d.slots0,0x10,int64_t(0));
        }
        frame(8);
        if(mode=="instance" || mode=="location") { CHECK(d.builders==1 && f.logged("cancelled")); continue; }
        CHECK(d.builders==2 && d.sent.back().equip);
        d.apply_last(); d.applied(f); frame(9); frame(10);
        CHECK(f.logged("restored 2") && d.builders==2 && d.constructs==d.destroys);
    }
}
void inventory_dump_test(const fs::path& root) {
    copy_example(root,"inventory_dump"); SnapshotFixture d; Fake f; SnapshotHotkeys keys; keys.attach(f);
    std::vector<unsigned char> records(65*0xC8);
    for(unsigned i=0;i<65;++i) { d.set(records.data(),i*0xC8,uint64_t(i+1)); d.set(records.data(),i*0xC8+8,uint16_t(42)); d.set(records.data(),i*0xC8+0x10,INT64_MAX); }
    d.set(d.bucket0,0,d.at(records.data())); d.set(d.bucket0,8,int16_t(65)); d.set(d.holder,0x20,uint32_t(1));
    Host h(f.api,root,d.requirements()); CHECK(h.start()); f.frame(); on(h);
    CHECK(keys.keys.size()==1 && keys.keys[0].code==0x78);
    keys.press(0x78); f.frame(2); on(h); keys.press(0x78); f.frame(3); // an active dump ignores another hotkey
    for(unsigned i=0;i<55;++i) { HostTestAccess::expire_timers(h,"inventory_dump"); f.frame(4+i*2); f.frame(5+i*2); }
    on(h); CHECK(example_log_count(f,"inventory_dump: bucket=")==50);
    CHECK(f.logged("index=49 row=42 count=9223372036854775807 instance=50 (truncated at 50)"));
    CHECK(HostTestAccess::timers(h)==0 && d.builders==0 && d.installs==0);
}
