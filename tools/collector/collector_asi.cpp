// CDAL.Collector.asi: records every place in the game's code that a mod changes, and which mod did it.
// It is the in-game half of `cdal request` (docs/guides/REQUEST_IDS.md): a mod author runs the game once with
// their mod and this ASI, and `tools/request-ids.ps1` turns what it found into a request for CDAL IDs.
//
// How: CrimsonDesert.exe on disk holds the same code as the clean game in memory (checked on 2.03.02:
// only the protector's own .xtls/.shared pages differ). Every 10 seconds the collector compares the
// game's code in memory with the exe file. Where they differ, it decodes the jump a hook library wrote
// (jmp/call rel32, jmp [rip], mov rax/r11 + jmp, MinHook's hot patch) and follows it through any
// trampoline to the module that owns the code it ends in. Hooks placed through cdal.dll name their
// owner from cdal.dll's own list. It also compares the data sections, where vtables and tables of
// callbacks live: a slot that held a pointer to the game's code on disk and now points into a mod is a
// vtable hook (the mod swapped the pointer instead of patching code), recorded with the function the
// slot held. It only reads; it never changes the game or any mod.
//
// Output, in CDAL\collect\ next to the exe:
//   hooks-<date>-<time>.json   one per game start; rewritten whenever something changes
//   collect.log                one line per scan that found something new
// They hold addresses (RVAs), at most 24 bytes of the game's code around each changed place, and the
// file names and versions of the DLLs loaded in the game. No paths, saves or other files.
//
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS  // _wfopen
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>

#include <cdal/hooks.h>  // cdal_hook_info; cdal.dll itself is optional and found at run time

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <map>
#include <string>
#include <vector>

namespace {

constexpr const char* kVersion = "0.2.0";
constexpr DWORD kFirstScanMs = 3000;   // the first scan marks what the game itself changed early
constexpr DWORD kIntervalMs = 10000;
constexpr std::size_t kMaxSites = 20000;
constexpr std::size_t kContext = 24;   // bytes of clean code kept per site

HMODULE g_self = nullptr;
std::wstring g_dir;     // ...\bin64\CDAL\collect
std::wstring g_json;    // hooks-<stamp>.json
std::uint8_t* g_base = nullptr;
std::uint32_t g_timestamp = 0, g_size = 0;
std::uint64_t g_file_base = 0;  // ImageBase in the exe file: its pointers are relative to it
ULONGLONG g_start = 0;
std::wstring g_windir;

struct Section {
    char name[9] = {};
    std::uint32_t rva = 0, size = 0;  // compared range: min(VirtualSize, SizeOfRawData)
    const std::uint8_t* file = nullptr;
};
std::vector<Section> g_sections;       // code
std::vector<Section> g_data_sections;  // everything else with bytes in the file: vtables, tables of callbacks

struct SiteInfo {
    std::string section;
    std::uint32_t run_start = 0, run_end = 0;
    std::string clean, now, jump, owner, owner_offset;
    std::vector<std::string> via, cdal_owners;
    double first_seen = 0, last_seen = 0;
    bool early = false, present = true;
    bool slot = false;           // a pointer in a data section swapped, not code changed
    std::uint32_t target = 0;    // slot: the game function the pointer held on disk
};
std::map<std::uint32_t, SiteInfo> g_sites;  // by jump address, or the start of the changed bytes
bool g_truncated = false;
unsigned g_scans = 0;

bool in_game_process() {
    wchar_t path[MAX_PATH * 4];
    const DWORD n = ::GetModuleFileNameW(nullptr, path, MAX_PATH * 4);
    const wchar_t* name = path + n;
    while (name > path && name[-1] != L'\\' && name[-1] != L'/') --name;
    return ::CompareStringOrdinal(name, -1, L"CrimsonDesert.exe", -1, TRUE) == CSTR_EQUAL;
}

double now_s() { return static_cast<double>(::GetTickCount64() - g_start) / 1000.0; }

std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(n), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::string hex(std::uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof b, "0x%llX", static_cast<unsigned long long>(v));
    return b;
}

std::string bytes_text(const std::uint8_t* p, std::size_t n) {
    std::string s;
    char b[4];
    for (std::size_t i = 0; i < n; ++i) {
        std::snprintf(b, sizeof b, i ? " %02X" : "%02X", p[i]);
        s += b;
    }
    return s;
}

std::string json_str(const std::string& s) {
    std::string o = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += c;
        else if (static_cast<unsigned char>(c) < 0x20) o += ' ';
        else o += c;
    }
    return o + "\"";
}

