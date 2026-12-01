// Run history of cdal.dll: at a game start, the run before is kept in CDAL\runs\<start>-<pid>\, so a
// failed run survives later starts. See docs/agents/MAINTAINER_NOTES.md ("Session record") and
// docs/reference/FORMAT.md ("Run history").
//
// This runs once, from cdal_session_start, before session.json becomes session-prev.json and before
// hooks.log rotates. Unlike the rest of the session record it may use the heap: no crash or detach
// path ever gets here.
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#define CDAL_BUILDING_DLL
#include "runtime.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#ifdef _WIN32
namespace {
namespace fs = std::filesystem;

constexpr std::size_t kLogPart = 1024 * 1024;     // each copied log keeps at most its last 1 MB
constexpr std::size_t kLogHead = 64 * 1024;       // ... and a cut hooks.log part its first 64 KB too
constexpr std::size_t kReadMax = 16 * 1024 * 1024;  // never read more than this of a log
constexpr int kKeepNewest = 5;
constexpr int kKeepFailed = 3;

// ---------------------------------------------------------------------------
// SHA-256 (FIPS 180-4). In this file so cdal.dll imports nothing new: bin64 is full of proxy DLLs.
// ---------------------------------------------------------------------------
class Sha256 {
public:
    void update(const unsigned char* p, std::size_t n) {
        len_ += n;
        while (n) {
            const std::size_t k = std::min<std::size_t>(n, 64 - used_);
            std::memcpy(buf_ + used_, p, k);
            used_ += k;
            p += k;
            n -= k;
            if (used_ == 64) {
                block(buf_);
                used_ = 0;
            }
        }
    }
    std::string hex() {
        const std::uint64_t bits = len_ * 8;
        const unsigned char pad = 0x80;
        update(&pad, 1);
        const unsigned char zero = 0;
        while (used_ != 56) update(&zero, 1);
        unsigned char tail[8];
        for (int i = 0; i < 8; ++i) tail[i] = static_cast<unsigned char>(bits >> (56 - 8 * i));
        update(tail, 8);
        char out[65];
        for (int i = 0; i < 8; ++i) std::snprintf(out + 8 * i, 9, "%08x", h_[i]);
        return std::string(out, 64);
    }

private:
    static std::uint32_t rotr(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void block(const unsigned char* p) {
        static const std::uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (std::uint32_t(p[4 * i]) << 24) | (std::uint32_t(p[4 * i + 1]) << 16) |
                   (std::uint32_t(p[4 * i + 2]) << 8) | std::uint32_t(p[4 * i + 3]);
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t t1 = h + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const std::uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        h_[0] += a;
        h_[1] += b;
        h_[2] += c;
        h_[3] += d;
        h_[4] += e;
        h_[5] += f;
        h_[6] += g;
        h_[7] += h;
    }
    std::uint32_t h_[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    unsigned char buf_[64] = {};
    std::size_t used_ = 0;
    std::uint64_t len_ = 0;
};

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

// The last max bytes of a file (all of it if smaller); empty if it can't be read.
std::string read_tail(const fs::path& p, std::size_t max, bool* cut = nullptr) {
    if (cut) *cut = false;
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) return {};
    const std::streamoff size = f.tellg();
    if (size <= 0) return {};
    std::streamoff from = 0;
    if (static_cast<std::uintmax_t>(size) > max) {
        from = size - static_cast<std::streamoff>(max);
        if (cut) *cut = true;
    }
    std::string out(static_cast<std::size_t>(size - from), '\0');
    f.seekg(from);
    f.read(out.data(), static_cast<std::streamsize>(out.size()));
    out.resize(static_cast<std::size_t>(f.gcount()));
    return out;
}

bool write_text(const fs::path& p, const std::string& text) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(text.data(), static_cast<std::streamsize>(text.size()));
    return static_cast<bool>(f);
}

// "2026-11-17 14:03:09" (local) for a UTC file time.
std::string local_text(const FILETIME& ft) {
    FILETIME local{};
    SYSTEMTIME t{};
    if (!::FileTimeToLocalFileTime(&ft, &local) || !::FileTimeToSystemTime(&local, &t)) return {};
    char buf[32];
    std::snprintf(buf, sizeof buf, "%04u-%02u-%02u %02u:%02u:%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return buf;
}

// A file's last write time; empty if unknown.
std::string modified_text(const fs::path& p) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!::GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a)) return {};
    return local_text(a.ftLastWriteTime);
}

