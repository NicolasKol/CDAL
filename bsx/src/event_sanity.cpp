// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "event_sanity.hpp"
#include "loader.hpp"
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fstream>
#include <sys/uio.h>
#include <unistd.h>
#endif

namespace bsx {
namespace {
template<class T> bool read(const void* source, T& value) noexcept {
    if (!source) return false;
#if defined(_WIN32) && defined(_MSC_VER)
    __try { value = *static_cast<const T*>(source); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
#elif defined(_WIN32)
    SIZE_T copied = 0;
    return ReadProcessMemory(GetCurrentProcess(), source, &value, sizeof value, &copied) && copied == sizeof value;
#else
    iovec local{&value, sizeof value}, remote{const_cast<void*>(source), sizeof value};
    return process_vm_readv(getpid(), &local, 1, &remote, 1, 0) == sizeof value;
#endif
}
bool executable(std::uintptr_t address) {
#ifdef _WIN32
    MEMORY_BASIC_INFORMATION mbi{};
    if (!address || !VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof mbi) || mbi.State != MEM_COMMIT ||
        (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const auto access = mbi.Protect & 0xff;
    return access == PAGE_EXECUTE || access == PAGE_EXECUTE_READ || access == PAGE_EXECUTE_READWRITE || access == PAGE_EXECUTE_WRITECOPY;
#else
    std::ifstream maps("/proc/self/maps");
    std::string line;
    while (std::getline(maps, line)) {
        unsigned long long begin = 0, end = 0;
        char access[5]{};
        if (std::sscanf(line.c_str(), "%llx-%llx %4s", &begin, &end, access) == 3 && begin <= address && address < end)
            return access[2] == 'x';
    }
    return false;
#endif
}
bool equipment_ok(EventContext& context, std::uint32_t event, const void* component) {
    if (!context.loader->event_enabled(event)) return false;
    std::uintptr_t actual = 0;
    const bool expected = context.equipment_vtable && read(component, actual) && actual == context.equipment_vtable;
    auto& check = event == BSX_EVENT_EQUIP ? context.equip : context.unequip;
    return check.pass(*context.loader, event, expected,
                      "equipment vtable mismatch or unreadable component; expected CDAL_ID_pa_ClientEquipSlotActorComponent_vftable");
}
}

bool ReceiverCheck::pass(Loader& loader, std::uint32_t event, bool expected, const char* why) noexcept {
    if (expected) {
        run.store(0);
        return true;
    }
    try {
        if (run.fetch_add(1) + 1 >= kLimit)
            loader.disable_event(event, std::string(why) + " (" + std::to_string(kLimit) + " calls in a row)");
        else if (!logged.exchange(true))
            loader.log(nullptr, BSX_LOG_WARN, "event " + std::to_string(event) + ": skipped a call: " + why +
                       " (logged once; " + std::to_string(kLimit) + " in a row switch the event off)");
    } catch (...) {
    }
    return false;
}

std::string event_site_error(std::uint32_t event, std::uintptr_t site, std::uintptr_t equipment_vtable) {
    if (!executable(site)) return "resolved hook site is not committed executable memory";
    if (event == BSX_EVENT_EQUIP || event == BSX_EVENT_UNEQUIP) {
        std::uintptr_t first = 0;
        if (!equipment_vtable || !read(reinterpret_cast<void*>(equipment_vtable), first) || !executable(first))
            return "equipment vtable is unavailable, unreadable or has a non-executable first entry";
    }
    return {};
}

void BSX_MSABI on_save_load(void* user, const std::uint64_t* args) {
    auto& context = *static_cast<EventContext*>(user);
    if (!context.loader->event_enabled(BSX_EVENT_SAVE_LOAD)) return;
    bsx_save_load_event e{sizeof e, 0, static_cast<std::uint32_t>(args[3]), 0};
    if (!read(reinterpret_cast<const void*>(args[2]), e.key)) {
        context.loader->disable_event(BSX_EVENT_SAVE_LOAD, "save key pointer is unreadable");
        return;
    }
    context.loader->send(BSX_EVENT_SAVE_LOAD, &e);
}
void BSX_MSABI on_equip(void* user, const std::uint64_t* args) {
    auto& context = *static_cast<EventContext*>(user);
    const auto component = reinterpret_cast<void*>(args[0]);
    if (!equipment_ok(context, BSX_EVENT_EQUIP, component)) return;
    bsx_equip_event e{sizeof e, component, static_cast<std::uint16_t>(args[2]),
                     static_cast<std::uint16_t>(args[3]), static_cast<std::uint16_t>(args[9])};
    context.loader->send(BSX_EVENT_EQUIP, &e);
}
void BSX_MSABI on_unequip(void* user, const std::uint64_t* args) {
    auto& context = *static_cast<EventContext*>(user);
    const auto component = reinterpret_cast<void*>(args[0]);
    if (!equipment_ok(context, BSX_EVENT_UNEQUIP, component)) return;
    bsx_equip_event e{sizeof e, component, 0xFFFF, 0xFFFF, static_cast<std::uint16_t>(args[2])};
    context.loader->send(BSX_EVENT_UNEQUIP, &e);
}
}
