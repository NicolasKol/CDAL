// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
struct SnapshotFixture : RequestFixture {
    SnapshotFixture() {
        values["InventoryBucket::Tag"] = {true, 0x10, "resolved"};
        values["InventoryItem::ItemNo"] = {true, 0, "resolved"};
        set(slots1, 0, std::uint64_t(222));
        set(equipped, 0, std::uint64_t(333));
        set(equipped, 0xD0, std::uint64_t(444));
    }
};
std::string snapshot_manifest() {
    std::ifstream in(fs::u8path(BSX_LUA_EXAMPLES_DIR) / "outfits/script.json");
    std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto pos = s.find("\"changes\": true"); CHECK(pos != std::string::npos);
    s.replace(pos, 15, "\"changes\": false"); return s;
}
void inventory_snapshots_test(const fs::path& root) {
    for (auto build : {2976u, 3392u, 3424u, 3446u, 3460u, 3462u, 9999u}) {
        const auto dir = root / std::to_string(build);
        SnapshotFixture data; data.build = build;
        script(dir, "snapshots", R"lua(
            assert(game.request == nil)
            local old
            bsx.on('frame', function(e)
                local inv, why = game.inventory.list(1)
                local eq, reason = game.equipment_snapshot()
                assert(inv, why); assert(eq, reason)
                assert(inv.generation == eq.generation and inv.actor_key == 77)
                if e.frame == 1 then
                    assert(#inv == 1 and inv.truncated and inv[1].bucket == 7 and inv[1].index == 0)
                    assert(inv[1].row == 1980 and inv[1].count == '3' and inv[1].instance_id == '1234567890123456789')
                    assert(inv[1].slot_tag == nil and eq[1].bucket == nil)
                    assert(#eq == 2 and eq[1].slot_tag == 3 and eq[2].slot_tag == 4 and not eq.truncated)
                    assert(#game.inventory.list() == 2)
                    -- Back-to-back calls reuse the thread-local buffers; results must not leak between them.
                    local a1, a2 = assert(game.inventory.list()), assert(game.inventory.list())
                    assert(#a1 == #a2 and a1[2].row == a2[2].row and a1[2].count == a2[2].count and a1.generation == a2.generation)
                    local e1 = assert(game.equipment_snapshot()); local a3 = assert(game.inventory.list())
                    assert(#e1 == 2 and #a3 == 2 and a3[1].row == 1980)
                    for _, v in ipairs({0,-1,4097,0.5,'2',{},math.huge,0/0}) do
                        local a,b=game.inventory.list(v); assert(a==nil and b:find('limit must',1,true))
                    end
                    inv[1].row = 99; assert(game.inventory.list(1)[1].row == 1980)
                    old = inv
                elseif e.frame == 2 then
                    assert(old[1].count == '3')
                    assert(inv[1].count == '9223372036854775807' and inv[1].instance_id == '18446744073709551614')
                    assert(inv.generation == old.generation)
                elseif e.frame == 3 then
                    assert(inv[1].instance_id == nil)
                elseif e.frame == 4 then
                    assert(#inv == 0 and #eq == 0 and not inv.truncated)
                elseif e.frame == 5 then
                    assert(inv.generation ~= old.generation)
                end
            end)
        )lua", snapshot_manifest());
        Fake f; Host h(f.api, dir, data.requirements()); CHECK(h.start()); f.frame(); on(h);
        CHECK(data.builders == 0 && data.constructs == 0 && data.installs == 0);
        data.set(data.slots0, 0x10, INT64_MAX); data.set(data.slots0, 0, UINT64_MAX - 1); f.frame(2); on(h);
        data.set(data.slots0, 0, UINT64_MAX); f.frame(3); on(h);
        data.set(data.holder, 0x20, uint32_t(0)); data.set(data.holder, 0x18, std::uintptr_t(0));
        data.set(data.storage, 0x10, uint32_t(0)); data.set(data.storage, 8, std::uintptr_t(0)); f.frame(4); on(h);
        bsx_save_load_event load{sizeof load,5,108,0}; f.send(BSX_EVENT_SAVE_LOAD, &load); f.frame(5); on(h);
    }
    // New IDs are consumed as values (zero is valid), never build-selected constants.
    {
        const auto dir = root / "relocated"; SnapshotFixture data;
        data.values["InventoryItem::ItemNo"].value = 0x20;
        data.values["InventoryItem::Row"].value = 0;
        data.values["InventoryBucket::Tag"].value = 0x12;
        data.values["EquipmentSlotRecord::SlotTag"].value = 0xCC;
        data.set(data.slots0, 0x20, uint64_t(999)); data.set(data.slots0, 0, uint16_t(42));
        data.set(data.bucket0, 0x12, uint16_t(17)); data.set(data.bucket1, 0x12, uint16_t(19));
        data.set(data.equipped, 0x20, uint64_t(777)); data.set(data.equipped, 0, uint16_t(43));
        data.set(data.equipped, 0xCC, uint16_t(13)); data.set(data.storage, 0x10, uint32_t(1));
        script(dir,"relocated", R"lua(
            local inv=assert(game.inventory.list(1)); assert(inv[1].bucket==17 and inv[1].row==42 and inv[1].instance_id=='999')
            local eq=assert(game.equipment_snapshot()); assert(eq[1].slot_tag==13 and eq[1].row==43 and eq[1].instance_id=='777')
        )lua", snapshot_manifest());
        Fake f; Host h(f.api,dir,data.requirements()); CHECK(h.start()); f.frame(); on(h);
    }
    {
        const auto dir = root / "maximum"; SnapshotFixture data;
        std::vector<unsigned char> records(4096 * 0xC8);
        for (unsigned i = 0; i < 4096; ++i) {
            data.set(records.data(), i * 0xC8, std::uint64_t(i + 1));
            data.set(records.data(), i * 0xC8 + 8, std::uint16_t(42));
            data.set(records.data(), i * 0xC8 + 0x10, INT64_MAX);
        }
        data.set(data.bucket0, 0, data.at(records.data())); data.set(data.bucket0, 8, std::int16_t(4096));
        data.set(data.holder, 0x20, std::uint32_t(1));
        script(dir, "maximum", R"lua(
            local inv,why=game.inventory.list(4096); assert(inv,why)
            assert(#inv==4096 and not inv.truncated and inv[4096].index==4095)
            assert(inv[4096].count=='9223372036854775807' and inv[4096].instance_id=='4096')
        )lua", snapshot_manifest());
        Fake f; Host h(f.api, dir, data.requirements()); CHECK(h.start()); f.frame(); on(h);
    }
    for (const std::string mode : {"build","stride","equipment-stride","offset","overlap","no-player","player-kind",
            "manager-vtable","player-vtable","holder-owner","equipment-owner","buckets","slots","overflow","unreadable",
            "large-slots","large-equipment","duplicate-bucket","duplicate-tag","equipment-capacity","missing-event","unresolved","undeclared"}) {
        const auto dir=root/mode; SnapshotFixture d; Fake f;
        std::string reason, call="game.inventory.list()", script_manifest=snapshot_manifest();
        if(mode=="build") { d.build=0; reason="exact checked"; }
        if(mode=="stride") { d.values["InventoryItem::Stride"].value=0xD0; reason="stride"; }
        if(mode=="equipment-stride") { d.values["EquipmentSlotRecord::Stride"].value=0xC8; reason="stride"; call="game.equipment_snapshot()"; }
        if(mode=="offset") { d.values["InventoryItem::ItemNo"].value=0xC8; reason="offsets"; }
        if(mode=="overlap") { d.values["InventoryItem::ItemNo"].value=8; reason="overlapping"; }
        if(mode=="no-player") { d.set(d.manager,0x50,std::uintptr_t(0)); reason="no pointer"; }
        if(mode=="player-kind") { d.type[1]=2; reason="client actor branch"; }
        if(mode=="manager-vtable") { d.set(d.manager,0,d.at(d.normal_vtable)); reason="manager"; }
        if(mode=="player-vtable") { d.set(d.actor,0,d.at(d.manager_vtable)); reason="client actor"; }
        if(mode=="holder-owner") { d.set(d.holder,8,std::uintptr_t(0)); reason="owner"; }
        if(mode=="equipment-owner") { d.set(d.equipment,8,std::uintptr_t(0)); reason="owner"; }
        if(mode=="buckets") { d.set(d.holder,0x20,uint32_t(257)); reason="bucket limit"; }
        if(mode=="slots") { d.set(d.bucket0,8,int16_t(-1)); reason="slot limit"; }
        if(mode=="large-slots") { d.set(d.bucket0,8,int16_t(4097)); reason="slot limit"; }
        if(mode=="large-equipment") { d.set(d.storage,0x10,uint32_t(257)); d.set(d.storage,0x14,uint32_t(257)); reason="snapshot limit"; call="game.equipment_snapshot()"; }
        if(mode=="overflow") { d.set(d.bucket0,0,UINTPTR_MAX-8); reason="array pointer"; }
        if(mode=="unreadable") { d.set(d.bucket0,0,std::uintptr_t(1)); reason="unreadable"; }
        if(mode=="duplicate-bucket") { d.set(d.bucket1,0x10,uint16_t(7)); reason="duplicate inventory"; }
        if(mode=="duplicate-tag") { d.set(d.equipped,0xD0+0xC8,uint16_t(3)); reason="duplicate equipped"; call="game.equipment_snapshot()"; }
        if(mode=="equipment-capacity") { d.set(d.storage,0x14,uint32_t(1)); reason="capacity"; call="game.equipment_snapshot()"; }
        if(mode=="missing-event") { f.unavailable=BSX_EVENT_LOAD_REQUEST; reason="lifecycle events"; }
        if(mode=="unresolved") { d.values["InventoryItem::ItemNo"].ok=false; d.values["InventoryItem::ItemNo"].status="unresolved"; reason="unresolved"; }
        if(mode=="undeclared") {
            const auto pos=script_manifest.find("\"InventoryItem::ItemNo\""); CHECK(pos!=std::string::npos);
            script_manifest.replace(pos,23,"\"Game::Update\""); reason="not listed";
        }
        script(dir,"test","local x,w="+call+"; assert(x==nil and w:find('"+reason+"',1,true), tostring(w)); bsx.log('refused')",script_manifest);
        Host h(f.api,dir,d.requirements()); CHECK(h.start()); f.frame(); on(h); CHECK(f.logged("refused"));
        CHECK(d.builders==0 && d.installs==0);
    }
    for (const auto* name : {"InventoryBucket::Tag", "InventoryItem::ItemNo"}) {
        const auto dir=root/(std::string(name).find("Bucket")!=std::string::npos ? "missing-tag":"missing-itemno");
        SnapshotFixture d; d.values.erase(name); script(dir,"missing","error('must not execute')",snapshot_manifest());
        Fake f; Host h(f.api,dir,d.requirements()); CHECK(h.start()); f.frame(); CHECK(h.status()[0].state==std::string("off: needs ")+name);
    }
}

// Query seam mutates a previously copied slot when the next bucket is visited.
// All reads/copies still use the production SEH path; no racy test threads.
struct SnapshotMutation {
    static SnapshotMutation* current;
    SnapshotFixture& data;
    ReadQueries queries;
    std::string mode;
    bool changed=false;
    SnapshotMutation(SnapshotFixture& d, std::string m) : data(d), mode(std::move(m)) {
        current=this;
        for(const auto& r:std::vector<std::pair<const void*,std::size_t>>{
            {&d.global,sizeof d.global},{d.world,sizeof d.world},{d.manager,sizeof d.manager},
            {d.actor,sizeof d.actor},{d.type,sizeof d.type},{d.table,sizeof d.table},
            {d.holder,sizeof d.holder},{d.equipment,sizeof d.equipment},{d.buckets,sizeof d.buckets},
            {d.bucket0,sizeof d.bucket0},{d.bucket1,sizeof d.bucket1},{d.slots0,sizeof d.slots0},{d.slots1,sizeof d.slots1}})
            queries.add(r.first,r.second);
    }
    static bool query(std::uintptr_t at, ReadRegion& out) noexcept {
        auto& t=*current; auto& d=t.data;
        if(!t.changed && at==d.at(d.bucket1)) {
            t.changed=true;
            if(t.mode=="instance") d.set(d.slots0,0,uint64_t(999));
            if(t.mode=="array") d.set(d.buckets,0,d.at(d.bucket1));
            if(t.mode=="length") d.set(d.bucket0,8,int16_t(3));
            if(t.mode=="actor") d.set(d.actor,0x60,uint32_t(78));
        }
        return ReadQueries::query(at,out);
    }
};
SnapshotMutation* SnapshotMutation::current=nullptr;
void inventory_snapshot_races_test(const fs::path& root) {
    for(const std::string mode:{"instance","array","length","actor"}) {
        const auto dir=root/mode; SnapshotFixture data; SnapshotMutation mutation(data,mode);
        script(dir,"race",R"lua(local x,w=game.inventory.list(); assert(x==nil and (w:find('changed',1,true) or w:find('duplicate',1,true)),w))lua",snapshot_manifest());
        Fake f; Host h(f.api,dir,data.requirements()); HostTestAccess::read_query(h,SnapshotMutation::query);
        CHECK(h.start()); f.frame(); on(h); CHECK(mutation.changed);
    }
}
