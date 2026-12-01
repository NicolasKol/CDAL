#include "bsx_api1.h"
#include <stddef.h>
#include <string.h>

static bsx_v1_plugin_info info;
static const bsx_v1_interface* bsx;

BSX_V1_EXPORT const bsx_v1_plugin_info* bsx_plugin_query(void) {
    /* Poison tail padding: API 2 must not mistake it for min_api_version. */
    memset(&info, 0xA5, sizeof info);
    info.struct_size = sizeof info;
    info.api_version = 1;
    info.name = "FrozenAPI1";
    info.version = NULL;
    info.author = NULL;
    info.cdal_ids = NULL;
    info.cdal_id_count = 0;
    info.requires_plugins = NULL;
    info.load_after = NULL;
    info.flags = 0;
    return &info;
}

static void frame(uint32_t event, const void* data, void* user) {
    const bsx_v1_frame_event* e = (const bsx_v1_frame_event*)data;
    (void)user;
    if (event == 2 && e && e->struct_size == sizeof *e)
        bsx->log(bsx->self, BSX_V1_INFO, "API 1 frame delivered");
}

BSX_V1_EXPORT int bsx_plugin_load(const bsx_v1_interface* api) {
    bsx = api;
    return api->subscribe(api->self, 2, frame, NULL) == BSX_V1_OK;
}