void log_line(const std::string& msg) {
    if (FILE* f = _wfopen((g_dir + L"\\collect.log").c_str(), L"ab")) {
        SYSTEMTIME t;
        ::GetLocalTime(&t);
        std::fprintf(f, "%04u-%02u-%02u %02u:%02u:%02u  %s\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                     t.wSecond, msg.c_str());
        std::fclose(f);
    }
}

bool readable(const void* p, std::size_t n) {
    auto a = reinterpret_cast<std::uintptr_t>(p);
    const std::uintptr_t end = a + n;
    while (a < end) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!::VirtualQuery(reinterpret_cast<const void*>(a), &mbi, sizeof mbi) || mbi.State != MEM_COMMIT) return false;
        const DWORD prot = mbi.Protect & 0xFF;
        if ((mbi.Protect & PAGE_GUARD) || prot == PAGE_NOACCESS || prot == PAGE_EXECUTE) return false;
        a = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    }
    return true;
}

template <class T>
T load(const std::uint8_t* p) {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

// --- Modules ----------------------------------------------------------------------------------------

struct Module {
    std::uintptr_t base = 0;
    std::size_t size = 0;
    std::wstring name, path;
    bool system = false, game = false;
};

std::vector<Module> list_modules() {
    std::vector<Module> out;
    HANDLE snap = ::CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, ::GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return out;
    MODULEENTRY32W me{};
    me.dwSize = sizeof me;
    for (BOOL ok = ::Module32FirstW(snap, &me); ok; ok = ::Module32NextW(snap, &me)) {
        Module m;
        m.base = reinterpret_cast<std::uintptr_t>(me.modBaseAddr);
        m.size = me.modBaseSize;
        m.name = me.szModule;
        m.path = me.szExePath;
        m.game = me.modBaseAddr == g_base;
        m.system = !g_windir.empty() && _wcsnicmp(m.path.c_str(), g_windir.c_str(), g_windir.size()) == 0;
        if (me.hModule != g_self) out.push_back(m);
    }
    ::CloseHandle(snap);
    return out;
}

const Module* module_of(const std::vector<Module>& mods, std::uintptr_t a) {
    for (const auto& m : mods)
        if (a >= m.base && a < m.base + m.size) return &m;
    return nullptr;
}

std::string file_version(const std::wstring& path) {
    DWORD ignored = 0;
    const DWORD n = ::GetFileVersionInfoSizeW(path.c_str(), &ignored);
    if (!n) return {};
    std::vector<std::uint8_t> buf(n);
    if (!::GetFileVersionInfoW(path.c_str(), 0, n, buf.data())) return {};
    VS_FIXEDFILEINFO* fi = nullptr;
    UINT len = 0;
    if (!::VerQueryValueW(buf.data(), L"\\", reinterpret_cast<void**>(&fi), &len) || !fi) return {};
    char b[48];
    std::snprintf(b, sizeof b, "%u.%u.%u.%u", HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS),
                  HIWORD(fi->dwFileVersionLS), LOWORD(fi->dwFileVersionLS));
    return b;
}

// --- Jumps ------------------------------------------------------------------------------------------

struct Jump {
    int len = 0;
    const char* kind = nullptr;
    std::uintptr_t target = 0;
};

// The jump or call at p, if it is one of the forms hook libraries write.
Jump decode(const std::uint8_t* p) {
    if (!readable(p, 14)) return {};
    const auto at = reinterpret_cast<std::uintptr_t>(p);
    if (p[0] == 0xE9 || p[0] == 0xE8)
        return {5, p[0] == 0xE9 ? "jmp rel32" : "call rel32", at + 5 + static_cast<std::intptr_t>(load<std::int32_t>(p + 1))};
    if (p[0] == 0xFF && (p[1] == 0x25 || p[1] == 0x15)) {
        const auto slot = at + 6 + static_cast<std::intptr_t>(load<std::int32_t>(p + 2));
        if (!readable(reinterpret_cast<const void*>(slot), 8)) return {};
        return {6, p[1] == 0x25 ? "jmp [rip]" : "call [rip]", load<std::uintptr_t>(reinterpret_cast<const std::uint8_t*>(slot))};
    }
    if (p[0] == 0x48 && p[1] == 0xB8 && p[10] == 0xFF && p[11] == 0xE0)
        return {12, "mov rax; jmp rax", load<std::uintptr_t>(p + 2)};
    if (p[0] == 0x49 && p[1] == 0xBB && p[10] == 0x41 && p[11] == 0xFF && p[12] == 0xE3)
        return {13, "mov r11; jmp r11", load<std::uintptr_t>(p + 2)};
    if (p[0] == 0x68 && p[5] == 0xC7 && p[6] == 0x44 && p[7] == 0x24 && p[8] == 0x04 && p[13] == 0xC3)
        return {14, "push; ret", static_cast<std::uintptr_t>(load<std::uint32_t>(p + 1)) |
                                     static_cast<std::uintptr_t>(load<std::uint32_t>(p + 9)) << 32};
    return {};
}

