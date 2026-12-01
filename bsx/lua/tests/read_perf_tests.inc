// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Synthetic independent allocations, split at 64 KiB, make query bounds stable
// across ASLR/heap layouts. Only the query is fake; all copies run through SEH.
struct ReadQueries {
    static thread_local ReadQueries* current;
    std::vector<ReadRegion> regions;
    unsigned calls = 0;
    ReadQueries() { CHECK(!current); current = this; }
    ~ReadQueries() { current = nullptr; }
    void add(const void* p, std::size_t bytes) {
        auto base = reinterpret_cast<std::uintptr_t>(p);
        while (bytes) {
            const auto size = std::min(bytes, std::size_t(65536));
            regions.push_back({base, size, MEM_COMMIT, PAGE_READWRITE});
            base += size; bytes -= size;
        }
    }
    static bool query(std::uintptr_t address, ReadRegion& out) noexcept {
        auto& self = *current; ++self.calls;
        for (const auto& r : self.regions) if (address >= r.base && address - r.base < r.size) {
            out = r; return true;
        }
        return false;
    }
};
thread_local ReadQueries* ReadQueries::current = nullptr;

void read_perf(const fs::path& root) {
    for (uint32_t build : {2976, 3392, 3424, 3446, 3460, 3462}) {
        ReadFixture data(build);
        ReadQueries queries;
        for (const auto& r : std::vector<std::pair<const void*, std::size_t>>{
            {&data.global, sizeof data.global}, {data.read_world, sizeof data.read_world},
            {data.manager, sizeof data.manager}, {data.actor, sizeof data.actor}, {data.table, sizeof data.table},
            {data.holder, sizeof data.holder}, {data.equipment, sizeof data.equipment}, {data.storage, sizeof data.storage},
            {data.status, sizeof data.status}, {data.stats, sizeof data.stats},
            {&data.item_global, sizeof data.item_global}, {data.item_table, sizeof data.item_table},
            {data.item_row, sizeof data.item_row}, {data.item_provider, sizeof data.item_provider}, {&data.empty_row, sizeof data.empty_row},
            {&data.item_holder, sizeof data.item_holder}, {data.item_text, sizeof data.item_text},
            {&data.text_pool_global, sizeof data.text_pool_global}, {data.text_pool_mgr, sizeof data.text_pool_mgr},
            {data.text_pool, sizeof data.text_pool},
            {&data.stat_global, sizeof data.stat_global}, {data.stat_table, sizeof data.stat_table},
            {data.stat_row, sizeof data.stat_row}, {&data.stat_holder, sizeof data.stat_holder},
            {data.stat_text, sizeof data.stat_text}, {data.field_time, sizeof data.field_time},
            {data.render, sizeof data.render}, {data.weather, sizeof data.weather},
            {data.resource, sizeof data.resource}, {data.climate, sizeof data.climate}}) queries.add(r.first, r.second);
        // Full supported inventory, 64 equipment records, 512 stored stat entries,
        // large definition tables and maximum-length internal names.
        std::array<std::vector<unsigned char>, 4> slots;
        unsigned char buckets[4 * 0x30]{};
        std::uintptr_t bucket_list[4]{};
        for (std::size_t b = 0; b < slots.size(); ++b) {
            slots[b].resize(1024 * 0xC8);
            for (std::size_t i = 0; i < 1024; ++i) {
                data.set(slots[b].data(), i * 0xC8 + 8, uint16_t(i % 2 ? 1980 : 17));
                data.set(slots[b].data(), i * 0xC8 + 0x10, int64_t(3));
            }
            bucket_list[b] = data.at(buckets + b * 0x30);
            data.set(buckets, b * 0x30, data.at(slots[b].data()));
            data.set(buckets, b * 0x30 + 8, int16_t(1024));
            queries.add(buckets + b * 0x30, 0x30); queries.add(slots[b].data(), slots[b].size());
        }
        data.set(data.holder, 0x18, data.at(bucket_list)); data.set(data.holder, 0x20, uint32_t(4));
        queries.add(bucket_list, sizeof bucket_list);
        std::vector<unsigned char> equipment(64 * 0xD0), entries(512 * 0x90);
        for (std::size_t i = 0; i < 64; ++i) {
            data.set(equipment.data(), i * 0xD0 + 8, uint16_t(42));
            data.set(equipment.data(), i * 0xD0 + 0xC8, uint16_t(i));
        }
        for (std::size_t i = 0; i < 512; ++i) {
            data.set(entries.data(), i * 0x90, uint16_t(i));
            data.set(entries.data(), i * 0x90 + 8, int64_t(125000));
        }
        data.set(data.storage, 8, data.at(equipment.data())); data.set(data.storage, 0x10, uint32_t(64));
        data.set(data.stats, 0x58, data.at(entries.data()));
        queries.add(equipment.data(), equipment.size()); queries.add(entries.data(), entries.size());
        std::vector<std::uintptr_t> item_rows(65535), stat_rows(4096);
        item_rows[1980] = data.at(data.item_row); stat_rows[0] = data.at(data.stat_row);
        data.set(data.item_table, 8, uint32_t(item_rows.size())); data.set(data.item_table, 0x58, data.at(item_rows.data()));
        data.set(data.stat_table, 8, uint32_t(stat_rows.size())); data.set(data.stat_table, 0x58, data.at(stat_rows.data()));
        queries.add(item_rows.data(), item_rows.size() * sizeof(std::uintptr_t));
        queries.add(stat_rows.data(), stat_rows.size() * sizeof(std::uintptr_t));
        std::memset(data.item_text, 'x', 256); data.item_text[256] = 0;
        std::memset(data.stat_text, 's', 256); data.stat_text[256] = 0;

        struct Case { const char* name; unsigned max; const char* lua; };
        const Case cases[] = {
            {"player", 3, "assert(game.player())"},
            {"equipment", 8, R"lua(
                local eq = assert(game.equipment(assert(game.player())))
                local storage = assert(mem.read_ptr(eq + assert(cdal.value('CommonEquipSlotActorComponent::StorageOffset'))))
                local count = assert(mem.read_u32(storage + 0x10)); assert(count == 64)
                local records = assert(mem.read_ptr(storage + 8))
                local function u16(at) return assert(mem.read_u8(at)) + 256 * assert(mem.read_u8(at + 1)) end
                for i = 0, count - 1 do
                    assert(u16(records + i * 0xD0 + 8) == 42)
                    assert(u16(records + i * 0xD0 + 0xC8) == i)
                end
                assert(mem.read_u32(storage + 0x10) == count and mem.read_ptr(storage + 8) == records)
            )lua"},
            {"stat_entries", 9, R"lua(
                local stats = assert(game.stats(assert(game.player())))
                local entries = assert(mem.read_ptr(stats + assert(cdal.value('StatusComponent::StatEntries'))))
                for i = 0, 511 do
                    local at = entries + i * 0x90
                    assert(mem.read_u8(at) + 256 * mem.read_u8(at + 1) == i)
                    assert(mem.read_u64(at + assert(cdal.value('StatEntry::Current'))) == '125000')
                end
            )lua"},
            {"inventory", 27, "assert(game.inventory.count(1980) == '6144')"},
            {"item_name", 7, "assert(game.item_name(1980) == string.rep('x', 256))"},
            {"item_display_name", 11, "assert(game.item_display_name(1980) == 'Copper Coin')"},
            {"item_info", 11, "local v = assert(game.item_info(1980)); assert(v.name == string.rep('x',256) and v.display_name == 'Copper Coin' and v.max_stack == '9007199254740993')"},
            {"stat_name", 6, "assert(game.stat_name(0) == string.rep('s', 256))"},
            {"items_find", 11, "local p = assert(game.items.find(string.rep('x',256),1,1980)); assert(p[1].row == 1980 and #p[1].name == 256 and p[1].display_name == 'Copper Coin')"},
            {"stats_list", 6, "local p = assert(game.stats.list(1,0)); assert(p[1].row == 0 and #p[1].name == 256)"},
            {"time", 1, "assert(game.time().hour == 12)"},
            {"weather", 6, "assert(game.weather().rain_base == 0.25)"},
            {"refusals", 0, "assert(game.actors() == nil and game.position(1) == nil and game.stats.read(1,0) == nil and game.in_cutscene() == nil)"}
        };
        for (const auto& c : cases) {
            const auto dir = root / std::to_string(build) / c.name;
            script(dir, "perf", "bsx.on('frame', function() " + std::string(c.lua) + " end)", data.manifest());
            Fake fake; Host host(fake.api, dir, data.requirements());
            HostTestAccess::read_query(host, ReadQueries::query);
            CHECK(host.start());
            for (uint64_t frame = 1; frame <= 2; ++frame) {
                queries.calls = 0; fake.frame(frame); on(host);
                std::cout << build << ' ' << c.name << " frame=" << frame << " queries=" << queries.calls << " <= " << c.max << '\n';
                CHECK(queries.calls <= c.max);
                CHECK(!c.max || queries.calls > 0); // fresh scope, including the second callback
            }
        }
    }
}

