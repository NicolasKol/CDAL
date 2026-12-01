// SAVE_LOAD replay: a plugin that subscribes after a save load gets it once, flagged, at a later FRAME.
#include "../src/loader.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #c); ++failures; } } while (0)

namespace {
struct Seen {
    std::vector<bsx_save_load_event> loads;
};
void record(uint32_t event, const void* data, void* user) {
    if (event == BSX_EVENT_SAVE_LOAD) static_cast<Seen*>(user)->loads.push_back(*static_cast<const bsx_save_load_event*>(data));
}
void record_other(uint32_t event, const void* data, void* user) { record(event, data, user); }
void throwing(uint32_t, const void*, void*) { throw 1; }

void plugin(bsx_plugin& p, std::uint32_t api, bool ready = true) {
    p.name = "replay-fixture"; p.api_version = api; p.decided = true; p.state = BSX_PLUGIN_LOADED; p.ready = ready;
}
bsx_save_load_event load(std::uint64_t key, std::uint32_t argument) {
    return bsx_save_load_event{sizeof(bsx_save_load_event), key, argument, 0};
}
bool is(const bsx_save_load_event& e, std::uint64_t key, std::uint32_t argument, std::uint32_t flags) {
    return e.struct_size == sizeof e && e.key == key && e.argument == argument && e.flags == flags;
}
std::string read_file(const std::filesystem::path& path) {
    std::ifstream f(path); return {std::istreambuf_iterator<char>(f), {}};
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path scratch = argv[1];
    std::filesystem::create_directories(scratch);
    std::vector<std::uint32_t> enabled;
    bsx::Config config;
    config.plugin_dir = scratch / "no-plugins"; config.log_path = scratch / "replay.log";
    config.enable_event = [&](uint32_t event) { enabled.push_back(event); return std::string(); };
    config.early_events = {BSX_EVENT_SAVE_LOAD};
    const bsx_frame_event frame{sizeof frame, 1};
    {
        bsx::Loader loader(config);
        loader.run();
        CHECK(enabled.empty()); // no plugin could use a replay, so nothing is hooked early

        // No save load yet: subscribing queues nothing and doesn't need FRAME.
        bsx_plugin first; plugin(first, 2);
        Seen none;
        CHECK(loader.subscribe(&first, BSX_EVENT_SAVE_LOAD, record, &none) == BSX_OK);
        CHECK(enabled == std::vector<std::uint32_t>{BSX_EVENT_SAVE_LOAD});
        loader.send(BSX_EVENT_FRAME, &frame);
        CHECK(none.loads.empty());

        // A live load reaches the existing subscriber with no flag, and is remembered.
        const auto a = load(0xA, 1);
        loader.send(BSX_EVENT_SAVE_LOAD, &a);
        CHECK(none.loads.size() == 1 && is(none.loads[0], 0xA, 1, 0));

        // A late API 2 subscriber gets it once, at the next FRAME, flagged as a replay.
        bsx_plugin late; plugin(late, 2);
        Seen replayed;
        CHECK(loader.subscribe(&late, BSX_EVENT_SAVE_LOAD, record, &replayed) == BSX_OK);
        CHECK(replayed.loads.empty());
        CHECK(enabled.back() == BSX_EVENT_FRAME);
        loader.send(BSX_EVENT_FRAME, &frame);
        loader.send(BSX_EVENT_FRAME, &frame);
        CHECK(replayed.loads.size() == 1 && is(replayed.loads[0], 0xA, 1, BSX_EVENT_FLAG_REPLAYED));
        CHECK(none.loads.size() == 1); // the earlier subscriber gets no copy

        // The next live load reaches both, unflagged.
        const auto b = load(0xB, 2);
        loader.send(BSX_EVENT_SAVE_LOAD, &b);
        CHECK(replayed.loads.size() == 2 && is(replayed.loads[1], 0xB, 2, 0));
        CHECK(none.loads.size() == 2 && is(none.loads[1], 0xB, 2, 0));

        // A plugin built for API 1 never gets a replay.
        bsx_plugin old; plugin(old, 1);
        Seen api1;
        CHECK(loader.subscribe(&old, BSX_EVENT_SAVE_LOAD, record, &api1) == BSX_OK);
        loader.send(BSX_EVENT_FRAME, &frame);
        CHECK(api1.loads.empty());

        // A live load before the replay runs wins; the replay then doesn't repeat it.
        bsx_plugin raced; plugin(raced, 2);
        Seen live_first;
        CHECK(loader.subscribe(&raced, BSX_EVENT_SAVE_LOAD, record, &live_first) == BSX_OK);
        const auto c = load(0xC, 3);
        loader.send(BSX_EVENT_SAVE_LOAD, &c);
        loader.send(BSX_EVENT_FRAME, &frame);
        CHECK(live_first.loads.size() == 1 && is(live_first.loads[0], 0xC, 3, 0));

        // Unsubscribing before the FRAME cancels the replay.
        bsx_plugin gone; plugin(gone, 2);
        Seen cancelled;
        CHECK(loader.subscribe(&gone, BSX_EVENT_SAVE_LOAD, record, &cancelled) == BSX_OK);
        CHECK(loader.unsubscribe(&gone, BSX_EVENT_SAVE_LOAD, record) == BSX_OK);
        loader.send(BSX_EVENT_FRAME, &frame);
        CHECK(cancelled.loads.empty());

        // A plugin still loading misses the live load, then gets the newest load once it is ready.
        bsx_plugin loading; plugin(loading, 2, false);
        Seen waited;
        CHECK(loader.subscribe(&loading, BSX_EVENT_SAVE_LOAD, record, &waited) == BSX_OK);
        const auto d = load(0xD, 4);
        loader.send(BSX_EVENT_SAVE_LOAD, &d);
        loader.send(BSX_EVENT_FRAME, &frame);
        CHECK(waited.loads.empty());
        loading.ready = true;
        loader.send(BSX_EVENT_FRAME, &frame);
        loader.send(BSX_EVENT_FRAME, &frame);
        CHECK(waited.loads.size() == 1 && is(waited.loads[0], 0xD, 4, BSX_EVENT_FLAG_REPLAYED));

        // Each subscription has its own replay: two callbacks of one plugin both get it.
        bsx_plugin twice; plugin(twice, 2);
        Seen both;
        CHECK(loader.subscribe(&twice, BSX_EVENT_SAVE_LOAD, record, &both) == BSX_OK);
        CHECK(loader.subscribe(&twice, BSX_EVENT_SAVE_LOAD, record_other, &both) == BSX_OK);
        loader.send(BSX_EVENT_FRAME, &frame);
        CHECK(both.loads.size() == 2);

        // A replayed callback that throws switches its plugin off, like a live one.
        bsx_plugin bad; plugin(bad, 2);
        CHECK(loader.subscribe(&bad, BSX_EVENT_SAVE_LOAD, throwing, nullptr) == BSX_OK);
        loader.send(BSX_EVENT_FRAME, &frame);
        CHECK(bad.callbacks_off.load());

        // Once SAVE_LOAD is switched off, a queued replay is dropped.
        bsx_plugin after; plugin(after, 2);
        Seen off;
        CHECK(loader.subscribe(&after, BSX_EVENT_SAVE_LOAD, record, &off) == BSX_OK);
        loader.disable_event(BSX_EVENT_SAVE_LOAD, "test");
        loader.send(BSX_EVENT_FRAME, &frame);
        CHECK(off.loads.empty());
        loader.flush_log();
        CHECK(read_file(config.log_path).find("a replayed callback for event 3 threw a C++ exception") != std::string::npos);
    }

    // No FRAME hook: the subscription still works, the replay is skipped with a log line.
    config.log_path = scratch / "no-frame.log";
    config.enable_event = [](uint32_t event) {
        return event == BSX_EVENT_FRAME ? std::string("no FRAME hook") : std::string();
    };
    {
        bsx::Loader loader(config);
        loader.run();
        const auto a = load(0xA, 1);
        loader.send(BSX_EVENT_SAVE_LOAD, &a);
        bsx_plugin late; plugin(late, 2);
        Seen seen;
        CHECK(loader.subscribe(&late, BSX_EVENT_SAVE_LOAD, record, &seen) == BSX_OK);
        loader.flush_log();
        CHECK(read_file(config.log_path).find("the last save load is not replayed: no FRAME event") != std::string::npos);
    }
    if (!failures) std::printf("BSX SAVE_LOAD replay passed\n");
    return failures ? 1 : 0;
}
