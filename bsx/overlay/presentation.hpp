// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <array>
#include <cstdint>
#include <cstddef>

namespace bsx::overlay {
// Loaded providers are evidence of a possible proxy, NOT proof that FG is on.
// Do not load DLLs or query undocumented provider objects. The generic AMD
// loader and upscaling-only DLLs intentionally do not qualify on their own.
template<class Loaded> const wchar_t* frame_generation_provider(Loaded loaded) {
    for (const auto* name : {L"amd_fidelityfx_framegeneration_dx12.dll",
                            L"ffx_fsr3_x64.dll", L"nvngx_dlssg.dll",
                            L"sl.dlss_g.dll", L"libxess_fg.dll"})
        if (loaded(name)) return name;
    return nullptr;
}

// Match the pinned ImGui DX12 backend's render-buffer ring, which advances per
// RenderDrawData call, not per swap-chain buffer index or BSX FRAME.
class SubmissionRing {
    std::array<uint64_t, 16> fences_{};
    size_t count_ = 0, slot_ = 0;
public:
    bool reset(size_t count) {
        if (count < 2 || count > fences_.size()) return false;
        count_ = count; slot_ = 0; fences_.fill(0); return true;
    }
    size_t slot() const { return slot_; }
    uint64_t required() const { return fences_[slot_]; }
    void submitted(uint64_t value) { fences_[slot_] = value; slot_ = (slot_ + 1) % count_; }
};

struct PresentCounter {
    uintptr_t chain = 0;
    uint64_t presents = 0, nested = 0, drawn = 0, waits = 0, accepted = 0;
    int back_buffer = -1;
};
}
