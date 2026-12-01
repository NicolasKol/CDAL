// Only synthetic memory owned by this test is read. Never attach to the game.
#include "../../tools/dumper/verify_disk.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #cond); ++failures; } } while (0)

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    constexpr auto page = cdal_dump::page_size;
    auto* memory = static_cast<std::uint8_t*>(::VirtualAlloc(nullptr, page * 3, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!memory) return 2;
    const auto base = reinterpret_cast<std::uintptr_t>(memory);
    std::memset(memory, 0xA5, page * 3);
    std::vector<std::uint8_t> image;
    std::size_t unreadable = 99;
    CHECK(cdal_dump::read_image(::GetCurrentProcess(), base, page * 2 + 17, image, unreadable));
    CHECK(unreadable == 0 && image == std::vector<std::uint8_t>(page * 2 + 17, 0xA5));

    DWORD old = 0;
    CHECK(::VirtualProtect(memory + page, page, PAGE_NOACCESS, &old));
    CHECK(::VirtualProtect(memory + page * 2, page, PAGE_READWRITE | PAGE_GUARD, &old));
    CHECK(!cdal_dump::read_image(::GetCurrentProcess(), base, page * 2 + 17, image, unreadable));
    CHECK(unreadable == 2 && image.empty());
    CHECK(!cdal_dump::fix_headers(image, base));
    CHECK(::VirtualProtect(memory + page, page * 2, PAGE_READWRITE, &old));
    CHECK(::VirtualFree(memory + page * 2, page, MEM_DECOMMIT));
    CHECK(!cdal_dump::read_image(::GetCurrentProcess(), base, page * 3, image, unreadable));
    CHECK(unreadable == 1 && image.empty());
    CHECK(::VirtualFree(memory, 0, MEM_RELEASE));

    const std::filesystem::path dir = argv[1];
    std::ifstream file(dir / "fixture.exe", std::ios::binary);
    image = {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if (image.size() != 0x3000) return 2;
    const auto original = image;
    // Simulate a resolver capture: memory-layout bytes with disk-layout headers.
    auto* opt = image.data() + 0x80 + 24;
    auto* sh = opt + 0xF0;
    const std::uint32_t disk_offsets[] = {0x200, 0x1200};
    for (int i = 0; i < 2; ++i) std::memcpy(sh + i * 40 + 20, &disk_offsets[i], 4);
    // VirtualSize zero must retain SizeOfRawData, rather than dropping the section.
    const std::uint32_t zero = 0;
    std::memcpy(sh + 40 + 8, &zero, 4);
    constexpr std::uintptr_t load_base = 0x180000000ULL;
    CHECK(cdal_dump::fix_headers(image, load_base));
    CHECK(cdal::detail::load<std::uint64_t>(opt + 24) == load_base);
    CHECK(cdal::detail::load<std::uint32_t>(opt + 36) == 0x1000);
    for (int i = 0; i < 2; ++i) {
        CHECK(cdal::detail::load<std::uint32_t>(sh + i * 40 + 20) == (i + 1) * 0x1000u);
        CHECK(cdal::detail::load<std::uint32_t>(sh + i * 40 + 16) == 0x1000);
    }
    CHECK(std::equal(image.begin() + 0x1000, image.end(), original.begin() + 0x1000));
    // The fixture's absolute pointers use this base; Python also checks its RTTI signatures.
    CHECK(cdal_dump::fix_headers(image, 0x140000000ULL));
    std::ofstream out(dir / "normalized.cddump", std::ios::binary);
    out.write(reinterpret_cast<const char*>(image.data()), static_cast<std::streamsize>(image.size()));
    out.close();
    CHECK(out.good());

    // --verify-disk on synthetic memory: the fixture copied into pages this test owns stands in for the game.
    {
        std::vector<std::uint8_t> disk;
        std::string err;
        CHECK(cdal_pe::load_image(dir / "fixture.exe", disk, err));
        CHECK(disk.size() == 0x3000);
        auto* mod = static_cast<std::uint8_t*>(::VirtualAlloc(nullptr, disk.size(), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        CHECK(mod != nullptr);
        if (mod && disk.size() == 0x3000) {
            std::memcpy(mod, disk.data(), disk.size());
            const auto at = reinterpret_cast<std::uintptr_t>(mod);
            const auto pages = cdal_dump::pdata_pages(disk);
            CHECK(pages == std::vector<std::uint32_t>{0x1000});  // the fixture's functions are all in .text
            cdal_dump::VerifyOptions vopt;
            vopt.canaries = {0x1300, 0x1100};
            vopt.timeout = std::chrono::milliseconds(2000);
            vopt.poll = std::chrono::milliseconds(20);
            vopt.stable = std::chrono::milliseconds(60);
            auto r = cdal_dump::verify_disk(::GetCurrentProcess(), at, disk, vopt);
            CHECK(r.header_match && r.early.ok && r.early == r.disk && r.late == r.disk);
            CHECK(r.canaries_ready && r.canary_wait_s < 1.0);  // they match disk at once
            CHECK(r.pdata_pages_total == 1 && r.pdata_pages_diff == 0 && r.unreadable_pages == 0);
            CHECK(!r.needs_dump());
            const auto doc = cdal_dump::verify_json(r, false);
            CHECK(doc.find("\"header_match\": true") != std::string::npos);
            CHECK(doc.find("\"pdata_pages_diff\": 0") != std::string::npos);
            CHECK(doc.find("\"dumped\": false") != std::string::npos);

            // A code page that differs (a decrypted function, a patch): the canary there settles once it reads the
            // same twice, the page is counted and a dump is needed.
            mod[0x1305] ^= 0xFF;
            r = cdal_dump::verify_disk(::GetCurrentProcess(), at, disk, vopt);
            CHECK(r.header_match && r.canaries_ready && r.canary_wait_s >= 0.05);
            CHECK(r.pdata_pages_diff == 1 && r.diff_sample_rvas == std::vector<std::uint32_t>{0x1000});
            CHECK(r.needs_dump());
            CHECK(cdal_dump::verify_json(r, true).find("\"diff_sample_rvas\": [\"0x1000\"]") != std::string::npos);
            mod[0x1305] ^= 0xFF;

            // Another build in memory: the header differs, so a dump is needed even with the code the same.
            const auto lfanew = cdal::detail::load<std::uint32_t>(mod + 0x3C);
            mod[lfanew + 8] ^= 1;
            r = cdal_dump::verify_disk(::GetCurrentProcess(), at, disk, vopt);
            CHECK(!r.header_match && r.pdata_pages_diff == 0 && r.needs_dump());
            mod[lfanew + 8] ^= 1;

            // A canary on a page that stays unreadable: the wait gives up at the timeout, and the unreadable
            // .pdata page is counted, not taken as a difference.
            CHECK(::VirtualProtect(mod + 0x1000, 0x1000, PAGE_NOACCESS, &old));
            vopt.timeout = std::chrono::milliseconds(150);
            r = cdal_dump::verify_disk(::GetCurrentProcess(), at, disk, vopt);
            CHECK(!r.canaries_ready && r.canary_wait_s >= 0.15);
            CHECK(r.unreadable_pages == 1 && r.pdata_pages_diff == 0);
            CHECK(::VirtualFree(mod, 0, MEM_RELEASE));
        }
    }
#ifdef CDAL_DUMP_EXE
    // The real cdal-dump on this test's own process and exe: same header, every .pdata page the same after
    // relocation, so no dump; and its JSON says so.
    {
        wchar_t self[MAX_PATH];
        const DWORD n = ::GetModuleFileNameW(nullptr, self, MAX_PATH);
        CHECK(n > 0 && n < MAX_PATH);
        const auto json = dir / "verify-self.json";
        const auto cddump = dir / "verify-self.cddump";
        std::error_code ec;
        std::filesystem::remove(json, ec);
        std::filesystem::remove(cddump, ec);
        const std::wstring cmd = L"\"\"" + std::filesystem::path(CDAL_DUMP_EXE).wstring() + L"\" --pid " +
                                 std::to_wstring(::GetCurrentProcessId()) + L" --verify-disk \"" + self +
                                 L"\" --canary 0x1000 --timeout 5 --dump-if-diff \"" + cddump.wstring() +
                                 L"\" --json \"" + json.wstring() + L"\"\"";
        CHECK(_wsystem(cmd.c_str()) == 0);
        std::ifstream jf(json, std::ios::binary);
        const std::string doc{std::istreambuf_iterator<char>(jf), std::istreambuf_iterator<char>()};
        CHECK(doc.find("\"header_match\": true") != std::string::npos);
        const bool same = doc.find("\"pdata_pages_diff\": 0,") != std::string::npos;
        CHECK(doc.find(same ? "\"dumped\": false" : "\"dumped\": true") != std::string::npos);
        CHECK(std::filesystem::exists(cddump) == !same);
        if (!same) std::fprintf(stderr, "note: this test's own code differs from its exe: %s\n", doc.c_str());
    }
#endif
    std::printf("dump: %d failures (readable, no-access, guard, decommitted pages; normalized PE; --verify-disk)\n", failures);
    return failures ? 1 : 0;
}
