// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Scalar copies only. Native ownership, synchronization and persistence are not
// supplied by readable memory; see READS_CONTRACT.md, inventory snapshots.
struct SnapshotItem {
    std::uint64_t item_no = 0;
    std::int64_t amount = 0;
    std::uint16_t row = 0, bucket = 0, index = 0, tag = 0;
    bool occupied() const { return row != 0xFFFF && amount > 0; }
    bool operator==(const SnapshotItem& b) const {
        return item_no == b.item_no && amount == b.amount && row == b.row &&
            bucket == b.bucket && index == b.index && tag == b.tag;
    }
};
struct SnapshotBucket {
    std::uintptr_t object = 0, slots = 0;
    std::int16_t count = 0;
    std::uint16_t tag = 0;
    bool operator==(const SnapshotBucket& b) const {
        return object == b.object && slots == b.slots && count == b.count && tag == b.tag;
    }
};
struct ItemSnapshot {
    std::array<std::uintptr_t, 3> identity{};
    std::uintptr_t component = 0, storage = 0, array = 0;
    std::uint32_t count = 0, capacity = 0, size = 0;
    std::array<SnapshotBucket, 256> buckets{};
    std::array<SnapshotItem, 4096> items{};
    bool operator==(const ItemSnapshot& b) const {
        if (identity != b.identity || component != b.component || storage != b.storage ||
            array != b.array || count != b.count || capacity != b.capacity || size != b.size) return false;
        for (std::size_t i = 0; i < buckets.size(); ++i) if (!(buckets[i] == b.buckets[i])) return false;
        for (std::size_t i = 0; i < size; ++i) if (!(items[i] == b.items[i])) return false;
        return true;
    }
};
struct SnapshotLayout {
    std::uintptr_t stride = 0, row = 0, amount = 0, item_no = 0, tag = 0;
    bool load(Walk& w, bool equipment) {
        if (!(w.value(equipment ? "EquipmentSlotRecord::Stride" : "InventoryItem::Stride", stride) &&
              w.value("InventoryItem::Row", row) && w.value("InventoryItem::Amount", amount) &&
              w.value("InventoryItem::ItemNo", item_no) &&
              w.value(equipment ? "EquipmentSlotRecord::SlotTag" : "InventoryBucket::Tag", tag))) return false;
        if (stride != (equipment ? 0xD0 : 0xC8)) return w.reject("unsupported snapshot item stride");
        const std::array<std::pair<std::uintptr_t, std::size_t>, 3> fields{{{row, 2}, {amount, 8}, {item_no, 8}}};
        for (std::size_t i = 0; i < fields.size(); ++i) {
            if (fields[i].first > 0xC8 - fields[i].second) return w.reject("invalid snapshot item offsets");
            for (std::size_t j = 0; j < i; ++j)
                if (fields[i].first < fields[j].first + fields[j].second &&
                    fields[j].first < fields[i].first + fields[i].second)
                    return w.reject("overlapping snapshot item offsets");
            if (equipment && tag < fields[i].first + fields[i].second && fields[i].first < tag + 2)
                return w.reject("overlapping snapshot slot tag");
        }
        return (tag <= (equipment ? stride - 2 : 0x1000)) || w.reject("invalid snapshot tag offset");
    }
    bool copy(Walk& w, std::uintptr_t at, bool equipment, SnapshotItem& item) const {
        unsigned char bytes[0xD0]{};
        if (!checked_copy(at, bytes, static_cast<std::size_t>(stride))) return w.reject("unreadable: snapshot item");
        std::memcpy(&item.row, bytes + row, 2);
        std::memcpy(&item.amount, bytes + amount, 8);
        std::memcpy(&item.item_no, bytes + item_no, 8);
        if (equipment) std::memcpy(&item.tag, bytes + tag, 2);
        return true;
    }
};
bool snapshot_span(Walk& w, std::uintptr_t at, std::size_t count, std::uintptr_t stride) {
    if (!count) return true;
    if (!at || at > static_cast<std::uintptr_t>(exact_integer) ||
        count > (UINTPTR_MAX - at) / stride) return w.reject("invalid snapshot array pointer");
    return readable_range(at, count * stride) || w.reject("unreadable: snapshot array");
}
bool read_item_snapshot(Walk& w, bool equipment, ItemSnapshot& out) {
    // The buffers are reused (see snapshot_buffers): clear every field in place,
    // without a stack temporary, so nothing from an earlier read is compared.
    out.identity = {}; out.component = out.storage = out.array = 0;
    out.count = out.capacity = out.size = 0;
    out.buckets.fill(SnapshotBucket{}); out.items.fill(SnapshotItem{});
    EquipmentRequest player; player.equip = !equipment;
    std::uintptr_t equipped = 0, key_offset = 0;
    std::uint32_t key = 0;
    if (!(request_player(w, player, equipped) && w.value("Actor::Key", key_offset) &&
          w.read(player.actor, key_offset, key, "snapshot player key"))) return false;
    if (!key) return w.reject("invalid snapshot player key");
    out.identity = {player.player_slot, player.actor, key};
    out.component = equipment ? equipped : player.holder;
    SnapshotLayout layout;
    if (!layout.load(w, equipment)) return false;
    if (equipment) {
        if (!(w.member(equipped, "CommonEquipSlotActorComponent::StorageOffset", out.storage) &&
              w.read(out.storage, 8, out.array, "equipment records") &&
              w.read(out.storage, 0x10, out.count, "equipment count") &&
              w.read(out.storage, 0x14, out.capacity, "equipment capacity"))) return false;
        if (out.count > 256 || out.count > out.capacity || out.capacity > 4096)
            return w.reject("equipment snapshot limit or capacity");
        if (!snapshot_span(w, out.array, out.count, layout.stride)) return false;
        for (std::uint32_t i = 0; i < out.count; ++i) {
            auto& item = out.items[out.size++]; item.index = static_cast<std::uint16_t>(i);
            if (!layout.copy(w, out.array + i * layout.stride, true, item)) return false;
            if (!item.occupied()) continue;
            if (item.tag == 0xFFFF) return w.reject("invalid equipped slot tag");
            for (std::uint32_t j = 0; j < i; ++j)
                if (out.items[j].occupied() && out.items[j].tag == item.tag)
                    return w.reject("duplicate equipped slot tag");
        }
    } else {
        std::uintptr_t offset = 0, slots_count = 0;
        if (!(w.value("InventoryHolder::Buckets", offset) &&
              w.read(player.holder, offset, out.array, "inventory buckets") &&
              w.value("InventoryHolder::BucketCount", offset) &&
              w.read(player.holder, offset, out.count, "inventory bucket count") &&
              w.value("InventoryBucket::SlotCount", slots_count))) return false;
        if (out.count > 256) return w.reject("inventory bucket limit");
        if (!snapshot_span(w, out.array, out.count, sizeof(std::uintptr_t))) return false;
        for (std::uint32_t b = 0; b < out.count; ++b) {
            auto& bucket = out.buckets[b];
            if (!(w.read(out.array, b * sizeof(std::uintptr_t), bucket.object, "inventory bucket") &&
                  w.read(bucket.object, 0, bucket.slots, "inventory slots") &&
                  w.read(bucket.object, slots_count, bucket.count, "inventory slot count") &&
                  w.read(bucket.object, layout.tag, bucket.tag, "inventory bucket tag"))) return false;
            if (bucket.tag == 0xFFFF) return w.reject("invalid inventory bucket tag");
            for (std::uint32_t j = 0; j < b; ++j)
                if (out.buckets[j].tag == bucket.tag) return w.reject("duplicate inventory bucket tag");
            if (bucket.count < 0 || static_cast<std::uint32_t>(bucket.count) > 4096 - out.size)
                return w.reject("inventory slot limit");
            if (!snapshot_span(w, bucket.slots, bucket.count, layout.stride)) return false;
            for (std::int16_t i = 0; i < bucket.count; ++i) {
                auto& item = out.items[out.size++]; item.bucket = bucket.tag; item.index = static_cast<std::uint16_t>(i);
                if (!layout.copy(w, bucket.slots + i * layout.stride, false, item)) return false;
            }
        }
    }
    // Reacquire the whole checked player path; a readable old component is not ownership.
    EquipmentRequest after; after.equip = !equipment;
    std::uintptr_t after_equipment = 0; std::uint32_t after_key = 0;
    if (!(request_player(w, after, after_equipment) &&
          w.read(after.actor, key_offset, after_key, "snapshot player key"))) return false;
    return (out.identity == std::array<std::uintptr_t, 3>{after.player_slot, after.actor, after_key} &&
            out.component == (equipment ? after_equipment : after.holder)) || w.reject("snapshot player changed during read");
}
// Each snapshot holds up to 4,096 records (about 105 KB). Two of them on the
// game's FRAME stack could overflow it, which SEH cannot recover from. These
// helpers run only on the bound FRAME thread and never re-enter, so one
// thread-local pair is enough; read_item_snapshot resets size before filling.
struct SnapshotBuffers { ItemSnapshot copied, verify; };
SnapshotBuffers& snapshot_buffers() {
    static thread_local std::unique_ptr<SnapshotBuffers> buffers;
    if (!buffers) buffers = std::make_unique<SnapshotBuffers>();
    return *buffers;
}
bool capture_items(Script& s, bool equipment, ItemSnapshot& out, std::uint64_t& generation) {
    // These subscriptions have no Lua callback requirement. Receipt invalidates
    // immediately; normal Script::stop unsubscribes and cancels queued work.
    for (auto event : std::array<uint32_t, 4>{BSX_EVENT_SAVE_LOAD, BSX_EVENT_SAVE_LOADED, BSX_EVENT_LOAD_REQUEST, BSX_EVENT_TITLE_SCREEN})
        if (s.subscribe(event) != BSX_OK) { s.scratch = "snapshot lifecycle events unavailable"; return false; }
    const auto before = s.snapshot_generation.load();
    Walk w(s);
    auto& verify = snapshot_buffers().verify;
    if (!read_item_snapshot(w, equipment, out) || !read_item_snapshot(w, equipment, verify)) {
        ++s.snapshot_generation; s.snapshot_identity = {}; s.scratch = w.reason(); return false;
    }
    if (!(out == verify) || before != s.snapshot_generation.load()) {
        s.scratch = "snapshot changed during read"; return false;
    }
    if (s.snapshot_identity != out.identity) {
        s.snapshot_identity = out.identity;
        auto expected = before;
        if (!s.snapshot_generation.compare_exchange_strong(expected, before + 1)) {
            s.scratch = "snapshot generation changed"; return false;
        }
        generation = before + 1;
    } else generation = before;
    return true;
}
int item_snapshot(lua_State* L, bool equipment) {
    std::uint32_t limit = 256;
    if (!equipment && !lua_isnoneornil(L, 1)) {
        const auto n = lua_type(L, 1) == LUA_TNUMBER ? lua_tonumber(L, 1) : -1;
        if (!std::isfinite(n) || n < 1 || n > 4096 || n != std::floor(n))
            return failure(L, "limit must be an integer from 1 through 4096");
        limit = static_cast<std::uint32_t>(n);
    }
    auto& s = script(L);
    if (s.console) return failure(L, "snapshots require a script manifest and lifecycle subscriptions");
    if (s.stopping) return failure(L, "snapshots are unavailable during unload");
    if (std::this_thread::get_id() != s.owner.game_thread) return failure(L, "snapshots require the game thread");
    auto& copied = snapshot_buffers().copied; std::uint64_t generation = 0;
    if (!capture_items(s, equipment, copied, generation)) return failure(L, s.scratch.c_str());
    // No heap-owning C++ temporaries survive into Lua allocation/longjmp below.
    lua_createtable(L, static_cast<int>(std::min(copied.size, limit)), 3);
    char decimal[32]; std::snprintf(decimal, sizeof decimal, "%llu", static_cast<unsigned long long>(generation));
    lua_pushstring(L, decimal); lua_setfield(L, -2, "generation");
    number_field(L, "actor_key", static_cast<double>(copied.identity[2]));
    unsigned emitted = 0, occupied = 0;
    for (std::uint32_t i = 0; i < copied.size; ++i) {
        const auto& item = copied.items[i];
        if (!item.occupied()) continue;
        ++occupied;
        if (emitted == limit) continue;
        lua_createtable(L, 0, 5);
        number_field(L, equipment ? "slot_tag" : "bucket", equipment ? item.tag : item.bucket);
        number_field(L, "index", item.index); number_field(L, "row", item.row);
        decimal_field(L, "count", item.amount);
        // Unassigned native records have no usable instance identity.
        if (item.item_no != UINT64_MAX) {
            std::snprintf(decimal, sizeof decimal, "%llu", static_cast<unsigned long long>(item.item_no));
            lua_pushstring(L, decimal); lua_setfield(L, -2, "instance_id");
        }
        lua_rawseti(L, -2, ++emitted);
    }
    lua_pushboolean(L, occupied > emitted); lua_setfield(L, -2, "truncated");
    // Event receipt can race table allocation. Never return a known stale generation.
    if (generation != s.snapshot_generation.load()) { lua_pop(L, 1); return failure(L, "snapshot generation changed"); }
    return 1;
}
int inventory_list(lua_State* L) { return item_snapshot(L, false); }
int equipment_snapshot(lua_State* L) { return item_snapshot(L, true); }
