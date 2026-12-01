// cdal-dump --verify-disk: is the running game's code the same as the exe on disk? If it is, the exe is the
// patch-day input and no dump is needed; if not (the header differs, or a code page differs), the image is
// dumped. Used by cdal_dump.cpp and tested on synthetic memory by tests/cpp/test_dump.cpp.
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once

#include "mapped_dump.hpp"

#include "../resolver/pe_file.hpp"

#include <chrono>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace cdal_dump {

struct Fingerprint {
    bool ok = false;
    std::uint32_t pe_timestamp = 0;
    std::uint32_t size_of_image = 0;
    bool operator==(const Fingerprint& o) const {
        return ok && o.ok && pe_timestamp == o.pe_timestamp && size_of_image == o.size_of_image;
    }
};

// The PE timestamp and SizeOfImage in a header page.
inline Fingerprint fingerprint(const std::uint8_t* h, std::size_t n) {
    Fingerprint f;
    if (n < 0x40 || h[0] != 'M' || h[1] != 'Z') return f;
    const auto lfanew = cdal::detail::load<std::uint32_t>(h + 0x3C);
    if (std::uint64_t{lfanew} + 24 + 60 > n || std::memcmp(h + lfanew, "PE\0\0", 4) != 0) return f;
    f.pe_timestamp = cdal::detail::load<std::uint32_t>(h + lfanew + 8);
    f.size_of_image = cdal::detail::load<std::uint32_t>(h + lfanew + 24 + 56);
    f.ok = true;
    return f;
}

inline bool read_remote(HANDLE process, std::uintptr_t at, std::size_t n, std::uint8_t* out) {
    SIZE_T got = 0;
    return ::ReadProcessMemory(process, reinterpret_cast<LPCVOID>(at), out, n, &got) && got == n;
}

inline Fingerprint remote_fingerprint(HANDLE process, std::uintptr_t base) {
    std::vector<std::uint8_t> h(page_size);
    if (!read_remote(process, base, h.size(), h.data())) return {};
    return fingerprint(h.data(), h.size());
}

// Applies the image's base relocations (DIR64 and HIGHLOW) for a load at `base`, so pointers in code pages
// compare equal to what the loader wrote in memory.
inline void relocate(std::vector<std::uint8_t>& mem, std::uint64_t base) {
    if (mem.size() < 0x40) return;
    const auto lfanew = cdal::detail::load<std::uint32_t>(mem.data() + 0x3C);
    const std::size_t opt = std::size_t{lfanew} + 24;
    if (opt + 112 + 6 * 8 > mem.size()) return;
    const std::uint64_t delta = base - cdal::detail::load<std::uint64_t>(mem.data() + opt + 24);
    if (!delta || cdal::detail::load<std::uint32_t>(mem.data() + opt + 108) <= 5) return;
    const std::size_t rva = cdal::detail::load<std::uint32_t>(mem.data() + opt + 112 + 5 * 8);
    const std::size_t size = cdal::detail::load<std::uint32_t>(mem.data() + opt + 112 + 5 * 8 + 4);
    if (!rva || rva + size > mem.size()) return;
    for (std::size_t at = rva; at + 8 <= rva + size;) {
        const std::size_t page = cdal::detail::load<std::uint32_t>(mem.data() + at);
        const std::size_t block = cdal::detail::load<std::uint32_t>(mem.data() + at + 4);
        if (block < 8 || at + block > rva + size) break;
        for (std::size_t e = at + 8; e + 2 <= at + block; e += 2) {
            const auto v = cdal::detail::load<std::uint16_t>(mem.data() + e);
            const std::size_t where = page + (v & 0xFFF);
            if ((v >> 12) == 10 && where + 8 <= mem.size()) {
                const std::uint64_t x = cdal::detail::load<std::uint64_t>(mem.data() + where) + delta;
                std::memcpy(mem.data() + where, &x, 8);
            } else if ((v >> 12) == 3 && where + 4 <= mem.size()) {
                const std::uint32_t x = cdal::detail::load<std::uint32_t>(mem.data() + where) + static_cast<std::uint32_t>(delta);
                std::memcpy(mem.data() + where, &x, 4);
            }
        }
        at += block;
    }
}

