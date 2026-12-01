// Native completion-event adapter; called by the ASI's existing event installer and FRAME hook.
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <cstdint>
#include <string>

namespace bsx {
class Loader;
std::string enable_completion(std::uint32_t event, Loader& loader);
void completion_frame(std::uint64_t frame);
// CompletionTrace=1 in bsx.ini: log each observer's counts and the correlation state.
void set_completion_trace(bool on);
// Read once from [BSX] WorldReady before any plugin/early event is installed.
void set_world_ready(bool on);
} // namespace bsx