// Follows a hook's jump through trampolines in memory that belongs to no module, to the module it ends in.
void attribute(const std::vector<Module>& mods, std::uintptr_t target, SiteInfo& s) {
    for (int hop = 0; hop < 8 && target; ++hop) {
        if (const Module* m = module_of(mods, target)) {
            s.owner = m->game ? "CrimsonDesert.exe" : narrow(m->name);
            s.owner_offset = hex(target - m->base);
            return;
        }
        s.via.push_back(hex(target));
        const Jump j = decode(reinterpret_cast<const std::uint8_t*>(target));
        if (j.len) {
            target = j.target;
            continue;
        }
        // A mid-hook stub saves registers and calls through a pointer stored next to its code: take the
        // first pointer into a mod's code in the stub.
        const auto* p = reinterpret_cast<const std::uint8_t*>(target);
        for (std::size_t off = 0; off + 8 <= 512 && readable(p + off, 8); ++off) {
            const auto v = load<std::uintptr_t>(p + off);
            const Module* m = module_of(mods, v);
            if (m && !m->game && !m->system) {
                s.owner = narrow(m->name);
                s.owner_offset = hex(v - m->base);
                s.via.push_back("stub");
                return;
            }
        }
        return;
    }
}

// Owners of hooks placed through cdal.dll at this address, from cdal.dll's own list.
std::vector<std::string> cdal_owners(std::uintptr_t target) {
    std::vector<std::string> out;
    HMODULE dll = ::GetModuleHandleW(L"cdal.dll");
    if (!dll) return out;
    using CountFn = std::uint32_t (*)();
    using AtFn = cdal_result (*)(std::uint32_t, cdal_hook_info*);
    const auto count = reinterpret_cast<CountFn>(reinterpret_cast<void*>(::GetProcAddress(dll, "cdal_hook_count")));
    const auto at = reinterpret_cast<AtFn>(reinterpret_cast<void*>(::GetProcAddress(dll, "cdal_hook_at")));
    if (!count || !at) return out;
    const std::uint32_t n = count();
    for (std::uint32_t i = 0; i < n; ++i) {
        cdal_hook_info h{};
        h.struct_size = sizeof h;
        if (at(i, &h) != CDAL_OK || h.target != target || !h.owner) continue;
        if (std::find(out.begin(), out.end(), h.owner) == out.end()) out.emplace_back(h.owner);
    }
    return out;
}

// --- Comparing memory with the exe file ---------------------------------------------------------------

bool map_exe() {
    wchar_t path[MAX_PATH * 4];
    const DWORD n = ::GetModuleFileNameW(nullptr, path, MAX_PATH * 4);
    if (!n) return false;
    HANDLE f = ::CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        log_line("cannot open the exe file: error " + std::to_string(::GetLastError()));
        return false;
    }
    LARGE_INTEGER fsize{};
    ::GetFileSizeEx(f, &fsize);
    HANDLE m = ::CreateFileMappingW(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
    ::CloseHandle(f);
    if (!m) return false;
    const auto* file = static_cast<const std::uint8_t*>(::MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0));
    ::CloseHandle(m);
    if (!file) return false;
    const auto total = static_cast<std::uint64_t>(fsize.QuadPart);

    const std::uint8_t* mem = g_base;
    const auto lf_mem = load<std::uint32_t>(mem + 0x3C), lf_file = load<std::uint32_t>(file + 0x3C);
    g_timestamp = load<std::uint32_t>(mem + lf_mem + 8);
    g_size = load<std::uint32_t>(mem + lf_mem + 24 + 56);
    if (load<std::uint32_t>(file + lf_file + 8) != g_timestamp || load<std::uint32_t>(file + lf_file + 24 + 56) != g_size) {
        log_line("the exe file on disk is not the one running (game updated?); nothing to compare");
        return false;
    }
    g_file_base = load<std::uint64_t>(file + lf_file + 24 + 24);  // PE32+ ImageBase
    const auto nsec = load<std::uint16_t>(file + lf_file + 6);
    const auto opt_size = load<std::uint16_t>(file + lf_file + 20);
    const std::uint8_t* sh = file + lf_file + 24 + opt_size;
    for (std::uint16_t i = 0; i < nsec; ++i, sh += 40) {
        const auto ch = load<std::uint32_t>(sh + 36);
        const bool code = (ch & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_CNT_CODE)) != 0;
        Section s;
        std::memcpy(s.name, sh, 8);
        const auto vsize = load<std::uint32_t>(sh + 8), raw_size = load<std::uint32_t>(sh + 16),
                   raw_ptr = load<std::uint32_t>(sh + 20);
        s.rva = load<std::uint32_t>(sh + 12);
        s.size = std::min(vsize ? vsize : raw_size, raw_size);
        if (static_cast<std::uint64_t>(raw_ptr) + s.size > total || s.rva + static_cast<std::uint64_t>(s.size) > g_size)
            continue;
        s.file = file + raw_ptr;
        (code ? g_sections : g_data_sections).push_back(s);
    }
    return !g_sections.empty();
}