// The page RVAs that the exception directory's functions (.pdata) cover, sorted, each once.
inline std::vector<std::uint32_t> pdata_pages(const std::vector<std::uint8_t>& mem) {
    std::vector<std::uint32_t> pages;
    const auto img = cdal::Image::from_mapped(mem.data(), mem.size());
    if (!img || mem.size() < 0x40) return pages;
    const auto lfanew = cdal::detail::load<std::uint32_t>(mem.data() + 0x3C);
    const std::size_t opt = std::size_t{lfanew} + 24;
    if (opt + 112 + 4 * 8 > mem.size() || cdal::detail::load<std::uint32_t>(mem.data() + opt + 108) <= 3) return pages;
    const std::size_t rva = cdal::detail::load<std::uint32_t>(mem.data() + opt + 112 + 3 * 8);
    const std::size_t size = cdal::detail::load<std::uint32_t>(mem.data() + opt + 112 + 3 * 8 + 4);
    if (!rva || rva + size > mem.size()) return pages;
    for (std::size_t at = rva; at + 12 <= rva + size; at += 12) {
        const std::uint32_t b = cdal::detail::load<std::uint32_t>(mem.data() + at);
        const std::uint32_t e = cdal::detail::load<std::uint32_t>(mem.data() + at + 4);
        if (!b || e <= b || e > mem.size()) continue;
        for (std::uint32_t p = b / page_size; p <= (e - 1) / page_size; ++p)
            pages.push_back(static_cast<std::uint32_t>(p * page_size));
    }
    std::sort(pages.begin(), pages.end());
    pages.erase(std::unique(pages.begin(), pages.end()), pages.end());
    return pages;
}

struct VerifyOptions {
    std::vector<std::uint32_t> canaries;       // RVAs that must be readable and settled before the diff
    std::chrono::milliseconds timeout{300000};  // --timeout, 300 s
    std::chrono::milliseconds poll{2000};       // a canary is read again this often
    std::chrono::milliseconds stable{5000};     // the same bytes this far apart count as settled
    std::size_t canary_bytes = 32;
};

struct VerifyResult {
    Fingerprint early, late, disk;
    bool header_match = false;
    bool canaries_ready = true;
    double canary_wait_s = 0;
    std::size_t pdata_pages_total = 0;
    std::size_t pdata_pages_diff = 0;
    std::size_t unreadable_pages = 0;
    std::vector<std::uint32_t> diff_sample_rvas;  // the first 16 pages that differ
    double diff_s = 0;
    bool needs_dump() const { return !header_match || pdata_pages_diff > 0; }
};

// Waits for each canary RVA to be readable and the same as on disk, or the same in two reads at least
// opt.stable apart (code the protector rewrites at start-up), up to opt.timeout.
inline bool wait_for_canaries(HANDLE process, std::uintptr_t base, const std::vector<std::uint8_t>& disk,
                              const VerifyOptions& opt, double& waited) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    struct Seen {
        bool have = false;
        Clock::time_point when{};
        std::vector<std::uint8_t> bytes;
    };
    std::vector<Seen> seen(opt.canaries.size());
    std::vector<bool> ready(opt.canaries.size(), false);
    for (;;) {
        bool all = true;
        for (std::size_t i = 0; i < opt.canaries.size(); ++i) {
            if (ready[i]) continue;
            const std::uint32_t rva = opt.canaries[i];
            const std::size_t n = rva < disk.size() ? (std::min)(opt.canary_bytes, disk.size() - rva) : 0;
            std::vector<std::uint8_t> now(n);
            if (n && read_remote(process, base + rva, n, now.data())) {
                const auto t = Clock::now();
                if (std::memcmp(now.data(), disk.data() + rva, n) == 0) ready[i] = true;
                else if (seen[i].have && seen[i].bytes == now && t - seen[i].when >= opt.stable) ready[i] = true;
                else if (!seen[i].have || seen[i].bytes != now) seen[i] = {true, t, now};
            }
            all = all && ready[i];
        }
        waited = std::chrono::duration<double>(Clock::now() - start).count();
        if (all) return true;
        if (Clock::now() - start >= opt.timeout) return false;
        std::this_thread::sleep_for(opt.poll);
    }
}

