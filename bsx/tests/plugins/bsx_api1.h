/* Frozen API 1 ABI fixture. Deliberately does not include the current bsx.h. */
#ifndef BSX_TEST_API1_H
#define BSX_TEST_API1_H
#include <stdint.h>
#if defined(_WIN32)
#define BSX_V1_EXPORT __declspec(dllexport)
#else
#define BSX_V1_EXPORT __attribute__((visibility("default")))
#endif
typedef struct bsx_v1_plugin bsx_v1_plugin;
typedef enum bsx_v1_result { BSX_V1_OK = 0, BSX_V1_ARGS = 1, BSX_V1_UNKNOWN = 2,
                             BSX_V1_NOT_FOUND = 3, BSX_V1_UNAVAILABLE = 4 } bsx_v1_result;
typedef enum bsx_v1_log_level { BSX_V1_DEBUG = 0, BSX_V1_INFO = 1,
                                BSX_V1_WARN = 2, BSX_V1_ERROR = 3 } bsx_v1_log_level;
typedef enum bsx_v1_plugin_state { BSX_V1_LOADED = 0, BSX_V1_DISABLED = 1,
                                   BSX_V1_FAILED = 2 } bsx_v1_plugin_state;
typedef void (*bsx_v1_event_fn)(uint32_t, const void*, void*);
typedef struct bsx_v1_plugin_info {
    uint32_t struct_size;
    uint32_t api_version;
    const char* name;
    const char* version;
    const char* author;
    const uint32_t* cdal_ids;
    uint32_t cdal_id_count;
    const char* const* requires_plugins;
    const char* const* load_after;
    uint32_t flags;
} bsx_v1_plugin_info;
typedef struct bsx_v1_plugin_status {
    uint32_t struct_size;
    const char* file;
    const char* name;
    const char* version;
    bsx_v1_plugin_state state;
    const char* reason;
} bsx_v1_plugin_status;
typedef struct bsx_v1_interface {
    uint32_t struct_size;
    uint32_t api_version;
    const char* bsx_version;
    bsx_v1_plugin* self;
    const char* plugin_dir_utf8;
    void (*log)(bsx_v1_plugin*, bsx_v1_log_level, const char*);
    bsx_v1_result (*subscribe)(bsx_v1_plugin*, uint32_t, bsx_v1_event_fn, void*);
    uint32_t (*plugin_count)(void);
    bsx_v1_result (*plugin_at)(uint32_t, bsx_v1_plugin_status*);
    int (*is_loaded)(const char*);
} bsx_v1_interface;
typedef struct bsx_v1_frame_event {
    uint32_t struct_size;
    uint64_t frame;
} bsx_v1_frame_event;
#endif
