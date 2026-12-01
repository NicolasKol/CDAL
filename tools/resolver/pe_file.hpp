// Reads a PE32+ file from disk and lays it out at its RVAs, the way python/cdal_tools/pe.py map_image does:
// headers first, then each section's raw bytes at its RVA, zeros elsewhere. No relocations or imports are
// applied. A .cddump (cdal-dump's output) is already in that layout, so it maps to the same bytes.
// Shared by cdal-resolve and cdal-dump --verify-disk. Header-only, no Windows dependency.
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace cdal_pe {

inline std::uint32_t u32(const std::vector<std::uint8_t>& b, std::size_t o) {
    std::uint32_t v;
    std::memcpy(&v, b.data() + o, 4);
    return v;
}
inline std::uint16_t u16(const std::vector<std::uint8_t>& b, std::size_t o) {
    std::uint16_t v;
    std::memcpy(&v, b.data() + o, 2);
    return v;
}

inline bool read_file(const std::filesystem::path& path, std::vector<std::uint8_t>& out, std::string& err) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) {
        err = "cannot open " + path.string();
        return false;
    }
    const auto size = static_cast<std::size_t>(f.tellg());
    out.resize(size);
    f.seekg(0);
    if (size && !f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size))) {
        err = "cannot read " + path.string();
        return false;
    }
    return true;
}

// raw: the file's bytes. mem gets the image in loaded layout (SizeOfImage bytes). The checks and their messages
// are pe.py's: a file whose section raw data runs past its end is refused, never padded.
inline bool map_image(const std::vector<std::uint8_t>& raw, std::vector<std::uint8_t>& mem, std::string& err) {
    if (raw.size() < 0x40 || raw[0] != 'M' || raw[1] != 'Z') {
        err = "missing MZ header";
        return false;
    }
    const std::size_t lfanew = u32(raw, 0x3C);
    if (lfanew + 24 + 64 > raw.size() || std::memcmp(raw.data() + lfanew, "PE\0\0", 4) != 0) {
        err = "missing PE signature";
        return false;
    }
    const std::size_t nsec = u16(raw, lfanew + 6);
    const std::size_t opt_size = u16(raw, lfanew + 20);
    const std::size_t opt = lfanew + 24;
    if (u16(raw, opt) != 0x20B) {
        err = "not a PE32+ (x64) image";
        return false;
    }
    const std::uint32_t size_of_image = u32(raw, opt + 56);
    const std::uint32_t size_of_headers = u32(raw, opt + 60);
    const std::size_t sh = opt + opt_size;
    if (sh + nsec * 40 > raw.size()) {
        err = "truncated PE header (section table runs past the end of the file)";
        return false;
    }
    if (size_of_image > (1ull << 31)) {
        err = "SizeOfImage is implausibly large";
        return false;
    }
    struct Sec {
        std::string name;
        std::uint32_t rva, vsize, rawsize, rawptr;
    };
    std::vector<Sec> secs;
    for (std::size_t i = 0; i < nsec; ++i) {
        const std::size_t o = sh + i * 40;
        char name[9] = {};
        std::memcpy(name, raw.data() + o, 8);
        secs.push_back({name, u32(raw, o + 12), u32(raw, o + 8), u32(raw, o + 16), u32(raw, o + 20)});
    }
    for (const auto& s : secs) {
        if (s.rawsize && std::uint64_t{s.rawptr} + s.rawsize > raw.size()) {
            char buf[160];
            std::snprintf(buf, sizeof buf, "section '%s': truncated raw data (needs bytes 0x%X..0x%llX, file has 0x%zX)",
                          s.name.c_str(), s.rawptr, static_cast<unsigned long long>(std::uint64_t{s.rawptr} + s.rawsize),
                          raw.size());
            err = buf;
            return false;
        }
    }
    mem.assign(size_of_image, 0);
    std::size_t hdr = size_of_headers ? size_of_headers : 0x1000;
    hdr = (std::min)({hdr, raw.size(), static_cast<std::size_t>(size_of_image)});
    std::memcpy(mem.data(), raw.data(), hdr);
    for (const auto& s : secs) {
        std::size_t size = s.vsize ? s.vsize : s.rawsize;
        if (s.rva >= size_of_image) continue;
        size = (std::min)(size, static_cast<std::size_t>(size_of_image - s.rva));
        const std::size_t n = (std::min)(static_cast<std::size_t>(s.rawsize), size);
        if (n) std::memcpy(mem.data() + s.rva, raw.data() + s.rawptr, n);
    }
    return true;
}

inline bool load_image(const std::filesystem::path& path, std::vector<std::uint8_t>& mem, std::string& err) {
    std::vector<std::uint8_t> raw;
    if (!read_file(path, raw, err)) return false;
    return map_image(raw, mem, err);
}

}  // namespace cdal_pe
