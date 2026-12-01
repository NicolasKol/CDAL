// CDAL.Probe.asi: confirms a candidate hook site in game without changing what the game does.
// It places a mid hook at each site listed in CDAL\probe.txt through cdal.dll's hook manager, and
// each hook only writes the registers and memory you ask for to CDAL\probe.log. Use it to tell
// which of several candidates runs when you do something in game (see docs/maintainers/MAINTAINING.md).
//
// CDAL\probe.txt, one item per line, '#' starts a comment:
//   build 0x6AB28F00 0x173AB000        PE timestamp and SizeOfImage the sites are for (required)
//   delay 20                           seconds to wait before hooking (default 20)
//   0xE150C3 waypoint-a r15 rdi [r15+0x1C]:16
//   ^ RVA    ^ label    ^ registers and [reg+offset]:bytes memory reads (up to 64 bytes) to log
//   hits 1                             log only the first N hits of each site (without this line: the
//                                      first 20, then every 1000th)
//   batch 50                           place the hooks N at a time, with a log line after each batch, so a
//                                      crash while hooking points at a batch (default 0: all at once)
//   watch 0x5A1B2C8 id52 deref 1       read a global every few seconds and log what it holds when that
//                                      changes: after N pointer reads (default 1), the object and the RTTI
//                                      class of its vtable; with deref 0, the 8 bytes at the address
//   every 5                            seconds between two readings of the watched globals (default 5)
//
// cdal_tools idcheck writes a probe.txt that checks a build's IDs this way (tools/id-check.ps1).
// Needs cdal.dll 0.3 or later next to it.
//
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include <cdal/cdal.hpp>  // built with CDAL_SHARED
#include <cdal/hooks.hpp>

#include <atomic>
#include <cstdio>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct Read {
    int reg = -1;  // index into kRegs
    std::int64_t offset = 0;
    std::size_t bytes = 0;  // 0: log the register itself
};

struct Site {
    std::uint64_t rva = 0;
    std::string label;
    std::vector<Read> reads;
    std::atomic<std::uint64_t> hits{0};
    cdal::hooks::MidHook hook;
};

constexpr const char* kRegs[] = {"rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "rsp",
                                 "r8",  "r9",  "r10", "r11", "r12", "r13", "r14", "r15"};

std::uintptr_t reg_value(const cdal_context& c, int r) {
    const std::uintptr_t v[] = {c.rax, c.rbx, c.rcx, c.rdx, c.rsi, c.rdi, c.rbp, c.rsp,
                                c.r8,  c.r9,  c.r10, c.r11, c.r12, c.r13, c.r14, c.r15};
    return v[r];
}

int reg_index(const std::string& name) {
    for (int i = 0; i < 16; ++i)
        if (name == kRegs[i]) return i;
    return -1;
}

struct Watch {
    std::uint64_t rva = 0;
    std::string label;
    int deref = 1;
    std::string last;
    int changes = 0;
};

std::filesystem::path g_dir;
std::mutex g_log_mutex;
std::vector<std::unique_ptr<Site>> g_sites;
std::vector<Watch> g_watches;
std::uint64_t g_hits = 20;
bool g_every_1000th = true;  // off with a hits line

void log_line(const std::string& msg) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (FILE* f = _wfopen((g_dir / L"probe.log").c_str(), L"ab")) {
        SYSTEMTIME t;
        ::GetLocalTime(&t);
        std::fprintf(f, "%02u:%02u:%02u.%03u  %s\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, msg.c_str());
        std::fclose(f);
    }
}

std::string hex(std::uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof b, "0x%llX", static_cast<unsigned long long>(v));
    return b;
}

// "rdi" or "[r15+0x1C]:16".
bool parse_read(const std::string& tok, Read& out) {
    if (tok.empty() || tok[0] != '[') {
        out.reg = reg_index(tok);
        return out.reg >= 0;
    }
    const auto close = tok.find(']');
    const auto colon = tok.find(':', close);
    if (close == std::string::npos || colon != close + 1) return false;
    std::string inner = tok.substr(1, close - 1);
    const auto sign = inner.find_first_of("+-");
    out.reg = reg_index(inner.substr(0, sign));
    std::int64_t off = 0, n = 0;
    if (sign != std::string::npos && !cdal::detail::parse_int(inner.substr(sign), off)) return false;
    if (!cdal::detail::parse_int(tok.substr(colon + 1), n) || n < 1 || n > 64) return false;
    out.offset = off;
    out.bytes = static_cast<std::size_t>(n);
    return out.reg >= 0;
}

