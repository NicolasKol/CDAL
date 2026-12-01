// Exercise the actual request observers through a notify thunk and a fake native site.
#include "../src/event_sanity.hpp"
#include "../src/loader.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #c); ++failures; } } while (0)
static unsigned native_calls = 0;
std::uint64_t BSX_MSABI fake_site(std::uint64_t, std::uint64_t, std::uint64_t bucket,
                                std::uint64_t index, std::uint64_t tag) {
    ++native_calls;
    return bucket * 10000 + index * 100 + tag;
}
struct Seen { unsigned calls = 0; bsx_equip_event equipment{}; bsx_save_load_event save{}; };
void observe(uint32_t event, const void* data, void* user) {
    auto& seen = *static_cast<Seen*>(user); ++seen.calls;
    if (event == BSX_EVENT_EQUIP || event == BSX_EVENT_UNEQUIP) seen.equipment = *static_cast<const bsx_equip_event*>(data);
    if (event == BSX_EVENT_SAVE_LOAD) seen.save = *static_cast<const bsx_save_load_event*>(data);
}
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path scratch = argv[1];
    std::filesystem::create_directories(scratch);
    bsx::Config config;
    config.plugin_dir = scratch / "no-plugins"; config.log_path = scratch / "bsx.log";
    config.enable_event = [](uint32_t) { return std::string(); };
    bsx::Loader loader(config); loader.run();
    bsx_plugin plugin;
    plugin.name = "sanity-fixture"; plugin.decided = true; plugin.state = BSX_PLUGIN_LOADED; plugin.ready = true;
    const auto site = reinterpret_cast<std::uintptr_t>(&fake_site);
    std::uintptr_t vtable[]{site}, wrong_vtable[]{site};
    struct Component { std::uintptr_t* vtable; } good{vtable}, bad{wrong_vtable};
    bsx::EventContext context{&loader, reinterpret_cast<std::uintptr_t>(vtable)};
    CHECK(bsx::event_site_error(BSX_EVENT_EQUIP, site, context.equipment_vtable).empty());
    CHECK(!bsx::event_site_error(BSX_EVENT_EQUIP, site, 0).empty());
    CHECK(!bsx::event_site_error(BSX_EVENT_EQUIP, site, 1).empty());
    CHECK(!bsx::event_site_error(BSX_EVENT_FRAME, reinterpret_cast<std::uintptr_t>(&good), 0).empty());
    CHECK(!bsx::event_site_error(BSX_EVENT_FRAME, 0, 0).empty());
    Seen equip, unequip, save, frame;
    CHECK(loader.subscribe(&plugin, BSX_EVENT_EQUIP, observe, &equip) == BSX_OK);
    CHECK(loader.subscribe(&plugin, BSX_EVENT_UNEQUIP, observe, &unequip) == BSX_OK);
    CHECK(loader.subscribe(&plugin, BSX_EVENT_SAVE_LOAD, observe, &save) == BSX_OK);
    CHECK(loader.subscribe(&plugin, BSX_EVENT_FRAME, observe, &frame) == BSX_OK);
    void* original = reinterpret_cast<void*>(&fake_site);
    auto* thunk = bsx::make_notify_thunk(bsx::on_equip, &context, &original);
    using Site = std::uint64_t(BSX_MSABI*)(std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t);
    auto call = reinterpret_cast<Site>(thunk);
    CHECK(call != nullptr);
    if (!call) return 1;
    CHECK(call(reinterpret_cast<std::uint64_t>(&good), 0, 2, 3, 4) == 20304);
    CHECK(equip.calls == 1 && equip.equipment.equipment == &good && equip.equipment.bucket == 2 &&
          equip.equipment.index == 3 && equip.equipment.tag == 4);
    CHECK(call(reinterpret_cast<std::uint64_t>(&bad), 0, 5, 6, 7) == 50607);
    CHECK(equip.calls == 1 && loader.event_enabled(BSX_EVENT_EQUIP)); // one unexpected receiver is skipped
    CHECK(call(reinterpret_cast<std::uint64_t>(&good), 0, 8, 9, 10) == 80910);
    CHECK(equip.calls == 2 && equip.equipment.tag == 10); // and an expected one resets the run
    for (unsigned i = 0; i + 1 < bsx::ReceiverCheck::kLimit; ++i) call(reinterpret_cast<std::uint64_t>(&bad), 0, 1, 1, 1);
    CHECK(equip.calls == 2 && loader.event_enabled(BSX_EVENT_EQUIP));
    CHECK(call(reinterpret_cast<std::uint64_t>(&bad), 0, 5, 6, 7) == 50607);
    CHECK(equip.calls == 2 && !loader.event_enabled(BSX_EVENT_EQUIP)); // a full run switches the event off
    CHECK(call(reinterpret_cast<std::uint64_t>(&good), 0, 8, 9, 10) == 80910);
    CHECK(equip.calls == 2 && native_calls == 4 + bsx::ReceiverCheck::kLimit); // never the game's original
    CHECK(loader.subscribe(&plugin, BSX_EVENT_EQUIP, observe, &equip) == BSX_E_UNAVAILABLE);
    loader.send(BSX_EVENT_EQUIP, nullptr);
    CHECK(equip.calls == 2);
    std::uint64_t args[10]{reinterpret_cast<std::uint64_t>(&good), 0, 9, 3};
    bsx::on_unequip(&context, args);
    CHECK(unequip.calls == 1 && unequip.equipment.tag == 9 && unequip.equipment.bucket == 0xffff);
    args[0] = 1; // an unreadable pointer must be caught by the observer, without a plugin fault
    bsx::on_unequip(&context, args);
    CHECK(unequip.calls == 1 && loader.event_enabled(BSX_EVENT_UNEQUIP));
    std::uint64_t key = 0x12345678;
    args[2] = reinterpret_cast<std::uint64_t>(&key);
    bsx::on_save_load(&context, args);
    CHECK(save.calls == 1 && save.save.key == key && save.save.argument == 3);
    args[2] = 1;
    bsx::on_save_load(&context, args);
    CHECK(save.calls == 1 && !loader.event_enabled(BSX_EVENT_SAVE_LOAD));
    loader.send(BSX_EVENT_FRAME, nullptr);
    CHECK(frame.calls == 1 && !plugin.callbacks_off);
    loader.flush_log();
    std::ifstream f(config.log_path);
    const std::string log{std::istreambuf_iterator<char>(f), {}};
    const auto skipped = log.find("event 4: skipped a call: equipment vtable");
    CHECK(skipped != std::string::npos && log.find("event 4: skipped a call", skipped + 1) == std::string::npos);
    const auto first = log.find("event 4 (EQUIP) switched off: sanity check failed: equipment vtable");
    CHECK(first != std::string::npos && log.find("event 4 (EQUIP) switched off", first + 1) == std::string::npos);
    CHECK(log.find("event 5 (UNEQUIP) switched off") == std::string::npos);
    CHECK(log.find("event 3 (SAVE_LOAD) switched off: sanity check failed: save key") != std::string::npos);
    if (!failures) std::puts("BSX sanity passed: fake hook preserves native call, unexpected receivers are skipped, a run of them or an unreadable save key disables only that event, one diagnostic, later subscribe refused");
    return failures ? 1 : 0;
}
