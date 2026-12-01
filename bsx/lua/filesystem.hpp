// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <filesystem>
#include <functional>
#include <memory>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace bsx::lua {
// ASCII relative paths, with Windows aliases/streams/devices rejected.
bool safe_relative_path(std::string_view);
using ScriptFiles = std::map<std::string, std::string, std::less<>>;
std::string changes_fingerprint(const ScriptFiles&);
class Directory {
public:
    explicit Directory(const std::filesystem::path&);
    ~Directory();
    Directory(const Directory&) = delete;
    Directory& operator=(const Directory&) = delete;
    std::string read(std::string_view relative, std::size_t max_bytes, bool optional = false) const;
    void consume(std::string_view relative, std::size_t max_bytes,
                 const std::function<void(std::string_view, const std::filesystem::path&)>&) const;
    void create_child(std::string_view name) const;
    void write(std::string_view relative, std::string_view bytes, std::size_t quota) const;
    void write_settings(std::string_view bytes) const;
    bool exists(std::string_view relative) const;
    std::vector<std::string> list(std::string_view subdir, std::size_t max_entries = 256) const;
    bool remove(std::string_view relative) const;
    bool mkdir(std::string_view subdir) const;
    std::size_t usage(std::size_t quota) const;
    ScriptFiles changes_snapshot() const; // all static files; excludes writable data/
    const std::filesystem::path& path() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace bsx::lua