// When the file last changed in any way: the later of its last write time and its NTFS change time.
// Unzipping and copying keep the archive's write time (update-data.ps1 does both), but an overwritten
// file always gets a new change time.
std::string changed_text(const fs::path& p) {
    std::string out = modified_text(p);
    HANDLE h = ::CreateFileW(p.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return out;
    FILE_BASIC_INFO info{};
    if (::GetFileInformationByHandleEx(h, FileBasicInfo, &info, sizeof info)) {
        FILETIME ft;
        ft.dwLowDateTime = static_cast<DWORD>(info.ChangeTime.QuadPart & 0xFFFFFFFF);
        ft.dwHighDateTime = static_cast<DWORD>(static_cast<unsigned long long>(info.ChangeTime.QuadPart) >> 32);
        const std::string c = local_text(ft);
        if (c > out) out = c;
    }
    ::CloseHandle(h);
    return out;
}

std::string now_text() {
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%04u-%02u-%02u %02u:%02u:%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return buf;
}

// A file name from session.json, not a path: nothing that could leave the CDAL folder.
bool plain_name(const std::string& s) {
    if (s.empty() || s.size() > 120 || s == "." || s == "..") return false;
    for (const char c : s)
        if (c == '\\' || c == '/' || c == ':' || static_cast<unsigned char>(c) < 0x20) return false;
    return s.find("..") == std::string::npos;
}

// A path from UTF-8 text (fs::u8path is deprecated in C++20).
fs::path utf8_path(const std::string& s) {
    if (s.empty()) return {};
    const int wn = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (wn <= 0) return {};
    std::wstring w(static_cast<std::size_t>(wn), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), wn);
    return fs::path(w);
}

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

// ---------------------------------------------------------------------------
// session.json, written by cdal_session.cpp: just enough of a reader for its own output.
// ---------------------------------------------------------------------------

// The JSON string starting at text[at] (on its opening quote); at moves past it.
bool read_string(const std::string& text, std::size_t& at, std::string& out) {
    if (at >= text.size() || text[at] != '"') return false;
    out.clear();
    for (++at; at < text.size(); ++at) {
        const char c = text[at];
        if (c == '"') {
            ++at;
            return true;
        }
        if (c == '\\' && at + 1 < text.size()) {
            const char e = text[++at];
            if (e == 'u') {
                at += 4;  // only control characters are escaped this way; leave them out
                continue;
            }
            out += e == 'n' ? '\n' : e == 't' ? '\t' : e;
            continue;
        }
        out += c;
    }
    return false;
}

std::size_t value_at(const std::string& text, const char* key, std::size_t from = 0) {
    const std::string k = std::string("\"") + key + "\":";
    const std::size_t at = text.find(k, from);
    if (at == std::string::npos) return std::string::npos;
    std::size_t v = at + k.size();
    while (v < text.size() && (text[v] == ' ' || text[v] == '\n' || text[v] == '\r' || text[v] == '\t')) ++v;
    return v;
}

std::string json_string(const std::string& text, const char* key) {
    std::size_t at = value_at(text, key);
    std::string out;
    if (at == std::string::npos || !read_string(text, at, out)) return {};
    return out;
}

std::string json_number(const std::string& text, const char* key) {
    std::size_t at = value_at(text, key);
    std::string out;
    while (at != std::string::npos && at < text.size() && text[at] >= '0' && text[at] <= '9') out += text[at++];
    return out;
}

