// CDAL.ClashLab.asi: shows what happens when two mods hook the same game function, with and without
// CDAL's hook manager. It hooks Inventory::GetHolder (id 45), counts the calls that reach its detour and
// writes the count to CDAL\clashlab\<name>.log every 10 seconds. It doesn't change what the game does.
//
// Copy it under two names (ClashA.asi, ClashB.asi) with a settings file of the same name next to each
// (ClashA.ini, ClashB.ini), one line per setting:
//   mode=cdal     find the function through CDAL and hook it through cdal.dll's hook manager
//   mode=raw      find it with its own byte pattern in the running game and hook it with its own SafetyHook,
//                 the way most mods do today (no CDAL at all)
//   delay=20      seconds to wait before hooking (default 20)
// Both copies hooking: if both detours keep counting in the world, both mods work. A raw copy whose pattern
// no longer matches, because the other copy already hooked the function, says so and counts nothing.
// docs/maintainers/MAINTAINING.md ("Testing the hook manager against mods' own hooks") has the runs.
//
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include <cdal/cdal.hpp>  // built with CDAL_SHARED
#include <cdal/hooks.hpp>
#include <cdal/ids.hpp>

#include <safetyhook.hpp>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {

using GetHolder = void* (*)(void* container);

// Inventory::GetHolder's start on 2.03.02, as a mod would write it (one of CDAL's signatures for id 45).
constexpr const char* kPattern = "40 53 48 83 EC 20 48 8B 41 ?? 48 8B D9 48 8B 48";

std::filesystem::path g_log_path;
std::wstring g_name;
std::mutex g_log_mutex;
std::atomic<std::uint64_t> g_calls{0};

cdal::hooks::FunctionHook<GetHolder> g_cdal_hook;
safetyhook::InlineHook g_raw_hook;

void log_line(const std::string& msg) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (FILE* f = _wfopen(g_log_path.c_str(), L"ab")) {
        SYSTEMTIME t;
        ::GetLocalTime(&t);
        std::fprintf(f, "%02u:%02u:%02u  %s\r\n", t.wHour, t.wMinute, t.wSecond, msg.c_str());
        std::fclose(f);
    }
}

std::string hex(std::uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof b, "0x%llX", static_cast<unsigned long long>(v));
    return b;
}

std::string bytes_at(const std::uint8_t* p, std::size_t n) {
    std::string s;
    char b[4];
    for (std::size_t i = 0; i < n; ++i) {
        std::snprintf(b, sizeof b, i ? " %02X" : "%02X", p[i]);
        s += b;
    }
    return s;
}

void* on_cdal(void* container) {
    g_calls.fetch_add(1, std::memory_order_relaxed);
    return g_cdal_hook.original()(container);
}

void* on_raw(void* container) {
    g_calls.fetch_add(1, std::memory_order_relaxed);
    return g_raw_hook.call<void*>(container);
}

// The plain search a mod does: every executable section of the running exe, first match wins.
std::optional<std::uintptr_t> find_in_game(const std::vector<int>& pat) {
    const auto base = reinterpret_cast<const std::uint8_t*>(::GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const std::uint8_t* p = base + sec->VirtualAddress;
        const std::size_t size = sec->Misc.VirtualSize;
        for (std::size_t at = 0; at + pat.size() <= size; ++at) {
            std::size_t k = 0;
            while (k < pat.size() && (pat[k] < 0 || p[at + k] == pat[k])) ++k;
            if (k == pat.size()) return reinterpret_cast<std::uintptr_t>(p + at);
        }
    }
    return std::nullopt;
}

std::vector<int> parse_pattern(const char* text) {
    std::vector<int> out;
    std::istringstream in(text);
    for (std::string t; in >> t;) out.push_back(t[0] == '?' ? -1 : std::stoi(t, nullptr, 16));
    return out;
}

