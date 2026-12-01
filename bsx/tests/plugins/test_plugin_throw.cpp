// C++ test plugins whose code throws, built once per case with -DTP_CASE=n. BSX must catch the
// exception at its boundary instead of letting it unwind into the game.
#include <bsx/bsx.h>

#include <stdexcept>

#define CASE_THROWS 1        // "Throws": loads; its first frame callback throws, its second must not run
#define CASE_LOAD_THROWS 2   // "LoadThrows": bsx_plugin_load throws
#define CASE_QUERY_THROWS 3  // bsx_plugin_query throws

namespace {

const bsx_interface* bsx;

#if TP_CASE == CASE_THROWS
bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "Throws", nullptr, nullptr, nullptr, 0, nullptr, nullptr, 0};
#else
bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "LoadThrows", nullptr, nullptr, nullptr, 0, nullptr, nullptr, 0};
#endif

void throwing_frame(uint32_t, const void*, void*) {
    bsx->log(bsx->self, BSX_LOG_INFO, "frame, throwing");
    throw std::runtime_error("test");
}

void second_frame(uint32_t, const void*, void*) { bsx->log(bsx->self, BSX_LOG_INFO, "second frame callback"); }

}  // namespace

extern "C" {

BSX_EXPORT const bsx_plugin_info* bsx_plugin_query(void) {
#if TP_CASE == CASE_QUERY_THROWS
    throw std::runtime_error("test");
#else
    return &info;
#endif
}

BSX_EXPORT int bsx_plugin_load(const bsx_interface* iface) {
    bsx = iface;
#if TP_CASE == CASE_LOAD_THROWS
    throw std::runtime_error("test");
#else
    iface->subscribe(iface->self, BSX_EVENT_FRAME, throwing_frame, nullptr);
    iface->subscribe(iface->self, BSX_EVENT_FRAME, second_frame, nullptr);
    return 1;
#endif
}

}  // extern "C"