// Compares every .pdata page of the module in `process` at `base` with the exe on disk (`disk`, mapped and
// relocated to `base`). Reads in runs of up to 256 pages; a run that can't be read is read page by page.
inline void diff_pdata(HANDLE process, std::uintptr_t base, const std::vector<std::uint8_t>& disk,
                       const std::vector<std::uint32_t>& pages, VerifyResult& r) {
    const auto start = std::chrono::steady_clock::now();
    r.pdata_pages_total = pages.size();
    std::vector<std::uint8_t> buf;
    auto compare = [&](std::uint32_t rva, const std::uint8_t* got) {
        const std::size_t n = (std::min)(page_size, disk.size() - rva);
        if (std::memcmp(got, disk.data() + rva, n) != 0) {
            ++r.pdata_pages_diff;
            if (r.diff_sample_rvas.size() < 16) r.diff_sample_rvas.push_back(rva);
        }
    };
    for (std::size_t i = 0; i < pages.size();) {
        std::size_t j = i + 1;
        while (j < pages.size() && j - i < 256 && pages[j] == pages[j - 1] + page_size) ++j;
        const std::uint32_t first = pages[i];
        const std::size_t len = (std::min)((j - i) * page_size, disk.size() - first);
        buf.resize(len);
        if (read_remote(process, base + first, len, buf.data())) {
            for (std::size_t k = i; k < j; ++k) compare(pages[k], buf.data() + (pages[k] - first));
        } else {
            for (std::size_t k = i; k < j; ++k) {
                const std::size_t n = (std::min)(page_size, disk.size() - pages[k]);
                if (read_remote(process, base + pages[k], n, buf.data())) compare(pages[k], buf.data());
                else ++r.unreadable_pages;
            }
        }
        i = j;
    }
    r.diff_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

inline VerifyResult verify_disk(HANDLE process, std::uintptr_t base, std::vector<std::uint8_t> disk,
                                const VerifyOptions& opt) {
    VerifyResult r;
    r.disk = fingerprint(disk.data(), disk.size());
    r.early = remote_fingerprint(process, base);
    relocate(disk, base);
    if (!opt.canaries.empty()) r.canaries_ready = wait_for_canaries(process, base, disk, opt, r.canary_wait_s);
    r.late = remote_fingerprint(process, base);
    r.header_match = r.early == r.disk && r.late == r.disk;
    diff_pdata(process, base, disk, pdata_pages(disk), r);
    return r;
}

inline std::string fp_json(const Fingerprint& f) {
    if (!f.ok) return "null";
    char b[96];
    std::snprintf(b, sizeof b, "{\"pe_timestamp\": \"0x%08X\", \"size_of_image\": \"0x%X\"}", f.pe_timestamp,
                  f.size_of_image);
    return b;
}

inline std::string verify_json(const VerifyResult& r, bool dumped) {
    std::string o = "{\"early_fp\": " + fp_json(r.early) + ", \"late_fp\": " + fp_json(r.late) +
                    ", \"disk_fp\": " + fp_json(r.disk) + ", \"header_match\": " + (r.header_match ? "true" : "false") +
                    ", \"canaries_ready\": " + (r.canaries_ready ? "true" : "false") +
                    ", \"canary_wait_s\": " + std::to_string(r.canary_wait_s) +
                    ", \"pdata_pages_total\": " + std::to_string(r.pdata_pages_total) +
                    ", \"pdata_pages_diff\": " + std::to_string(r.pdata_pages_diff) + ", \"diff_sample_rvas\": [";
    for (std::size_t i = 0; i < r.diff_sample_rvas.size(); ++i) {
        char b[16];
        std::snprintf(b, sizeof b, "\"0x%X\"", r.diff_sample_rvas[i]);
        o += (i ? ", " : "") + std::string(b);
    }
    o += "], \"unreadable_pages\": " + std::to_string(r.unreadable_pages) + ", \"diff_s\": " +
         std::to_string(r.diff_s) + ", \"dumped\": " + (dumped ? "true" : "false") + "}\n";
    return o;
}

}  // namespace cdal_dump