// The strings of an array of strings ("notes": [...]).
std::vector<std::string> json_strings(const std::string& text, const char* key) {
    std::vector<std::string> out;
    std::size_t at = value_at(text, key);
    if (at == std::string::npos || at >= text.size() || text[at] != '[') return out;
    ++at;
    std::string s;
    while (at < text.size() && text[at] != ']') {
        if (text[at] == '"') {
            if (!read_string(text, at, s)) break;
            out.push_back(s);
        } else {
            ++at;
        }
    }
    return out;
}

// Every value of "key": "..." anywhere in the text (the module of each row).
std::vector<std::string> json_all(const std::string& text, const char* key) {
    std::vector<std::string> out;
    std::string s;
    for (std::size_t from = 0;;) {
        std::size_t at = value_at(text, key, from);
        if (at == std::string::npos) break;
        if (read_string(text, at, s)) out.push_back(s);
        from = at;
    }
    return out;
}

void json_str(std::string& out, const std::string& s) {
    out += '"';
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += ch;
        } else if (c < 0x20) {
            char u[8];
            std::snprintf(u, sizeof u, "\\u%04x", c);
            out += u;
        } else {
            out += ch;
        }
    }
    out += '"';
}

// ---------------------------------------------------------------------------
// The run's part of hooks.log: from its own "session start:" line (matched by pid) to the end.
// ---------------------------------------------------------------------------

// Where the last "session start:" line naming this pid begins, or npos.
std::size_t start_line(const std::string& log, const std::string& pid) {
    const std::string tag = ", pid " + pid;
    std::size_t found = std::string::npos;
    for (std::size_t at = log.find("session start: "); at != std::string::npos; at = log.find("session start: ", at + 1)) {
        const std::size_t end = std::min(log.find('\n', at), log.size());
        const std::size_t p = log.find(tag, at);
        if (p == std::string::npos || p >= end) continue;
        const std::size_t after = p + tag.size();
        if (after < log.size() && log[after] >= '0' && log[after] <= '9') continue;  // pid 42 is not pid 421
        const std::size_t nl = log.rfind('\n', at);
        found = nl == std::string::npos ? 0 : nl + 1;
    }
    return found;
}

// Cuts text to its first head and last (max - head) bytes, at line ends, with a line saying so.
std::string cap(std::string text, std::size_t max, std::size_t head) {
    if (text.size() <= max) return text;
    std::size_t h = head ? text.rfind('\n', head) : std::string::npos;
    h = h == std::string::npos ? (head ? head : 0) : h + 1;
    std::size_t t = text.size() - (max - head);
    const std::size_t nl = text.find('\n', t);
    if (nl != std::string::npos && nl + 1 < text.size()) t = nl + 1;
    char line[96];
    std::snprintf(line, sizeof line, "[... %zu bytes cut by cdal.dll ...]\n", t - h);
    return text.substr(0, h) + line + text.substr(t);
}

// ---------------------------------------------------------------------------
// binaries.json: SHA-256 and file version of the code the run had loaded, as found now.
// ---------------------------------------------------------------------------

// The FILEVERSION of a PE's VS_VERSION_INFO resource, found in its bytes as they stream past (no
// version.dll). The key, its padding and the start of VS_FIXEDFILEINFO fit in kVersionTail bytes,
// which each chunk keeps from the one before.
constexpr std::size_t kVersionTail = 64;
bool find_version(const std::string& bytes, std::string& out) {
    static const char key[] = "V\0S\0_\0V\0E\0R\0S\0I\0O\0N\0_\0I\0N\0F\0O\0\0\0";
    const std::string k(key, sizeof key - 1);
    for (std::size_t at = bytes.find(k); at != std::string::npos; at = bytes.find(k, at + 1)) {
        if (at + k.size() + 8 + 16 > bytes.size()) return false;  // the rest comes with the next chunk
        for (std::size_t s = at + k.size(); s < at + k.size() + 8; ++s) {
            std::uint32_t v[4];
            std::memcpy(v, bytes.data() + s, sizeof v);
            if (v[0] != 0xFEEF04BDu) continue;
            char buf[48];
            std::snprintf(buf, sizeof buf, "%u.%u.%u.%u", v[2] >> 16, v[2] & 0xFFFF, v[3] >> 16, v[3] & 0xFFFF);
            out = buf;
            return true;
        }
    }
    return false;
}