unsigned actual_queries = 0;
bool count_actual_query(std::uintptr_t address, ReadRegion& out) noexcept {
    ++actual_queries;
    MEMORY_BASIC_INFORMATION region{};
    if (!VirtualQuery(reinterpret_cast<const void*>(address), &region, sizeof region)) return false;
    out = {reinterpret_cast<std::uintptr_t>(region.BaseAddress), region.RegionSize, region.State, region.Protect};
    return true;
}
void read_cache(const fs::path& root) {
    SYSTEM_INFO info{}; GetSystemInfo(&info);
    const auto size = info.dwPageSize;
    auto* pages = static_cast<unsigned char*>(VirtualAlloc(nullptr, size * 2, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    CHECK(pages); DWORD old = 0;
    const auto at = reinterpret_cast<std::uintptr_t>(pages);
    uint64_t value = 0;
    actual_queries = 0;
    {
        ReadScope scope(count_actual_query);
        CHECK(guarded_read(at, &value, sizeof value));
        for (unsigned i = 0; i < 512; ++i) CHECK(guarded_read(at + i, &value, sizeof value));
        CHECK(actual_queries == 1);
        pages[0] = 42;
        CHECK(guarded_read(at, &value, sizeof value) && value == 42); // bytes are never cached
        CHECK(VirtualProtect(pages, size, PAGE_NOACCESS, &old));
        CHECK(!guarded_read(at, &value, sizeof value)); // cached metadata still takes SEH
        CHECK(actual_queries == 1);
    }
    {
        ReadScope scope(count_actual_query);
        CHECK(!guarded_read(at, &value, sizeof value));
        CHECK(actual_queries == 2); // no cache survives the scope
        CHECK(VirtualProtect(pages, size, PAGE_READWRITE, &old));
        CHECK(guarded_read(at, &value, sizeof value)); // failures are not cached
        CHECK(actual_queries == 3);
    }
    CHECK(VirtualProtect(pages + size, size, PAGE_READONLY, &old));
    {
        ReadScope scope(count_actual_query);
        actual_queries = 0;
        CHECK(guarded_read(at + size - 4, &value, sizeof value));
        CHECK(actual_queries == 2); // both regions of a crossing read
        CHECK(guarded_read(at + size - 4, &value, sizeof value)); CHECK(actual_queries == 2);
        CHECK(!guarded_read(UINTPTR_MAX - 3, &value, sizeof value));
        CHECK(!guarded_read(0, &value, sizeof value)); CHECK(!guarded_read(at, &value, 0));
        CHECK(actual_queries == 2);
    }
    CHECK(VirtualProtect(pages, size, PAGE_READWRITE | PAGE_GUARD, &old));
    {
        ReadScope scope(count_actual_query);
        CHECK(!guarded_read(at, &value, 1));
        MEMORY_BASIC_INFORMATION region{}; CHECK(VirtualQuery(pages, &region, sizeof region));
        CHECK(region.Protect & PAGE_GUARD); // preflight must not consume the guard
    }
    CHECK(VirtualProtect(pages, size, PAGE_READWRITE, &old));
    // Lua failure and callback boundaries both discard the cache. The next
    // callback must see a protection change.
    script(root, "cache", "bsx.on('frame', function() assert(mem.read_u8(" + std::to_string(at) + ")) end)");
    {
        Fake fake; Host host(fake.api, root); HostTestAccess::read_query(host, count_actual_query);
        CHECK(host.start()); actual_queries = 0; fake.frame(); on(host); CHECK(actual_queries == 1);
        CHECK(VirtualProtect(pages, size, PAGE_NOACCESS, &old));
        fake.frame(2); off(host, "unreadable address"); CHECK(actual_queries == 2);
        CHECK(VirtualProtect(pages, size, PAGE_READWRITE, &old));
        { ReadScope scope(count_actual_query); CHECK(guarded_read(at, &value, 1)); CHECK(actual_queries == 3); }
    }
    CHECK(VirtualFree(pages, 0, MEM_RELEASE));
}