void on_hit(Site& s, const cdal_context& ctx) {
    const auto n = ++s.hits;
    if (n > g_hits && (!g_every_1000th || n % 1000 != 0)) return;
    std::string msg = s.label + " #" + std::to_string(n);
    for (const auto& r : s.reads) {
        const std::uintptr_t v = reg_value(ctx, r.reg);
        if (!r.bytes) {
            msg += std::string(" ") + kRegs[r.reg] + "=" + hex(v);
            continue;
        }
        const auto* p = reinterpret_cast<const std::uint8_t*>(v + static_cast<std::uintptr_t>(r.offset));
        msg += std::string(" [") + kRegs[r.reg] + (r.offset < 0 ? "-" : "+") +
               hex(static_cast<std::uint64_t>(r.offset < 0 ? -r.offset : r.offset)) + "]=";
        if (!cdal::detail::readable(p, r.bytes)) {
            msg += "unreadable";
            continue;
        }
        char b[4];
        for (std::size_t i = 0; i < r.bytes; ++i) {
            std::snprintf(b, sizeof b, "%02X", p[i]);
            msg += b;
        }
    }
    log_line(msg);
}

// What a watched global holds now: "null", "unreadable", "0x... class .?AVFoo@pa@@", or "bytes ...".
std::string read_watch(const Watch& w, std::uintptr_t base) {
    std::uintptr_t p = base + static_cast<std::uintptr_t>(w.rva);
    for (int i = 0; i < w.deref; ++i) {
        if (!cdal::detail::readable(reinterpret_cast<const std::uint8_t*>(p), 8)) return "unreadable";
        p = static_cast<std::uintptr_t>(cdal::detail::load<std::uint64_t>(reinterpret_cast<const std::uint8_t*>(p)));
        if (!p) return "null";
    }
    if (w.deref == 0) {
        const auto* b = reinterpret_cast<const std::uint8_t*>(p);
        if (!cdal::detail::readable(b, 8)) return "unreadable";
        std::string out = "bytes ";
        char h[4];
        for (int i = 0; i < 8; ++i) {
            std::snprintf(h, sizeof h, "%02X", b[i]);
            out += h;
        }
        return out;
    }
    const char* cls = cdal::class_name(reinterpret_cast<const void*>(p));
    return hex(p) + (cls ? std::string(" class ") + cls : std::string(" no class"));
}

