// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <Windows.h>
#include <dxgi1_4.h>
#include <stdexcept>

namespace bsx::overlay {
// This overlay uses only the game's window. Refuse the backend's unused
// secondary-viewport factory path and avoid an eager DXGI import at DLL load.
inline HRESULT WINAPI backend_create_factory(REFIID, void** factory) {
    if (factory) *factory = nullptr;
    return E_NOTIMPL;
}
inline void backend_check(bool ok, const char* expression) {
    if (!ok) throw std::runtime_error(expression);
}
// ImGui's pinned DX12 backend otherwise waits indefinitely during font upload.
// Zero-time polls keep their normal semantics. If a submitted upload times out,
// upstream's raw temporary resources are deliberately retained by the exception;
// releasing them while the GPU may still use them would be unsafe.
inline DWORD backend_wait(HANDLE event, DWORD timeout) {
    const DWORD bound = timeout > 500 ? 500 : timeout;
    const DWORD result = ::WaitForSingleObject(event, bound);
    if (result == WAIT_FAILED || (result == WAIT_TIMEOUT && timeout != 0))
        throw std::runtime_error("off: ImGui DX12 GPU wait failed/timed out; upload resources retained");
    return result;
}
}
