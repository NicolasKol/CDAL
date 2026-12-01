// Notify thunks: a function detour that works for any prototype. It saves the argument registers,
// calls notify(user, args) and then jumps to *original with every argument as it was, so BSX can
// observe a game function through a CDAL function hook (and share its chain with other mods)
// without knowing the function's signature.
//
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once

#include <cstdint>

namespace bsx {

#if defined(_WIN32)
#define BSX_MSABI
#else
#define BSX_MSABI __attribute__((ms_abi))  // the game's calling convention, for the Linux tests
#endif

// args[0..3] = rcx, rdx, r8, r9 at entry; args[4] is the return address; args[5..8] are the
// shadow space and args[9] is the fifth argument.
using NotifyFn = void(BSX_MSABI*)(void* user, const std::uint64_t* args);

// Executable code that does the above, or nullptr. Never freed: a hook may still run it.
// original must stay valid for the life of the process; the hook manager fills it in.
void* make_notify_thunk(NotifyFn notify, void* user, void* const* original);

}  // namespace bsx