void record(const Section& sec, std::uint32_t s, std::uint32_t e, const std::vector<Module>& mods, bool first,
            std::size_t& added) {
    const std::uint8_t* mem = g_base + sec.rva;
    // The jump a hook wrote covers the first changed byte; it may start a few bytes before it.
    Jump j;
    std::uint32_t at = s;
    for (std::uint32_t back = 0; back <= 13 && back <= s; ++back) {
        const std::uint32_t p = s - back;
        const Jump d = decode(mem + p);
        if (d.len && p + d.len > s && std::memcmp(mem + p, sec.file + p, static_cast<std::size_t>(d.len)) != 0) {
            j = d, at = p;
            break;
        }
    }
    // MinHook's hot patch: a short jump at the function start to a jmp rel32 in the padding before it.
    if (!j.len && s >= 5 && mem[s] == 0xEB && mem[s + 1] == 0xF9) {
        const Jump d = decode(mem + s - 5);
        if (d.len == 5) j = d, j.kind = "hot patch", at = s;
    }
    const std::uint32_t rva = sec.rva + at;
    auto it = g_sites.find(rva);
    const double t = now_s();
    if (it != g_sites.end()) {
        it->second.last_seen = t;
        it->second.present = true;
        return;
    }
    if (g_sites.size() >= kMaxSites) {
        g_truncated = true;
        return;
    }
    SiteInfo si;
    si.section = sec.name;
    si.run_start = sec.rva + s;
    si.run_end = sec.rva + e;
    const std::uint32_t n = std::min<std::uint32_t>(static_cast<std::uint32_t>(kContext), sec.size - at);
    si.clean = bytes_text(sec.file + at, n);
    si.now = bytes_text(mem + at, std::min<std::uint32_t>(n, std::max<std::uint32_t>(e - at, j.len)));
    si.first_seen = si.last_seen = t;
    si.early = first;
    if (j.len) {
        si.jump = j.kind;
        attribute(mods, j.target, si);
        if (si.owner == "cdal.dll") si.cdal_owners = cdal_owners(reinterpret_cast<std::uintptr_t>(g_base) + rva);
    }
    g_sites.emplace(rva, std::move(si));
    ++added;
}

bool in_game_code(std::uint64_t rva) {
    for (const auto& c : g_sections)
        if (rva >= c.rva && rva < static_cast<std::uint64_t>(c.rva) + c.size) return true;
    return false;
}