DWORD WINAPI run(LPVOID) {
    std::error_code ec;
    std::filesystem::create_directories(g_log_path.parent_path(), ec);
    std::string mode = "cdal";
    int delay = 20;
    wchar_t self[MAX_PATH * 4];
    HMODULE me = nullptr;
    ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                         reinterpret_cast<LPCWSTR>(&run), &me);
    const DWORD n = ::GetModuleFileNameW(me, self, static_cast<DWORD>(std::size(self)));
    std::ifstream settings(std::filesystem::path(std::wstring(self, n)).replace_extension(L".ini"));
    for (std::string line; std::getline(settings, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("mode=", 0) == 0) mode = line.substr(5);
        if (line.rfind("delay=", 0) == 0) delay = std::atoi(line.c_str() + 6);
    }
    const std::string name(g_name.begin(), g_name.end());
    log_line(name + ": mode " + mode + ", hooking Inventory::GetHolder in " + std::to_string(delay) + " s");
    ::Sleep(static_cast<DWORD>(delay < 0 ? 0 : delay) * 1000);  // let the game unpack; never hook in DllMain

    const auto exe = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    bool hooked = false;
    if (mode == "raw") {
        const auto at = find_in_game(parse_pattern(kPattern));
        if (!at) {
            log_line(name + ": pattern not found in the running game (another mod may have hooked it): feature off");
        } else {
            log_line(name + ": found at exe+" + hex(*at - exe) + ", bytes there: " +
                     bytes_at(reinterpret_cast<const std::uint8_t*>(*at), 16));
            g_raw_hook = safetyhook::create_inline(reinterpret_cast<void*>(*at), reinterpret_cast<void*>(&on_raw));
            hooked = static_cast<bool>(g_raw_hook);
            log_line(name + (hooked ? ": hooked with its own SafetyHook" : ": its own hook failed: feature off"));
        }
    } else {
        if (!cdal::init()) {
            log_line(name + ": cdal.dll: " + cdal::last_error() + ": feature off");
        } else if (std::string missing; !cdal::require({cdal::ids::Inventory::GetHolder}, &missing)) {
            log_line(name + ": CDAL can't find it on build " + cdal::build() + ": " + missing + ": feature off");
        } else {
            const auto at = cdal::address(cdal::ids::Inventory::GetHolder);
            log_line(name + ": CDAL says exe+" + hex(at - exe) + ", bytes there now: " +
                     bytes_at(reinterpret_cast<const std::uint8_t*>(at), 16));
            std::string err;
            hooked = g_cdal_hook.install(cdal::ids::Inventory::GetHolder, &on_cdal, {name, 0}, &err);
            log_line(name + (hooked ? ": hooked through CDAL's hook manager" : ": CDAL hook failed: " + err + ": feature off"));
        }
    }
    if (!hooked) return 0;
    for (std::uint64_t last = 0;;) {
        ::Sleep(10000);
        const auto now = g_calls.load(std::memory_order_relaxed);
        log_line(name + ": " + std::to_string(now) + " calls (+" + std::to_string(now - last) + ")");
        last = now;
    }
}

}  // namespace

// Ultimate ASI Loader also injects every ASI into helper processes such as crashpad_handler.exe.
bool in_game_process() {
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = ::GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    const std::wstring name = std::filesystem::path(std::wstring(buf, n)).filename().wstring();
    return ::CompareStringOrdinal(name.c_str(), -1, L"CrimsonDesert.exe", -1, TRUE) == CSTR_EQUAL;
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        ::DisableThreadLibraryCalls(module);
        if (!in_game_process()) return TRUE;
        wchar_t self[MAX_PATH * 4], exe[MAX_PATH * 4];
        const DWORD ns = ::GetModuleFileNameW(module, self, static_cast<DWORD>(std::size(self)));
        const DWORD ne = ::GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
        g_name = std::filesystem::path(std::wstring(self, ns)).stem().wstring();
        const auto dir = std::filesystem::path(std::wstring(exe, ne)).parent_path() / L"CDAL" / L"clashlab";
        g_log_path = dir / (g_name + L".log");
        if (HANDLE t = ::CreateThread(nullptr, 0, run, nullptr, 0, nullptr)) ::CloseHandle(t);
    }
    return TRUE;
}
