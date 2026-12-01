// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "buffered_log.hpp"
#include <cstdio>
#include <cstring>
#include <ctime>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace bsx {
namespace {
std::filesystem::path rotate_target(const std::filesystem::path& path) {
    auto stem = path.stem();
    stem += ".old";
    stem += path.extension();
    return path.parent_path() / stem;
}
void rotate_previous(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return;
    const auto old = rotate_target(path);
#ifdef _WIN32
    ::MoveFileExW(path.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
#else
    std::filesystem::rename(path, old, ec);
#endif
}
std::ofstream open_rotated(const std::filesystem::path& path) {
    rotate_previous(path);
#ifdef _WIN32
    return std::ofstream();
#else
    {
        std::ofstream trunc_out(path, std::ios::binary | std::ios::trunc);
    }
    return std::ofstream(path, std::ios::binary | std::ios::app);
#endif
}
}  // namespace

BufferedLog::BufferedLog(const std::filesystem::path& path, std::function<void()> maintenance)
    : file_(open_rotated(path)), maintenance_(std::move(maintenance)) {
#ifdef _WIN32
    HANDLE trunc_h = ::CreateFileW(path.c_str(), GENERIC_WRITE,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                   nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (trunc_h != INVALID_HANDLE_VALUE) ::CloseHandle(trunc_h);
    HANDLE h = ::CreateFileW(path.c_str(), FILE_APPEND_DATA,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) raw_handle_ = h;
#endif
    pending_.reserve(capacity);
    worker_ = std::thread([this] { run(); });
}
BufferedLog::~BufferedLog() {
    { std::lock_guard<std::mutex> lock(mutex_); stopping_ = true; }
    wake_.notify_one();
    worker_.join();
#ifdef _WIN32
    if (raw_handle_) {
        ::CloseHandle(static_cast<HANDLE>(raw_handle_));
        raw_handle_ = nullptr;
    }
#endif
}
void BufferedLog::write(const std::string& name, bsx_log_level level, const std::string& message, bool critical) {
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lock(mutex_);
    if (!critical && !name.empty()) {
        auto& rate = rates_[name];
        if (now - rate.start >= std::chrono::seconds(1)) { rate.start = now; rate.count = 0; }
        if (rate.count >= lines_per_second) { ++rate.suppressed; return; }
        ++rate.count;
    }
    const auto wall = std::chrono::system_clock::now();
    const auto t = std::chrono::system_clock::to_time_t(wall);
    std::tm tm{};
#ifdef _WIN32
    ::localtime_s(&tm, &t);
#else
    ::localtime_r(&t, &tm);
#endif
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(wall.time_since_epoch()).count() % 1000;
    const char* levels[] = {"debug", "info ", "warn ", "error"};
    const auto index = static_cast<unsigned>(level);
    char stamp[64];
    std::snprintf(stamp, sizeof stamp, "%04d-%02d-%02d %02d:%02d:%02d.%03d %s ",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec,
                  static_cast<int>(ms), index < 4 ? levels[index] : "?    ");
    std::string line = stamp;
    if (!name.empty()) line += "[" + name.substr(0, 256) + "] ";
    line.append(message, 0, message_limit);
    if (message.size() > message_limit) line += " [truncated]";
    line += '\n';
    if (critical) {
        pending_ += line;
        flush_locked(true);
    } else if (pending_.size() + line.size() <= capacity) {
        pending_ += line;
    } else {
        ++overflow_;
    }
}
#ifdef _WIN32
void BufferedLog::write_raw_locked(const std::string& data, bool sync) noexcept {
    if (!raw_handle_ || data.empty()) return;
    DWORD done = 0;
    const auto len = data.size();
    std::size_t off = 0;
    while (off < len) {
        const DWORD chunk = static_cast<DWORD>((std::min)(len - off, std::size_t(1u << 20)));
        if (!::WriteFile(static_cast<HANDLE>(raw_handle_), data.data() + off, chunk, &done, nullptr) || !done)
            break;
        off += done;
    }
    if (sync) ::FlushFileBuffers(static_cast<HANDLE>(raw_handle_));
}
#endif
void BufferedLog::flush_locked(bool sync) {
    for (auto& entry : rates_) {
        if (!entry.second.suppressed) continue;
        pending_ += "warn  [" + entry.first + "] suppressed " + std::to_string(entry.second.suppressed)
                 + " log line(s): rate limit " + std::to_string(lines_per_second) + "/s\n";
        entry.second.suppressed = 0;
    }
    if (overflow_) {
        pending_ += "warn  BSX log buffer full: dropped " + std::to_string(overflow_) + " line(s)\n";
        overflow_ = 0;
    }
#ifdef _WIN32
    write_raw_locked(pending_, sync);
    pending_.clear();
#else
    (void)sync;
    file_ << pending_;
    pending_.clear();
    file_.flush();
#endif
}
void BufferedLog::flush() { std::lock_guard<std::mutex> lock(mutex_); flush_locked(true); }
void BufferedLog::try_flush() noexcept {
    if (!mutex_.try_lock()) return;
#ifdef _WIN32
    write_raw_locked(pending_, true);
    pending_.clear();
#else
    flush_locked(true);
#endif
    mutex_.unlock();
}
void BufferedLog::run() {
    std::unique_lock<std::mutex> lock(mutex_);
    for (;;) {
        wake_.wait_for(lock, std::chrono::milliseconds(250), [this] { return stopping_; });
        flush_locked();
        if (stopping_) return;
        lock.unlock();
        maintenance_();
        lock.lock();
    }
}
}
