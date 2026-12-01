// Fixture DLLs: an actual access violation, a healthy neighbour, and a load interruption.
#include <bsx/bsx.h>
#include <cstdlib>
#include <stdexcept>

namespace {
const bsx_interface* api;
int calls = 0;
#if TP_CASE == 1
const char* name = "Faulty";
#elif TP_CASE == 2
const char* name = "Healthy";
#else
const char* name = "Interrupted";
#endif
void fault() {
#if defined(_WIN32) && defined(_MSC_VER)
    *reinterpret_cast<volatile int*>(1) = 42;
#else
    throw std::runtime_error("portable C++ fixture; hardware SEH requires MSVC");
#endif
}
void deferred(void*) { fault(); }
void frame(uint32_t, const void*, void*) {
    ++calls;
#if TP_CASE == 1
    fault();
#endif
}
void forbidden(uint32_t, const void*, void*) { api->log(api->self, BSX_LOG_ERROR, "FAULTY SECOND CALLBACK RAN"); }
const bsx_plugin_info info{sizeof info, BSX_API_VERSION, name, "1", nullptr, nullptr, 0, nullptr, nullptr,
                          TP_CASE == 2 ? BSX_PLUGIN_EARLY : 0, 2};
}
extern "C" BSX_EXPORT const bsx_plugin_info* bsx_plugin_query() { return &info; }
extern "C" BSX_EXPORT int bsx_plugin_load(const bsx_interface* iface) {
    api = iface;
#if TP_CASE == 3
    if (api->config_int(api->self, "Test", "ExitDuringLoad", 0)) std::_Exit(86);
#endif
    api->register_service(api->self, name, const_cast<bsx_interface*>(api));
#if TP_CASE == 2
    api->register_service(api->self, "healthy-count", &calls);
    if (api->config_int(api->self, "Test", "FaultDeferred", 0)) api->defer(api->self, deferred, nullptr);
#endif
    api->subscribe(api->self, BSX_EVENT_FRAME, frame, nullptr);
#if TP_CASE == 1
    api->subscribe(api->self, BSX_EVENT_FRAME, forbidden, nullptr);
#endif
    return 1;
}