// SHA-256 and file version of a file, read in 1 MB chunks. False if it can't be read to the end.
bool hash_file(const fs::path& p, std::uintmax_t size, std::string& sha, std::string& version) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    Sha256 h;
    std::string chunk(1024 * 1024, '\0'), window;
    std::uintmax_t done = 0;
    while (f) {
        f.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        const auto n = static_cast<std::size_t>(f.gcount());
        if (!n) break;
        h.update(reinterpret_cast<const unsigned char*>(chunk.data()), n);
        done += n;
        if (version.empty()) {
            window.append(chunk.data(), n);
            if (!find_version(window, version) && window.size() > kVersionTail) window.erase(0, window.size() - kVersionTail);
            else if (!version.empty()) window.clear();
        }
    }
    sha = h.hex();
    return done == size;
}

struct Binary {
    std::string file;  // file name only
    const char* role;
    fs::path path;  // empty: not found
};

fs::path self_path() {
    HMODULE self = nullptr;
    if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(&self_path), &self))
        return {};
    wchar_t buf[MAX_PATH];
    const DWORD n = ::GetModuleFileNameW(self, buf, MAX_PATH);
    return n && n < MAX_PATH ? fs::path(std::wstring(buf, n)) : fs::path();
}

fs::path loaded_module(const std::string& name) {
    const fs::path w = utf8_path(name);
    HMODULE m = w.empty() ? nullptr : ::GetModuleHandleW(w.c_str());
    if (!m) return {};
    wchar_t buf[MAX_PATH];
    const DWORD n = ::GetModuleFileNameW(m, buf, MAX_PATH);
    return n && n < MAX_PATH ? fs::path(std::wstring(buf, n)) : fs::path();
}

// cdal: the session's "cdal" version, to check cdal.dll's file version against.
void add_binary_row(std::string& out, const Binary& b, const std::string& started, const std::string& cdal, bool first) {
    out += first ? "\n    {\"file\": " : ",\n    {\"file\": ";
    json_str(out, b.file);
    out += ", \"role\": \"";
    out += b.role;
    out += '"';
    std::error_code ec;
    const std::uintmax_t size = b.path.empty() ? 0 : fs::file_size(b.path, ec);
    if (b.path.empty() || ec) {
        out += ", \"found\": false}";
        return;
    }
    std::string sha, version;
    if (!hash_file(b.path, size, sha, version)) sha.clear();
    const std::string modified = modified_text(b.path);
    const std::string changed = changed_text(b.path);
    char num[32];
    std::snprintf(num, sizeof num, "%llu", static_cast<unsigned long long>(size));
    out += ", \"size\": ";
    out += num;
    out += ", \"sha256\": \"" + sha + "\", \"version\": ";
    json_str(out, version);
    out += ", \"modified\": ";
    json_str(out, modified);
    // Hashed at the next start: a file changed after the run started may not be the one it ran, and
    // a cdal.dll whose version isn't the one the run reported certainly isn't.
    bool replaced = !changed.empty() && !started.empty() && changed > started;
    if (std::strcmp(b.role, "cdal") == 0 && !cdal.empty() && !version.empty() && version.rfind(cdal + ".", 0) != 0) replaced = true;
    out += replaced ? ", \"changed_since_run\": true}" : ", \"changed_since_run\": false}";
}

