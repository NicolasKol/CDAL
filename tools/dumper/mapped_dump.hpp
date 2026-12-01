// Shared by the external dumper and the resolver's optional self-dump.
// A capture with unreadable pages must never become a scan input.
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once

#include <cdal/cdal.hpp>

namespace cdal_dump {

constexpr std::size_t page_size = 0x1000;

inline bool read_image(HANDLE process, std::uintptr_t base, std::size_t size,
                       std::vector<std::uint8_t>& image, std::size_t& unreadable) {
    image.assign(size, 0);
    unreadable = 0;
    for (std::size_t off = 0; off < size; off += page_size) {
        const auto n = std::min(page_size, size - off);
        SIZE_T got = 0;
        if (!::ReadProcessMemory(process, reinterpret_cast<LPCVOID>(base + off), image.data() + off, n, &got) ||
            got != n)
            ++unreadable;
    }
    if (unreadable) image.clear();
    return unreadable == 0;
}

// The bytes are already at their RVAs. Make the PE headers describe that layout,
// including the actual load address used by absolute pointers (for example RTTI).
inline bool fix_headers(std::vector<std::uint8_t>& image, std::uintptr_t base) {
    if (image.size() < 0x40) return false;
    const auto parsed = cdal::Image::from_mapped(image.data(), image.size());
    if (!parsed || parsed->size_of_image() != image.size()) return false;
    auto* pe = image.data() + cdal::detail::load<std::uint32_t>(image.data() + 0x3C);
    const auto count = cdal::detail::load<std::uint16_t>(pe + 6);
    auto* opt = pe + 24;
    const std::uint64_t image_base = base;
    std::memcpy(opt + 24, &image_base, sizeof image_base);
    const auto alignment = cdal::detail::load<std::uint32_t>(opt + 32);
    std::memcpy(opt + 36, &alignment, sizeof alignment);
    auto* sh = opt + cdal::detail::load<std::uint16_t>(pe + 20);
    for (std::uint16_t i = 0; i < count; ++i, sh += 40) {
        const auto rva = cdal::detail::load<std::uint32_t>(sh + 12);
        auto size = cdal::detail::load<std::uint32_t>(sh + 8);
        if (!size) size = cdal::detail::load<std::uint32_t>(sh + 16);
        size = rva < image.size() ? static_cast<std::uint32_t>(std::min<std::size_t>(size, image.size() - rva)) : 0;
        std::memcpy(sh + 16, &size, sizeof size);
        std::memcpy(sh + 20, &rva, sizeof rva);
    }
    return true;
}

}  // namespace cdal_dump
