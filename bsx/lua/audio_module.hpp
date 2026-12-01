// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <cstdint>
#include <memory>

struct lua_State;

namespace bsx::lua {
struct Runtime;
struct Script;

struct AudioRuntime {
    struct Impl;
    std::unique_ptr<Impl> impl;
    AudioRuntime();
    ~AudioRuntime();
    AudioRuntime(const AudioRuntime&) = delete;
    AudioRuntime& operator=(const AudioRuntime&) = delete;
};

void setup_audio_module(lua_State*, int bsx_table);
void cleanup_audio(Script&);
void tick_audio(Runtime&);
bool cancel_audio_handle(Script&, uint64_t id) noexcept;
bool is_audio_handle_active(const Script&, uint64_t id) noexcept;
} // namespace bsx::lua