std::string binaries_json(const fs::path& dir, const std::string& session, const std::string& started) {
    const std::string cdal = json_string(session, "cdal");
    const fs::path bin64 = dir.parent_path();
    std::vector<Binary> list;
    std::vector<std::string> seen;
    auto add = [&](const std::string& file, const char* role, const fs::path& p) {
        const std::string key = lower(file);
        if (std::find(seen.begin(), seen.end(), key) != seen.end()) return;
        seen.push_back(key);
        list.push_back({file, role, p});
    };
    const fs::path self = self_path();
    add("cdal.dll", "cdal", self);
    std::error_code ec;
    for (fs::directory_iterator it(bin64, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = cdal::detail::path_utf8(it->path().filename());
        const std::string l = lower(name);
        if (l.rfind("bsx", 0) == 0 && l.size() > 4 && l.compare(l.size() - 4, 4, ".asi") == 0 && it->is_regular_file(ec))
            add(name, "bsx", it->path());
    }
    const fs::path plugins = bin64 / "BSX" / "plugins";
    ec.clear();
    for (fs::recursive_directory_iterator it(plugins, ec), end; !ec && it != end; it.increment(ec)) {
        if (it.depth() > 2) {
            it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        const std::string name = cdal::detail::path_utf8(it->path().filename());
        if (lower(cdal::detail::path_utf8(it->path().extension())) == ".dll") add(name, "bsx plugin", it->path());
    }
    // Every module the run named: those that hooked or were refused, hooked outside CDAL, or reported features.
    std::vector<std::string> modules = json_all(session, "file");
    for (const auto& m : json_strings(session, "foreign_hooks")) modules.push_back(m);
    for (const auto& m : json_all(session, "module")) modules.push_back(m);
    wchar_t windows[MAX_PATH];
    const UINT wlen = ::GetWindowsDirectoryW(windows, MAX_PATH);
    for (const auto& m : modules) {
        if (!plain_name(m) || m[0] == '(') continue;  // "(outside any module)", "(unknown module)"
        fs::path p = loaded_module(m);
        // Windows' own DLLs aren't mods (an older cdal.dll named win32u.dll as an outside hook, PF-027).
        if (!p.empty() && wlen && wlen < MAX_PATH &&
            p.native().size() > wlen && (p.native()[wlen] == L'\\' || p.native()[wlen] == L'/') &&
            _wcsnicmp(p.c_str(), windows, wlen) == 0)
            continue;
        for (const fs::path& d : {bin64, bin64 / "scripts", bin64 / "plugins", plugins}) {
            if (!p.empty()) break;
            if (fs::is_regular_file(d / utf8_path(m), ec)) p = d / utf8_path(m);
        }
        add(m, "module", p);
    }
    std::string out = "{\n  \"cdal_binaries\": 1,\n  \"hashed\": ";
    json_str(out, now_text());
    out += ",\n  \"run_started\": ";
    json_str(out, started);
    out += ",\n  \"files\": [";
    for (std::size_t i = 0; i < list.size(); ++i) add_binary_row(out, list[i], started, cdal, i == 0);
    out += list.empty() ? "]\n}\n" : "\n  ]\n}\n";
    return out;
}

// ---------------------------------------------------------------------------
// Pruning
// ---------------------------------------------------------------------------

// <yyyymmdd>-<hhmmss>-<pid>: the only folders the pruning ever deletes.
bool run_folder_name(const std::string& n) {
    if (n.size() < 17 || n.size() > 26 || n[8] != '-' || n[15] != '-') return false;
    for (std::size_t i = 0; i < n.size(); ++i)
        if (i != 8 && i != 15 && (n[i] < '0' || n[i] > '9')) return false;
    return true;
}

bool run_failed(const fs::path& run) {
    const std::string r = read_tail(run / "run.json", 64 * 1024);
    if (!r.empty()) return r.find("\"failed\": true") != std::string::npos;
    const std::string s = read_tail(run / "session.json", 1024 * 1024);
    return json_string(s, "state") != "exited" || !json_strings(s, "notes").empty();
}

void prune(const fs::path& runs) {
    struct Run {
        std::string name;
        unsigned long long time, pid;
        fs::path path;
    };
    std::vector<Run> all;
    std::error_code ec;
    for (fs::directory_iterator it(runs, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string n = cdal::detail::path_utf8(it->path().filename());
        if (!it->is_directory(ec) || !run_folder_name(n)) continue;
        std::string digits = n.substr(0, 8) + n.substr(9, 6);
        all.push_back({n, std::stoull(digits), std::stoull(n.substr(16)), it->path()});
    }
    std::sort(all.begin(), all.end(), [](const Run& a, const Run& b) { return a.time != b.time ? a.time > b.time : a.pid > b.pid; });
    int failed = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
        const bool is_failed = run_failed(all[i].path);
        bool keep = static_cast<int>(i) < kKeepNewest;
        if (is_failed && failed < kKeepFailed) {
            keep = true;
            ++failed;
        }
        if (!keep) fs::remove_all(all[i].path, ec);
    }
}

}  // namespace

CdalKeptRun cdal_session_keep_previous_run(const std::filesystem::path& dir) {
    CdalKeptRun k;
    try {
        std::error_code ec;
        k.session = read_tail(dir / "session.json", 4 * 1024 * 1024);
        k.started = json_string(k.session, "started");
        k.pid = json_number(k.session, "pid");
        std::string digits;
        for (const char c : k.started)
            if (c >= '0' && c <= '9') digits += c;
        if (digits.size() != 14 || k.pid.empty() || k.pid.size() > 10) return {};  // not a session record
        k.name = digits.substr(0, 8) + "-" + digits.substr(8) + "-" + k.pid;
        const fs::path run = dir / "runs" / k.name;
        fs::create_directories(run, ec);
        if (ec) return {};

        // BSX\bsx.log as the run left it, first: BSX starts it again once its own cdal_init returns,
        // and a cdal_init on another thread doesn't wait for this. Left out when it wasn't written
        // during the run (BSX was not loaded then).
        const fs::path bsx_log = dir.parent_path() / "BSX" / "bsx.log";
        const std::string bsx_modified = modified_text(bsx_log);
        k.bsx_state = "absent";
        if (!bsx_modified.empty()) {
            if (bsx_modified < k.started) {
                k.bsx_state = "older than the run";
            } else {
                bool cut = false;
                std::string text = read_tail(bsx_log, kLogPart, &cut);
                if (cut) {
                    const std::size_t nl = text.find('\n');
                    if (nl != std::string::npos) text.erase(0, nl + 1);
                    text = "[... the start of bsx.log was cut by cdal.dll ...]\n" + text;
                }
                k.bsx_state = write_text(run / "bsx.log", text) ? "copied" : "not readable";
            }
        }

        write_text(run / "session.json", k.session);

        // Its own part of hooks.log, from its "session start:" line, also when that line is in hooks.old.log.
        std::string log = read_tail(dir / "hooks.log", kReadMax);
        std::size_t at = start_line(log, k.pid);
        if (at != std::string::npos) {
            log.erase(0, at);
            k.log_from = "hooks.log";
        } else {
            const std::string old = read_tail(dir / "hooks.old.log", kReadMax);
            at = start_line(old, k.pid);
            if (at != std::string::npos) {
                log = old.substr(at) + log;
                k.log_from = "hooks.old.log and hooks.log";
            }
        }
        if (!k.log_from.empty()) write_text(run / "hooks.log", cap(std::move(log), kLogPart, kLogHead));

        // The notes it wrote, copied: the originals stay where players and tools look for them.
        for (const auto& n : json_strings(k.session, "notes")) {
            if (!plain_name(n)) continue;
            ec.clear();
            if (fs::copy_file(dir / utf8_path(n), run / utf8_path(n), fs::copy_options::overwrite_existing, ec) && !ec)
                k.copied.push_back(n);
            else
                k.missing.push_back(n);
        }
        k.folder = run;
        return k;
    } catch (...) {
        return {};  // never let the history stop a mod's cdal_init
    }
}

std::string cdal_session_finish_kept_run(const std::filesystem::path& dir, const CdalKeptRun& k) {
    if (k.folder.empty()) return {};
    try {
        // How it ended. A run still "running" at the next start was killed or closed without a clean
        // exit; any note (crash, hang, exit, or a kind added later) means something went wrong.
        const std::string state = json_string(k.session, "state");
        const bool any_note = !json_strings(k.session, "notes").empty();
        const char* ended = state == "exited"    ? (any_note ? "exited, with notes" : "exited")
                            : state == "running" ? "unclean exit (still running at the next start)"
                            : state == "crashed" ? "crashed"
                            : state == "hung"    ? "hung"
                                                 : "unknown";
        const bool failed = state != "exited" || any_note;

        write_text(k.folder / "binaries.json", binaries_json(dir, k.session, k.started));

        std::string rj = "{\n  \"cdal_run\": 1,\n  \"folder\": ";
        json_str(rj, k.name);
        rj += ",\n  \"started\": ";
        json_str(rj, k.started);
        rj += ",\n  \"pid\": " + k.pid + ",\n  \"state\": ";
        json_str(rj, state);
        rj += ",\n  \"ended\": ";
        json_str(rj, ended);
        rj += std::string(",\n  \"failed\": ") + (failed ? "true" : "false") + ",\n  \"kept\": ";
        json_str(rj, now_text());
        rj += ",\n  \"hooks_log\": ";
        json_str(rj, k.log_from);
        rj += ",\n  \"bsx_log\": ";
        json_str(rj, k.bsx_state);
        rj += ",\n  \"notes\": [";
        for (std::size_t i = 0; i < k.copied.size(); ++i) {
            if (i) rj += ", ";
            json_str(rj, k.copied[i]);
        }
        rj += "],\n  \"notes_missing\": [";
        for (std::size_t i = 0; i < k.missing.size(); ++i) {
            if (i) rj += ", ";
            json_str(rj, k.missing[i]);
        }
        rj += "]\n}\n";
        write_text(k.folder / "run.json", rj);  // last: a run with run.json is complete

        prune(dir / "runs");
        return "run history: the last session (" + std::string(ended) + ") is kept in runs\\" + k.name;
    } catch (...) {
        return {};
    }
}

std::string cdal_runs_self_sha12() {
    try {
        const fs::path p = self_path();
        if (p.empty()) return {};
        std::error_code ec;
        const auto size = fs::file_size(p, ec);
        if (ec) return {};
        std::string sha, version;
        if (!hash_file(p, size, sha, version) || sha.size() < 12) return {};
        return sha.substr(0, 12);
    } catch (...) {
        return {};
    }
}

std::string cdal_runs_bsx_tag(const std::filesystem::path& cdal_dir) {
    try {
        if (cdal_dir.empty()) return "none";
        const fs::path bin64 = cdal_dir.parent_path();
        std::error_code ec;
        std::vector<fs::path> found;
        for (fs::directory_iterator it(bin64, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string l = lower(cdal::detail::path_utf8(it->path().filename()));
            if (l.rfind("bsx", 0) == 0 && l.size() > 4 && l.compare(l.size() - 4, 4, ".asi") == 0 &&
                it->is_regular_file(ec))
                found.push_back(it->path());
        }
        if (found.empty()) return "none";
        std::sort(found.begin(), found.end());
        const fs::path& bsx = found.front();
        const auto size = fs::file_size(bsx, ec);
        if (ec) return "none";
        std::string sha, version;
        if (!hash_file(bsx, size, sha, version) || sha.size() < 12) return "none";
        const std::string s12 = sha.substr(0, 12);
        return version.empty() ? s12 : (version + "/" + s12);
    } catch (...) {
        return "none";
    }
}
#else
CdalKeptRun cdal_session_keep_previous_run(const std::filesystem::path&) { return {}; }
std::string cdal_session_finish_kept_run(const std::filesystem::path&, const CdalKeptRun&) { return {}; }
#endif