// Pointers in the data sections that a mod swapped: on disk the slot points to the game's code (a
// virtual function, a callback), in memory into a mod's module, directly or through a trampoline. The
// loader relocates the file's pointers, so a slot that only moved with the image is no change.
void scan_slots(const std::vector<Module>& mods, bool first, std::size_t& added) {
    const auto delta = reinterpret_cast<std::uint64_t>(g_base) - g_file_base;
    const auto image_end = reinterpret_cast<std::uintptr_t>(g_base) + g_size;
    for (const auto& sec : g_data_sections) {
        const std::uint8_t* mem = g_base + sec.rva;
        for (std::uint32_t page = 0; page < sec.size; page += 0x1000) {
            const std::uint32_t len = std::min<std::uint32_t>(0x1000, sec.size - page);
            if (!readable(mem + page, len) || std::memcmp(mem + page, sec.file + page, len) == 0) continue;
            // Slots are 8-byte aligned in the image.
            for (std::uint32_t i = page + (8 - (sec.rva + page) % 8) % 8; i + 8 <= page + len; i += 8) {
                const auto now = load<std::uint64_t>(mem + i);
                const auto disk = load<std::uint64_t>(sec.file + i);
                if (now == disk + delta || now == disk || disk < g_file_base) continue;
                const std::uint64_t old_rva = disk - g_file_base;
                if (old_rva >= g_size || !in_game_code(old_rva)) continue;  // not a pointer to the game's code
                if (now >= reinterpret_cast<std::uintptr_t>(g_base) && now < image_end) continue;  // still the game's
                const std::uint32_t rva = sec.rva + i;
                if (auto it = g_sites.find(rva); it != g_sites.end()) {
                    it->second.last_seen = now_s();
                    it->second.present = true;
                    continue;
                }
                SiteInfo si;
                attribute(mods, static_cast<std::uintptr_t>(now), si);
                if (si.owner.empty() || si.owner == "CrimsonDesert.exe") continue;  // not into a mod
                const Module* m = module_of(mods, static_cast<std::uintptr_t>(now));
                if (m && m->system && si.via.empty()) continue;  // Windows' own code, not a mod
                if (g_sites.size() >= kMaxSites) {
                    g_truncated = true;
                    return;
                }
                si.slot = true;
                si.target = static_cast<std::uint32_t>(old_rva);
                si.section = sec.name;
                si.run_start = rva;
                si.run_end = rva + 8;
                si.clean = bytes_text(sec.file + i, 8);
                si.now = bytes_text(mem + i, 8);
                si.jump = "vtable slot";
                si.first_seen = si.last_seen = now_s();
                si.early = first;
                if (si.owner == "cdal.dll") si.cdal_owners = cdal_owners(reinterpret_cast<std::uintptr_t>(g_base) + old_rva);
                g_sites.emplace(rva, std::move(si));
                ++added;
            }
        }
    }
}

std::size_t scan(bool first) {
    const auto mods = list_modules();
    for (auto& [rva, s] : g_sites) s.present = false;
    std::size_t added = 0;
    for (const auto& sec : g_sections) {
        const std::uint8_t* mem = g_base + sec.rva;
        for (std::uint32_t page = 0; page < sec.size; page += 0x1000) {
            const std::uint32_t len = std::min<std::uint32_t>(0x1000, sec.size - page);
            if (!readable(mem + page, len) || std::memcmp(mem + page, sec.file + page, len) == 0) continue;
            std::uint32_t i = page;
            const std::uint32_t end = page + len;
            while (i < end) {
                if (mem[i] == sec.file[i]) {
                    ++i;
                    continue;
                }
                // A run of changed bytes; gaps of up to 4 equal bytes belong to the same change.
                std::uint32_t e = i + 1, same = 0;
                for (std::uint32_t k = i + 1; k < end && same <= 4; ++k) {
                    if (mem[k] != sec.file[k]) e = k + 1, same = 0;
                    else ++same;
                }
                record(sec, i, e, mods, first, added);
                i = std::max(e, i + 1);
            }
        }
    }
    scan_slots(mods, first, added);
    return added;
}

