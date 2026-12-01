// Guarded, allocation-free reads for optional BSX observations. No lifetime guarantee.
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <cstdint>
#include <limits>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/uio.h>
#include <unistd.h>
#endif

namespace bsx {
template<class T> bool guarded_read(std::uintptr_t address, T& value) noexcept {
    if (!address || address > (std::numeric_limits<std::uintptr_t>::max)() - (sizeof(T) - 1)) return false;
#if defined(_WIN32) && defined(_MSC_VER)
    __try { value = *reinterpret_cast<const T*>(address); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
#elif defined(_WIN32)
    SIZE_T copied = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                             &value, sizeof value, &copied) && copied == sizeof value;
#else
    iovec local{&value, sizeof value}, remote{reinterpret_cast<void*>(address), sizeof value};
    return process_vm_readv(getpid(), &local, 1, &remote, 1, 0) == sizeof value;
#endif
}
template<class T> bool guarded_member(std::uintptr_t object, std::uintptr_t offset, T& value) noexcept {
    return object && offset <= (std::numeric_limits<std::uintptr_t>::max)() - object &&
        guarded_read(object + offset, value);
}
}
