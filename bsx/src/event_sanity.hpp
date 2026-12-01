// Legacy request observers shared by the ASI and fake-hook tests. No completion changes.
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include "thunk.hpp"
#include <atomic>
#include <cstdint>
#include <string>

namespace bsx {
class Loader;

// Counts receivers of an unexpected class. One such call is skipped (the game's function
// still runs) and logged once; only a run of kLimit with no expected receiver in between
// switches the event off, since the trace hasn't shown which classes reach these sites.
struct ReceiverCheck {
    static constexpr unsigned kLimit = 32;
    std::atomic<unsigned> run{0};
    std::atomic<bool> logged{false};
    bool pass(Loader& loader, std::uint32_t event, bool expected, const char* why) noexcept;
};

struct EventContext {
    Loader* loader = nullptr;
    std::uintptr_t equipment_vtable = 0;
    ReceiverCheck equip, unequip;
};
// Installation-time checks; the component's actual vtable is checked on each invocation.
std::string event_site_error(std::uint32_t event, std::uintptr_t site, std::uintptr_t equipment_vtable);
void BSX_MSABI on_save_load(void* user, const std::uint64_t* args);
void BSX_MSABI on_equip(void* user, const std::uint64_t* args);
void BSX_MSABI on_unequip(void* user, const std::uint64_t* args);
}
