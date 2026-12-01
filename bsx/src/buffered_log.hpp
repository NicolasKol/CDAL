// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <bsx/bsx.h>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace bsx {
class BufferedLog {
public:
    static constexpr unsigned lines_per_second = 100;
    static constexpr std::size_t capacity = 256 * 1024;
    static constexpr std::size_t message_limit = 2048;
    BufferedLog(const std::filesystem::path& path, std::function<void()> maintenance);
    ~BufferedLog();
    void write(const std::string& name, bsx_log_level level, const std::string& message, bool critical = false);
    void flush();
    // Fatal-exception / process-detach path: never wait for a possibly stopped writer.
    void try_flush() noexcept;
private:
    struct Rate {
        std::chrono::steady_clock::time_point start{};
        unsigned count = 0;
        std::uint64_t suppressed = 0;
    };
    void flush_locked(bool sync = false);
#ifdef _WIN32
    void write_raw_locked(const std::string& data, bool sync) noexcept;
#endif
    void run();
    std::mutex mutex_;
    std::condition_variable wake_;
    std::ofstream file_;
    void* raw_handle_ = nullptr; // emergency lock-free / VEH WriteFile flush handle on Windows
    std::string pending_;
    std::map<std::string, Rate> rates_;
    std::uint64_t overflow_ = 0;
    bool stopping_ = false;
    std::function<void()> maintenance_;
    std::thread worker_;
};
}
