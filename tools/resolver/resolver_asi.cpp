// CDAL.Resolver.asi: drop next to the game exe (Ultimate ASI Loader loads it).
// After the game has started, it resolves every CDAL id in the live process and
// writes CDAL\reports\report-<timestamp>-<size>.json, which `cdal import-report`
// turns into a database for this build. The report holds only RVAs and offsets,
// never game code, so it is safe to share.
//
// CDAL\CDAL.Resolver.ini (optional):
//   [Resolver]
//   Delay=30   ; seconds to wait before resolving (let the game finish unpacking)
//   Dump=0     ; 1: also write a memory image of the exe for analysis (large)
//   Always=0   ; 1: also report on builds the database already has (default: log one line and stop)
//
// So it can stay installed: it does nothing until a game patch brings an executable the
// database doesn't know, and then writes the report once.
//
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include <cdal/cdal.hpp>
#include "../dumper/mapped_dump.hpp"

#include <cstdio>
#include <string>

namespace {

HMODULE g_self = nullptr;

std::filesystem::path game_dir() {
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = ::GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return std::filesystem::path(std::wstring(buf, n)).parent_path();
}

void log_line(const std::filesystem::path& log, const std::string& msg) {
    if (FILE* f = _wfopen(log.c_str(), L"ab")) {
        SYSTEMTIME t;
        ::GetLocalTime(&t);
        std::fprintf(f, "%04u-%02u-%02u %02u:%02u:%02u  %s\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                     t.wSecond, msg.c_str());
        std::fclose(f);
    }
}

// Refuse incomplete captures; successful ones use the external dumper's PE layout.
bool dump_self(const cdal::Image& img, const std::filesystem::path& out, std::size_t& unreadable) {
    std::vector<std::uint8_t> copy;
    const auto base = reinterpret_cast<std::uintptr_t>(img.base());
    if (!cdal_dump::read_image(::GetCurrentProcess(), base, img.size_of_image(), copy, unreadable) ||
        !cdal_dump::fix_headers(copy, base)) return false;
    FILE* f = _wfopen(out.c_str(), L"wb");
    if (!f) return false;
    const bool ok = std::fwrite(copy.data(), 1, copy.size(), f) == copy.size();
    std::fclose(f);
    return ok;
}

DWORD WINAPI worker(LPVOID) {
    const auto dir = game_dir() / L"CDAL";
    const auto ini = dir / L"CDAL.Resolver.ini";
    const auto log = dir / L"cdal.log";
    const int delay = static_cast<int>(::GetPrivateProfileIntW(L"Resolver", L"Delay", 30, ini.c_str()));
    const bool dump = ::GetPrivateProfileIntW(L"Resolver", L"Dump", 0, ini.c_str()) != 0;
    const bool always = ::GetPrivateProfileIntW(L"Resolver", L"Always", 0, ini.c_str()) != 0;
    if (delay > 0) ::Sleep(static_cast<DWORD>(delay) * 1000);

    cdal::Library lib;
    if (!lib.init()) {
        log_line(log, "resolver: init failed: " + lib.last_error());
        return 0;
    }
    char name[64];
    std::snprintf(name, sizeof name, "%08X-%X", lib.image().timestamp(), lib.image().size_of_image());
    if (lib.exact_match() && !always) {
        log_line(log, std::string("resolver: exe ") + name + " is build '" + lib.build() +
                          "' in the database; nothing to report (set Always=1 in CDAL.Resolver.ini to report anyway)");
        return 0;
    }
    std::error_code ec;
    std::filesystem::create_directories(dir / L"reports", ec);
    const auto report = dir / L"reports" / (std::string("report-") + name + ".json");

    const auto recs = lib.resolve_all();
    std::size_t ok = 0;
    for (const auto& r : recs) ok += r.ok ? 1 : 0;
    const bool wrote = lib.write_report(report);
    log_line(log, std::string("resolver: exe ") + name + ", database '" + lib.build() + "' (" +
                      (lib.exact_match() ? "exact match" : "no exact match, scanned signatures") + "), " +
                      std::to_string(ok) + "/" + std::to_string(recs.size()) + " resolved, report " +
                      (wrote ? cdal::detail::path_utf8(report) : std::string("NOT written")));
    for (const auto& r : recs)
        if (!r.ok) log_line(log, "resolver:   unresolved " + r.name + ": " + r.error);

    if (dump) {
        const auto out = dir / L"reports" / (std::string(name) + ".cddump");
        std::size_t unreadable = 0;
        const bool saved = dump_self(lib.image(), out, unreadable);
        log_line(log, std::string("resolver: dump ") + (saved ? "written to " : "FAILED: ") +
                          cdal::detail::path_utf8(out) + "; unreadable pages " + std::to_string(unreadable));
        if (unreadable) log_line(log, "resolver: incomplete image; no dump written. Use the JSON report instead.");
    }
    return 0;
}

// Ultimate ASI Loader also injects every ASI into helper processes that load winmm.dll from bin64,
// such as crashpad_handler.exe. Only the game itself is worth touching.
bool in_game_process() {
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = ::GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    const std::wstring name = std::filesystem::path(std::wstring(buf, n)).filename().wstring();
    return ::CompareStringOrdinal(name.c_str(), -1, L"CrimsonDesert.exe", -1, TRUE) == CSTR_EQUAL;
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = module;
        ::DisableThreadLibraryCalls(module);
        if (!in_game_process()) return TRUE;
        // Never resolve inside DllMain: the loader lock is held and the game may not be unpacked yet.
        if (HANDLE t = ::CreateThread(nullptr, 0, worker, nullptr, 0, nullptr)) ::CloseHandle(t);
    }
    return TRUE;
}
