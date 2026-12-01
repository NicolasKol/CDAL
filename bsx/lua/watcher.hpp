// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace bsx::lua {
// Overlapped directory notifications are consumed only at FRAME. No watcher
// thread calls Lua. "*" means an overflow and requests a complete rescan.
struct WatchEvent {
    std::string folder;
    bool settings_only = false;
};

class Watcher {
public:
    explicit Watcher(const std::filesystem::path&);
    ~Watcher();
    std::vector<WatchEvent> poll();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
