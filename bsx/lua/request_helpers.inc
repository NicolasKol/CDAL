// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Included beside Walk and the native fault boundary in modules.cpp.
using RequestEquip = std::int32_t* (*)(void*, std::int32_t*, const void*, std::uint16_t);
using RequestUnequip = std::int32_t* (*)(void*, std::int32_t*, std::uint16_t);
using RequestUseItem = std::int32_t* (*)(void*, std::int32_t*, void*, std::uint16_t,
                                       std::uint16_t, std::uint64_t, std::uint16_t, std::uint32_t*);
using ItemConstruct = void* (*)(void*);
using ItemCopy = void* (*)(void*, const void*);
using ItemDestroy = void (*)(void*);
using GetHolder = void* (*)(void*);
using GetItem = const void* (*)(void*, std::uint16_t, std::int16_t);
using ItemBucket = std::uint16_t* (*)(void*, std::uint16_t*, std::uint16_t, std::uint8_t);
struct EquipmentRequest {
    bool equip = false, use_item = false, constructed = false;
    std::uint16_t bucket = 0, index = 0, tag = 0, row = 0;
    std::uint32_t build = 0;
    std::uint64_t identity = 0;
    std::int64_t amount = 0;
    std::uintptr_t actor = 0, player_slot = 0, holder = 0, item = 0;
    std::uintptr_t packet = 0;
    std::uintptr_t builder = 0, construct = 0, copy = 0, destroy = 0, get_holder = 0, get_item = 0, item_bucket = 0;
    std::int32_t wrapper_result = -1;
    // Checked native callers initialize byte +0 to zero and u16 +2 to FFFF.
    // The condition validator copies a four-byte diagnostic here; no ownership.
    std::uint32_t use_auxiliary = 0xFFFF0000;
    const char* refused = nullptr;
    RequestObservation observed;
    // Equip owns a native 0xC8 prefix and writes only the checked index suffix.
    // Use keeps a plain 0x18-byte snapshot here; it never passes it to native code.
    alignas(16) unsigned char view[0xD0]{};
};
bool request_player(Walk& w, EquipmentRequest& call, std::uintptr_t& equipment) {
    std::uintptr_t global = 0, world = 0, manager = 0, expected = 0, actual = 0, normal = 0, child = 0;
    std::uintptr_t offset = 0, components = 0, owner = 0, type = 0;
    std::uint8_t kind = 0;
    if (!(w.build(call.build) && w.address("WorldSystem::sInstance", global) &&
          w.pointer(global, "no world yet", world) && w.member(world, "WorldSystem::ActorManager", manager) &&
          w.address("pa::ClientActorManager::vftable", expected) && w.read(manager, 0, actual, "manager vtable"))) return false;
    if (actual != expected) return w.reject("not a client actor manager");
    if (!(w.value("ClientActorManager::ControlledActor", offset) &&
          w.member(manager, "ClientActorManager::ControlledActor", call.actor) &&
          w.address("pa::ClientNormalInGameActor::vftable", normal) &&
          w.address("pa::ClientChildOnlyInGameActor::vftable", child) &&
          w.read(call.actor, 0, actual, "player vtable"))) return false;
    call.player_slot = manager + offset;
    if (actual != normal && actual != child) return w.reject("not a checked controlled client actor");
    if (!(w.read(call.actor, 0x88, type, "actor type") && w.read(type, 1, kind, "actor type kind"))) return false;
    if (kind != 1) return w.reject("request requires the native client actor branch");
    if (!(w.member(call.actor, "Actor::Components", components) &&
          w.member(components, "ActorComponents::Equipment", equipment) &&
          w.address("pa::ClientEquipSlotActorComponent::vftable", expected) &&
          w.read(equipment, 0, actual, "equipment vtable") && w.read(equipment, 8, owner, "equipment owner"))) return false;
    if (expected != actual || owner != call.actor) return w.reject("equipment vtable or owner differs");
    if (!call.equip && !call.use_item) return true;
    if (!(w.member(components, "ActorComponents::Inventory", call.holder) &&
          w.address("pa::ClientInventoryActorComponent::vftable", expected) &&
          w.read(call.holder, 0, actual, "inventory vtable") && w.read(call.holder, 8, owner, "inventory owner"))) return false;
    return (actual == expected && owner == call.actor) || w.reject("inventory vtable or owner differs");
}
bool request_item(Walk& w, EquipmentRequest& call) {
    std::uintptr_t buckets = 0, offset = 0, stride = 0, row_offset = 0, amount_offset = 0, count_offset = 0;
    std::uint32_t count = 0;
    if (!(w.member(call.holder, "InventoryHolder::Buckets", buckets) &&
          w.value("InventoryHolder::BucketCount", offset) && w.read(call.holder, offset, count, "bucket count") &&
          w.value("InventoryBucket::SlotCount", count_offset) && w.value("InventoryItem::Stride", stride) &&
          w.value("InventoryItem::Row", row_offset) && w.value("InventoryItem::Amount", amount_offset))) return false;
    if (count > 256 || stride != 0xC8 || row_offset != 8 || amount_offset != 0x10)
        return w.reject("unsupported request inventory layout or bucket count");
    bool found = false;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uintptr_t bucket = 0, slots = 0;
        std::uint16_t external = 0;
        std::int16_t capacity = 0;
        if (!(w.read(buckets, i * sizeof(std::uintptr_t), bucket, "bucket pointer") &&
              w.read(bucket, 0x10, external, "external bucket"))) return false;
        if (external != call.bucket) continue;
        if (found) return w.reject("duplicate inventory bucket");
        found = true;
        if (!(w.read(bucket, count_offset, capacity, "inventory slot count") &&
              w.read(bucket, 0, slots, "inventory slots"))) return false;
        if (capacity < 0 || capacity > 4096 || call.index >= capacity) return w.reject("inventory index is out of range");
        if (!slots || slots > UINTPTR_MAX - call.index * stride) return w.reject("invalid inventory slots pointer");
        call.item = slots + call.index * stride;
        unsigned char readable[0xC8];
        if (!guarded_read(call.item, readable, sizeof readable)) return w.reject("unreadable: inventory item");
        std::memcpy(&call.identity, readable, 8);
        std::memcpy(&call.row, readable + row_offset, 2);
        std::memcpy(&call.amount, readable + amount_offset, 8);
        if (call.row == 0xFFFF || call.amount <= 0) return w.reject("inventory slot is empty");
    }
    return found || w.reject("inventory bucket is absent");
}
bool request_slot(Walk& w, std::uintptr_t equipment, EquipmentRequest& call) {
    std::uintptr_t storage = 0, records = 0, stride = 0, tag_offset = 0, row_offset = 0, amount_offset = 0;
    std::uint32_t count = 0, capacity = 0;
    if (!(w.member(equipment, "CommonEquipSlotActorComponent::StorageOffset", storage) &&
          w.value("EquipmentSlotRecord::Stride", stride) && w.value("EquipmentSlotRecord::SlotTag", tag_offset) &&
          w.value("InventoryItem::Row", row_offset) && w.value("InventoryItem::Amount", amount_offset) &&
          w.read(storage, 8, records, "equipment records") && w.read(storage, 0x10, count, "equipment count") &&
          w.read(storage, 0x14, capacity, "equipment capacity"))) return false;
    if (stride != 0xD0 || tag_offset != 0xC8 || row_offset != 8 || amount_offset != 0x10 ||
        count > 256 || count > capacity) return w.reject("unsupported request equipment layout or count");
    unsigned found = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint16_t tag = 0, row = 0;
        std::int64_t amount = 0;
        if (!(w.read(records, i * stride + tag_offset, tag, "slot tag") &&
              w.read(records, i * stride + row_offset, row, "equipped row") &&
              w.read(records, i * stride + amount_offset, amount, "equipped amount"))) return false;
        if (tag == call.tag && row != 0xFFFF && amount > 0) ++found;
    }
    return found == 1 || w.reject(found ? "duplicate equipped slot" : "equipped slot is empty or absent");
}
bool prepare_request(Script& s, EquipmentRequest& call) {
    Walk w(s);
    std::uintptr_t equipment = 0, sender = 0;
    bool ok = request_player(w, call, equipment) && w.address("ClientRequest::SendPacket", sender) &&
        w.address(call.use_item ? "UsableItem::Use" : call.equip ? "ActorEquipment::RequestEquipItem" : "ActorEquipment::RequestUnequipItem", call.builder) &&
        w.value(call.use_item ? "ClientRequest::UseItemPacketKind" : call.equip ? "ClientRequest::EquipPacketKind" : "ClientRequest::UnequipPacketKind", call.packet);
    if (ok && (!call.packet || call.packet > UINT16_MAX)) ok = w.reject("unsupported request packet kind");
    if (ok && (call.equip || call.use_item)) ok = request_item(w, call) &&
        w.address("Inventory::GetHolder", call.get_holder) && w.address("Inventory::GetItem", call.get_item) &&
        w.address("Inventory::GetBucketForItemRow", call.item_bucket);
    if (ok && call.equip) ok =
        w.address("UsableItem::Construct", call.construct) && w.address("UsableItem::Copy", call.copy) &&
        w.address("UsableItem::Destroy", call.destroy);
    if (ok && !call.equip && !call.use_item) ok = request_slot(w, equipment, call);
    if (!ok) { s.scratch = w.reason(); return false; }
    try {
        if (!s.owner.requirements.observe_requests) { s.scratch = "sender observer requires CDAL hooks"; return false; }
        std::string error;
        if (!s.owner.requirements.observe_requests(s.owner.requirements.user, error)) {
            s.scratch = "sender observer unavailable: " + error; return false;
        }
    } catch (...) { s.scratch = "sender observer installation failed"; return false; }
    return true;
}
void call_request_seh(EquipmentRequest* call, NativeFault* fault) {
    __try {
        if (call->equip || call->use_item) {
            fault->phase = "inventory lookup";
            auto* holder = reinterpret_cast<GetHolder>(call->get_holder)(reinterpret_cast<void*>(call->actor));
            if (reinterpret_cast<std::uintptr_t>(holder) != call->holder) { call->refused = "native holder differs"; return; }
            std::uint16_t bucket = 0xFFFF;
            reinterpret_cast<ItemBucket>(call->item_bucket)(holder, &bucket, call->row, 0);
            if (bucket != call->bucket) { call->refused = "item row maps to a different inventory bucket"; return; }
            const auto* item = reinterpret_cast<GetItem>(call->get_item)(holder, call->bucket, static_cast<std::int16_t>(call->index));
            if (reinterpret_cast<std::uintptr_t>(item) != call->item) { call->refused = "native inventory item differs"; return; }
            if (call->equip) {
                fault->phase = "item view construction";
                reinterpret_cast<ItemConstruct>(call->construct)(call->view);
                call->constructed = true;
                reinterpret_cast<ItemCopy>(call->copy)(call->view, item);
            } else if (!guarded_read(call->item, call->view, 0x18)) {
                call->refused = "inventory item became unreadable before request"; return;
            }
            std::uint64_t identity = 0; std::uint16_t row = 0; std::int64_t amount = 0;
            std::memcpy(&identity, call->view, 8); std::memcpy(&row, call->view + 8, 2);
            std::memcpy(&amount, call->view + 0x10, 8);
            if (identity != call->identity || row != call->row || amount != call->amount) {
                call->refused = "inventory item changed before request"; return;
            }
            if (call->equip) std::memcpy(call->view + 0xCA, &call->index, sizeof call->index);
        }
        std::uintptr_t current = 0;
        if (!guarded_read(call->player_slot, &current, sizeof current) || current != call->actor) {
            call->refused = "controlled actor changed before request"; return;
        }
        fault->phase = call->use_item ? "item-use builder" : call->equip ? "equip builder" : "unequip builder";
        // __finally clears TLS on normal return, C++ exceptions and caught SEH.
        __try {
            in_flight_request = &call->observed;
            if (call->use_item) reinterpret_cast<RequestUseItem>(call->builder)(reinterpret_cast<void*>(call->holder),
                &call->wrapper_result, reinterpret_cast<void*>(call->actor), call->bucket, call->index,
                1, 0xFFFF, &call->use_auxiliary);
            else if (call->equip) reinterpret_cast<RequestEquip>(call->builder)(reinterpret_cast<void*>(call->actor),
                &call->wrapper_result, call->view, call->tag);
            else reinterpret_cast<RequestUnequip>(call->builder)(reinterpret_cast<void*>(call->actor), &call->wrapper_result, call->tag);
        } __finally { in_flight_request = nullptr; }
    } __except (native_exception_filter(GetExceptionInformation(), fault)) {}
}
void destroy_request_view_seh(EquipmentRequest* call, NativeFault* fault) {
    __try { reinterpret_cast<ItemDestroy>(call->destroy)(call->view); }
    __except (native_exception_filter(GetExceptionInformation(), fault)) {}
}
bool invoke_request(Script& s, EquipmentRequest& call) {
    NativeFault fault; fault.phase = "inventory lookup";
    const char* operation = call.use_item ? "native item-use request" : "native equipment request";
    try {
        call_request_seh(&call, &fault);
        if (fault.code) s.native_failure = native_fault_reason(fault, operation);
    } catch (...) { s.native_failure = std::string(operation) + " C++ exception during " + fault.phase; }
    if (call.constructed) {
        NativeFault cleanup; cleanup.phase = "item view destruction";
        try {
            destroy_request_view_seh(&call, &cleanup);
            if (cleanup.code && s.native_failure.empty()) s.native_failure = native_fault_reason(cleanup, "native equipment request");
        } catch (...) { if (s.native_failure.empty()) s.native_failure = "native equipment request C++ exception during item view destruction"; }
    }
    if (!s.native_failure.empty()) { s.changes_allowed = false; s.scratch = s.native_failure; return false; }
    const char* reason = call.refused ? call.refused : call.observed.failure(static_cast<std::uint16_t>(call.packet));
    if (reason) { s.scratch = reason; return false; }
    return true;
}
bool request_number(lua_State* L, int arg, std::uint16_t& out, unsigned max) {
    const double n = lua_type(L, arg) == LUA_TNUMBER ? lua_tonumber(L, arg) : -1;
    if (!std::isfinite(n) || n < 0 || n > max || n != std::floor(n)) return false;
    out = static_cast<std::uint16_t>(n); return true;
}
int request(lua_State* L, bool equip, bool use_item = false) {
    auto& s = script(L);
    if (!s.native_failure.empty()) return failure(L, s.native_failure.c_str());
    if (!s.changes_allowed || s.console) return failure(L, "changes permission is not active");
    if (s.stopping) return failure(L, "changes are unavailable during unload");
    if (std::this_thread::get_id() != s.owner.game_thread) return failure(L, "changes require the game thread");
    assert(std::this_thread::get_id() == s.owner.game_thread);
    if (in_flight_request) return failure(L, "a client request is already in flight on this thread");
    EquipmentRequest call; call.equip = equip; call.use_item = use_item;
    if (use_item && lua_gettop(L) != 2) return failure(L, "use_item requires bucket and index only");
    if ((equip || use_item) && !request_number(L, 1, call.bucket, 65534)) return failure(L, "bucket must be an integer from 0 through 65534");
    if ((equip || use_item) && !request_number(L, 2, call.index, 32767)) return failure(L, "index must be an integer from 0 through 32767");
    if (!use_item && !request_number(L, equip ? 3 : 1, call.tag, 32767)) return failure(L, "slot_tag must be an explicit integer from 0 through 32767");
    if (!prepare_request(s, call) || !invoke_request(s, call)) return failure(L, s.scratch.c_str());
    lua_pushboolean(L, true); return 1;
}
int request_equip(lua_State* L) { return request(L, true); }
int request_unequip(lua_State* L) { return request(L, false); }
int request_use_item(lua_State* L) { return request(L, false, true); }