void write_json() {
    const auto mods = list_modules();
    std::string o = "{\n";
    o += "\"cdal_collect\": 1,\n\"collector\": \"" + std::string(kVersion) + "\",\n";
    char ts[16];
    std::snprintf(ts, sizeof ts, "0x%08X", g_timestamp);
    o += "\"pe_timestamp\": \"" + std::string(ts) + "\",\n";
    o += "\"size_of_image\": \"" + hex(g_size) + "\",\n";
    char secs[32];
    std::snprintf(secs, sizeof secs, "%.0f", now_s());
    o += "\"seconds\": " + std::string(secs) + ",\n\"scans\": " + std::to_string(g_scans) + ",\n";
    o += std::string("\"truncated\": ") + (g_truncated ? "true" : "false") + ",\n";
    o += "\"modules\": [";
    bool comma = false;
    for (const auto& m : mods) {
        if (m.system || m.game) continue;
        o += comma ? ",\n  " : "\n  ";
        comma = true;
        o += "{\"name\": " + json_str(narrow(m.name)) + ", \"version\": " + json_str(file_version(m.path)) +
             ", \"size\": \"" + hex(m.size) + "\"}";
    }
    o += "\n],\n\"sites\": [";
    comma = false;
    for (const auto& [rva, s] : g_sites) {
        o += comma ? ",\n  " : "\n  ";
        comma = true;
        char t[64];
        std::snprintf(t, sizeof t, "\"first_seen\": %.1f, \"last_seen\": %.1f", s.first_seen, s.last_seen);
        o += "{\"rva\": \"" + hex(s.run_start) + "\", \"jump_at\": \"" + hex(rva) + "\", \"section\": " +
             json_str(s.section) + ", \"length\": " + std::to_string(s.run_end - s.run_start) +
             ", \"clean\": " + json_str(s.clean) + ", \"now\": " + json_str(s.now) +
             ", \"jump\": " + (s.jump.empty() ? "null" : json_str(s.jump)) +
             ", \"owner\": " + (s.owner.empty() ? "null" : json_str(s.owner)) +
             ", \"owner_offset\": " + (s.owner_offset.empty() ? "null" : json_str(s.owner_offset)) +
             (s.slot ? ", \"slot\": true, \"target\": \"" + hex(s.target) + "\"" : "") + ", \"via\": [";
        for (std::size_t i = 0; i < s.via.size(); ++i) o += (i ? ", " : "") + json_str(s.via[i]);
        o += "], \"cdal_owners\": [";
        for (std::size_t i = 0; i < s.cdal_owners.size(); ++i) o += (i ? ", " : "") + json_str(s.cdal_owners[i]);
        o += std::string("], \"early\": ") + (s.early ? "true" : "false") + ", \"present\": " +
             (s.present ? "true" : "false") + ", " + t + "}";
    }
    o += "\n]\n}\n";
    const std::wstring tmp = g_json + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    const bool ok = std::fwrite(o.data(), 1, o.size(), f) == o.size();
    std::fclose(f);
    if (ok) ::MoveFileExW(tmp.c_str(), g_json.c_str(), MOVEFILE_REPLACE_EXISTING);
}

DWORD WINAPI run(LPVOID) {
    g_start = ::GetTickCount64();
    ::Sleep(kFirstScanMs);
    if (!map_exe()) {
        log_line("collector stopped: cannot compare the game's code with the exe file");
        return 0;
    }
    std::string names;
    for (const auto& s : g_sections) names += std::string(names.empty() ? "" : ", ") + s.name;
    std::string data;
    for (const auto& s : g_data_sections) data += std::string(data.empty() ? "" : ", ") + s.name;
    log_line(std::string("CDAL.Collector ") + kVersion + " watching " + names + " and the pointers in " +
             (data.empty() ? "no data section" : data) + "; writing " + narrow(g_json));
    for (unsigned quiet = 0;; ++g_scans) {
        const std::size_t added = scan(g_scans == 0);
        if (added) {
            std::size_t owned = 0;
            for (const auto& [rva, s] : g_sites) owned += !s.owner.empty() && s.owner != "CrimsonDesert.exe";
            log_line("scan " + std::to_string(g_scans + 1) + ": " + std::to_string(added) + " new changes, " +
                     std::to_string(g_sites.size()) + " in all, " + std::to_string(owned) + " lead into a mod");
        }
        if (added || g_scans == 0 || ++quiet % 6 == 0) write_json();
        ::Sleep(kIntervalMs);
    }
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH || !in_game_process()) return TRUE;
    g_self = self;
    ::DisableThreadLibraryCalls(self);
    g_base = reinterpret_cast<std::uint8_t*>(::GetModuleHandleW(nullptr));
    wchar_t path[MAX_PATH * 4];
    const DWORD n = ::GetModuleFileNameW(nullptr, path, MAX_PATH * 4);
    std::wstring dir(path, n);
    dir.erase(dir.find_last_of(L"\\/"));
    g_dir = dir + L"\\CDAL";
    ::CreateDirectoryW(g_dir.c_str(), nullptr);
    g_dir += L"\\collect";
    ::CreateDirectoryW(g_dir.c_str(), nullptr);
    wchar_t win[MAX_PATH];
    if (const UINT w = ::GetSystemWindowsDirectoryW(win, MAX_PATH)) g_windir.assign(win, w);
    SYSTEMTIME t;
    ::GetLocalTime(&t);
    wchar_t name[64];
    std::swprintf(name, 64, L"\\hooks-%04u%02u%02u-%02u%02u%02u.json", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                  t.wSecond);
    g_json = g_dir + name;
    if (HANDLE h = ::CreateThread(nullptr, 0, run, nullptr, 0, nullptr)) ::CloseHandle(h);
    return TRUE;
}