DWORD WINAPI run(LPVOID) {
    std::ifstream f(g_dir / L"probe.txt");
    if (!f) return 0;
    const auto* exe = reinterpret_cast<const std::uint8_t*>(::GetModuleHandleW(nullptr));
    const auto img = cdal::Image::from_mapped(exe);
    if (!img) return 0;

    std::int64_t want_ts = -1, want_size = -1, delay = 20, batch = 0, every = 5;
    std::string line;
    for (int no = 1; std::getline(f, line); ++no) {
        line = line.substr(0, line.find('#'));
        std::istringstream in(line);
        std::string first;
        if (!(in >> first)) continue;
        if (first == "build") {
            std::string a, b;
            in >> a >> b;
            if (!cdal::detail::parse_int(a, want_ts) || !cdal::detail::parse_int(b, want_size))
                log_line("probe.txt:" + std::to_string(no) + ": bad build line");
            continue;
        }
        if (first == "delay" || first == "batch" || first == "every" || first == "hits") {
            std::string a;
            in >> a;
            std::int64_t v = 0;
            if (!cdal::detail::parse_int(a, v) || v < 0) {
                log_line("probe.txt:" + std::to_string(no) + ": bad " + first + " line");
                continue;
            }
            if (first == "delay") delay = v;
            else if (first == "batch") batch = v;
            else if (first == "every") every = v < 1 ? 1 : v;
            else {
                g_hits = static_cast<std::uint64_t>(v);
                g_every_1000th = false;
            }
            continue;
        }
        if (first == "watch") {
            Watch w;
            std::string a, word, n;
            std::int64_t rva = 0, deref = 1;
            bool ok = static_cast<bool>(in >> a >> w.label) && cdal::detail::parse_int(a, rva) && rva > 0 &&
                      img->contains(static_cast<std::uint64_t>(rva), 8);
            if (ok && in >> word) ok = word == "deref" && static_cast<bool>(in >> n) && cdal::detail::parse_int(n, deref) &&
                                       deref >= 0 && deref <= 4;
            if (!ok) {
                log_line("probe.txt:" + std::to_string(no) + ": bad watch line, skipped: " + line);
                continue;
            }
            w.rva = static_cast<std::uint64_t>(rva);
            w.deref = static_cast<int>(deref);
            g_watches.push_back(std::move(w));
            continue;
        }
        auto s = std::make_unique<Site>();
        std::int64_t rva = 0;
        bool ok = cdal::detail::parse_int(first, rva) && rva > 0 &&
                  img->contains(static_cast<std::uint64_t>(rva), 16) && static_cast<bool>(in >> s->label);
        s->rva = static_cast<std::uint64_t>(rva);
        for (std::string tok; ok && in >> tok;) {
            Read r;
            ok = parse_read(tok, r);
            s->reads.push_back(r);
        }
        if (!ok) {
            log_line("probe.txt:" + std::to_string(no) + ": bad site line, skipped: " + line);
            continue;
        }
        g_sites.push_back(std::move(s));
    }
    if (want_ts != static_cast<std::int64_t>(img->timestamp()) ||
        want_size != static_cast<std::int64_t>(img->size_of_image())) {
        log_line("probe.txt is for build " + hex(static_cast<std::uint64_t>(want_ts)) + " " +
                 hex(static_cast<std::uint64_t>(want_size)) + ", this game is " + hex(img->timestamp()) + " " +
                 hex(img->size_of_image()) + ": no hooks placed");
        return 0;
    }

    ::Sleep(static_cast<DWORD>(delay < 0 ? 0 : delay) * 1000);  // let the game unpack; never hook in DllMain
    if (!cdal::init()) {
        log_line("cdal.dll: " + cdal::last_error());
        return 0;
    }
    const cdal::hooks::Options opts{"CDAL.Probe", 0};
    std::size_t placed = 0, failed = 0, done = 0;
    for (auto& s : g_sites) {
        Site* site = s.get();
        std::string err;
        site->hook = cdal::hooks::MidHook::create_at(
            reinterpret_cast<std::uintptr_t>(exe) + static_cast<std::uintptr_t>(site->rva),
            [site](cdal_context& ctx) { on_hit(*site, ctx); }, opts, &err);
        log_line(site->label + " at " + hex(site->rva) + (site->hook ? ": hooked" : ": not hooked: " + err));
        ++(site->hook ? placed : failed);
        if (batch > 0 && ++done % static_cast<std::size_t>(batch) == 0 && done < g_sites.size()) {
            log_line("batch done: " + std::to_string(done) + " of " + std::to_string(g_sites.size()) + " sites");
            ::Sleep(500);
        }
    }
    log_line("all sites done: " + std::to_string(placed) + " hooked, " + std::to_string(failed) + " not hooked");
    if (g_watches.empty()) return 0;
    log_line("watching " + std::to_string(g_watches.size()) + " globals every " + std::to_string(every) + " s");
    const auto base = reinterpret_cast<std::uintptr_t>(exe);
    for (;;) {
        for (auto& w : g_watches) {
            if (w.changes >= 20) continue;
            std::string now = read_watch(w, base);
            if (now == w.last) continue;
            w.last = now;
            ++w.changes;
            log_line("watch " + w.label + ": " + now);
        }
        ::Sleep(static_cast<DWORD>(every) * 1000);
    }
}

}  // namespace

// Ultimate ASI Loader also injects every ASI into helper processes that load winmm.dll from bin64,
// such as crashpad_handler.exe. Only the game itself is worth touching.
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
        wchar_t buf[MAX_PATH * 4];
        const DWORD n = ::GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
        g_dir = std::filesystem::path(std::wstring(buf, n)).parent_path() / L"CDAL";
        if (HANDLE t = ::CreateThread(nullptr, 0, run, nullptr, 0, nullptr)) ::CloseHandle(t);
    }
    return TRUE;
}
