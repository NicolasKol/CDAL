// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "hotkey.hpp"
void keys_test(const fs::path& root) {
    struct Good { const char* text; uint32_t key, modifiers; };
    for (const auto& g : std::array<Good, 27>{{{"pad_a", 0xc3, 0}, {"PAD_View", 0xd0, 0}, {"pad_rstick_left", 0xda, 0}, {"ctrl+f5", 0x74, 1}, {" Shift + ALT + Control + F24 ", 0x87, 7},
            {"win+a", 'A', 8}, {"0", '0', 0}, {"numpad9", 0x69, 0}, {"num3", 0x63, 0}, {"Insert", 0x2d, 0}, {"ins", 0x2d, 0},
            {"pageup", 0x21, 0}, {"pgdn", 0x22, 0}, {"enter", 0x0d, 0}, {"return", 0x0d, 0}, {"space", 0x20, 0}, {"divide", 0x6f, 0}, {"f1", 0x70, 0},
            {"grave", 0xc0, 0}, {"alt+tilde", 0xc0, 2}, {"minus", 0xbd, 0}, {"equal", 0xbb, 0}, {"lbracket", 0xdb, 0},
            {"backslash", 0xdc, 0}, {"mouse3", 0x04, 0}, {"ctrl+mouse4", 0x05, 1}, {"shift+mouse5", 0x06, 4}}}) {
        KeyChord key; CHECK(parse_hotkey(g.text, key)); CHECK(key.key == g.key && key.modifiers == g.modifiers);
    }
    for (auto bad : {"", "+f5", "ctrl+", "ctrl", "ctrl+ctrl+f5", "ctrl+control+f5", "f5+ctrl", "f1+f2", "ctrl++f5",
                    "F0", "f25", "f01", "f999999", "numpad10", "unknown", "ctrl-f5", "f5\n", "ctrl+pad_a", "pad_a+pad_b", "pad_z"}) {
        KeyChord key{123, 4}; CHECK(!parse_hotkey(bad, key)); CHECK(key.key == 123 && key.modifiers == 4);
    }
    KeyChord key; CHECK(!parse_hotkey(std::string_view("f5\0x", 4), key));
    CHECK(!parse_hotkey(std::string(65, 'a'), key));
    script(root, "keys", R"lua(
        bsx.on('key', function(e)
            if e.reset then assert(e.virtual_key == 0); bsx.log('Lua keys reset'); return end
            assert(e.virtual_key == 116 and e.scan_code == 63 and e.modifiers == 1)
            assert(e.down and e['repeat'] and e.repeat_count == 2 and e.extended and not e.reset)
            bsx.log('copied key on FRAME')
        end)
        local ok, why = pcall(bsx.hotkey, 'ctrl++f5', function() end)
        assert(not ok and string.find(why, 'invalid hotkey', 1, true))
        ok, why = pcall(bsx.hotkey, 'ctrl+f5', function() end)
        assert(not ok and string.find(why, 'BSX.Hotkeys/1 unavailable', 1, true))
    )lua");
    Fake fake; Host host(fake.api, root); CHECK(host.start()); fake.frame(); on(host);
    bsx_key_event event{sizeof event, 116, 63, 1, 1, 1, 2, BSX_KEY_EXTENDED};
    std::thread producer([&] { fake.send(BSX_EVENT_KEY, &event); }); producer.join();
    event.virtual_key = 0; CHECK(!fake.logged("copied key on FRAME"));
    fake.frame(2); on(host); CHECK(fake.logged("copied key on FRAME"));
    event.virtual_key = 116;
    for (int i = 0; i < 300; ++i) fake.send(BSX_EVENT_KEY, &event);
    fake.frame(3); on(host); CHECK(fake.logged("Lua keys reset") && fake.logged("Lua key queue overflow"));
    {
        const auto iso_root = root / "iso";
        script(iso_root, "noisy", R"lua(
            bsx.on('save_loaded', function() end)
            bsx.on('key', function(e)
                if e.reset then bsx.log('NOISY_KEY_RESET')
                elseif e.virtual_key == 117 then bsx.log('NOISY_KEY_OK') end
            end)
        )lua");
        script(iso_root, "clean", R"lua(
            bsx.on('key', function(e)
                if e.reset then bsx.log('CLEAN_KEY_RESET')
                elseif e.virtual_key == 117 then bsx.log('CLEAN_KEY_OK') end
            end)
        )lua");
        Fake iso; Host iso_host(iso.api, iso_root);
        CHECK(iso_host.start()); iso.frame(); on(iso_host, 2);
        bsx_save_loaded_event loaded{sizeof loaded, 108, 1, 5, nullptr};
        for (int i = 0; i < 260; ++i) iso.send(BSX_EVENT_SAVE_LOADED, &loaded);
        bsx_key_event f6{sizeof f6, 117, 64, 0, 1, 0, 1, 0};
        iso.send(BSX_EVENT_KEY, &f6);
        iso.frame(2); on(iso_host, 2);
        CHECK(iso.logged("[noisy] Lua key queue overflow"));
        CHECK(iso.logged("NOISY_KEY_RESET") && !iso.logged("NOISY_KEY_OK"));
        CHECK(iso.logged("CLEAN_KEY_OK") && !iso.logged("CLEAN_KEY_RESET"));
    }
    const auto old_root = root / "old";
    script(old_root, "old", R"lua(
        local ok, why = pcall(bsx.on, 'key', function() end)
        assert(not ok and string.find(why, 'requires BSX API 3', 1, true))
        ok, why = pcall(bsx.hotkey, 'f5', function() end)
        assert(not ok and string.find(why, 'require BSX API 3', 1, true))
    )lua");
    Fake old; old.api.api_version = 2;
    Host old_host(old.api, old_root); CHECK(old_host.start()); old.frame(); on(old_host);
}
