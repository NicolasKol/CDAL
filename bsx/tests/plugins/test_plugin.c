/* One source for every test plugin. CMake builds it once per case with -DTP_CASE=n. */
#include <bsx/bsx.h>
#include <cdal/cdal.h>

#include <stdio.h>

#define CASE_CORE 1          /* "Core": needs CDAL ids 1 and 4, logs, subscribes */
#define CASE_UI 2            /* "UI": requires Core; its file sorts before Core's */
#define CASE_LATE 3          /* "Late": load_after UI and a plugin that isn't installed */
#define CASE_NEEDS_MISSING 4 /* needs CDAL id 6, which has no value in the fixture */
#define CASE_NEEDS_ABSENT 5  /* requires a plugin that isn't installed */
#define CASE_NEEDS_OFF 6     /* requires NeedsMissing, which is disabled */
#define CASE_CYCLE_A 7       /* CycleA and CycleB each load after the other */
#define CASE_CYCLE_B 8
#define CASE_FUTURE 9        /* built for a newer BSX API */
#define CASE_DUPLICATE 10    /* also named "Core" */
#define CASE_FAILS 11        /* subscribes, then returns 0 from bsx_plugin_load */
#define CASE_NOT_PLUGIN 12   /* no BSX exports */
#define CASE_OPT_OUT 13      /* bsx_plugin_query returns NULL */
#define CASE_OLD_HEADER 14   /* bsx_plugin_info from a header that ended at author */
#define CASE_EARLY 15        /* "Early": loads in the early phase */
#define CASE_EARLY_BAD 16    /* "EarlyNeedsCore": early, but requires a plugin that loads late */
#define CASE_FUTURE_OK 17    /* also named "Future", for this API: requiring "Future" finds it */
#define CASE_NEEDS_FUTURE 18 /* "NeedsFuture": requires Future */
#define CASE_EARLY_X 19      /* "EarlyX": early, load_after NormalY, which loads in the other phase */
#define CASE_NORMAL_Y 20     /* "NormalY": requires EarlyX; not a cycle, the phases order them */

#if TP_CASE != CASE_NOT_PLUGIN

static const bsx_interface* bsx;

static void on_event(uint32_t event, const void* data, void* user) {
    char msg[128];
    (void)data;
    snprintf(msg, sizeof msg, "event %u, %u plugins, user %s", (unsigned)event, (unsigned)bsx->plugin_count(),
             (const char*)user);
    bsx->log(bsx->self, BSX_LOG_INFO, msg);
}

static void on_frame(uint32_t event, const void* data, void* user) {
    const bsx_frame_event* e = (const bsx_frame_event*)data;
    char msg[64];
    (void)event, (void)user;
    snprintf(msg, sizeof msg, "frame %llu", (unsigned long long)e->frame);
    bsx->log(bsx->self, BSX_LOG_INFO, msg);
}

static void on_completion(uint32_t event, const void* data, void* user) {
    char msg[192];
    (void)user;
    if (event == BSX_EVENT_SAVE_LOADED) {
        const bsx_save_loaded_event* e = (const bsx_save_loaded_event*)data;
        snprintf(msg, sizeof msg, "completion %u size %u generation %llu key %llu argument %u",
                 event, e->struct_size, (unsigned long long)e->generation, (unsigned long long)e->key, e->argument);
    } else {
        const bsx_equipment_applied_event* e = (const bsx_equipment_applied_event*)data;
        snprintf(msg, sizeof msg, "completion %u size %u generation %llu tag %u row %u word %llu count %lld cause %u",
                 event, e->struct_size, (unsigned long long)e->generation, e->tag, e->row,
                 (unsigned long long)e->item_word0, (long long)e->count, e->cause);
    }
    bsx->log(bsx->self, BSX_LOG_INFO, msg);
}

#if TP_CASE == CASE_CORE || TP_CASE == CASE_DUPLICATE
static const uint32_t ids[] = {1, 4};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "Core", "1.0.0", "tests", ids, 2, NULL, NULL};
#elif TP_CASE == CASE_UI
static const char* const req[] = {"Core", NULL};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "UI", "0.2", NULL, NULL, 0, req, NULL};
#elif TP_CASE == CASE_LATE
static const char* const after[] = {"NotInstalled", "UI", NULL};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "Late", NULL, NULL, NULL, 0, NULL, after};
#elif TP_CASE == CASE_NEEDS_MISSING
static const uint32_t ids[] = {1, 6};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "NeedsMissing", NULL, NULL, ids, 2, NULL, NULL};
#elif TP_CASE == CASE_NEEDS_ABSENT
static const char* const req[] = {"Nope", NULL};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "NeedsAbsent", NULL, NULL, NULL, 0, req, NULL};
#elif TP_CASE == CASE_NEEDS_OFF
static const char* const req[] = {"NeedsMissing", NULL};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "NeedsOff", NULL, NULL, NULL, 0, req, NULL};
#elif TP_CASE == CASE_CYCLE_A
static const char* const after[] = {"CycleB", NULL};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "CycleA", NULL, NULL, NULL, 0, NULL, after};
#elif TP_CASE == CASE_CYCLE_B
static const char* const after[] = {"CycleA", NULL};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "CycleB", NULL, NULL, NULL, 0, NULL, after};
#elif TP_CASE == CASE_FUTURE
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION + 1, "Future", NULL, NULL, NULL, 0, NULL, NULL};
#elif TP_CASE == CASE_FAILS
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "Fails", NULL, NULL, NULL, 0, NULL, NULL};
#elif TP_CASE == CASE_OLD_HEADER
/* Only the fields up to author; the rest of the struct must be ignored even if it holds garbage. */
static const char* const junk[] = {"Nope", NULL};
static bsx_plugin_info info = {offsetof(bsx_plugin_info, cdal_ids), 1, "Old", "0.0.1", NULL, NULL, 7, junk, junk};
#elif TP_CASE == CASE_EARLY
static const uint32_t ids[] = {4};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "Early", NULL, NULL, ids, 1, NULL, NULL, BSX_PLUGIN_EARLY};
#elif TP_CASE == CASE_FUTURE_OK
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "Future", NULL, NULL, NULL, 0, NULL, NULL};
#elif TP_CASE == CASE_NEEDS_FUTURE
static const char* const req[] = {"Future", NULL};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "NeedsFuture", NULL, NULL, NULL, 0, req, NULL};
#elif TP_CASE == CASE_EARLY_X
static const char* const after[] = {"NormalY", NULL};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "EarlyX", NULL, NULL, NULL, 0, NULL, after,
                               BSX_PLUGIN_EARLY};
#elif TP_CASE == CASE_NORMAL_Y
static const char* const req[] = {"EarlyX", NULL};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "NormalY", NULL, NULL, NULL, 0, req, NULL};
#elif TP_CASE == CASE_EARLY_BAD
static const char* const req[] = {"Core", NULL};
static bsx_plugin_info info = {sizeof info, BSX_API_VERSION, "EarlyNeedsCore", NULL, NULL, NULL, 0, req, NULL,
                               BSX_PLUGIN_EARLY};
#endif

BSX_EXPORT const bsx_plugin_info* bsx_plugin_query(void) {
#if TP_CASE == CASE_OPT_OUT
    return NULL;
#else
    return &info;
#endif
}

BSX_EXPORT int bsx_plugin_load(const bsx_interface* iface) {
    char msg[128];
    bsx = iface;
    snprintf(msg, sizeof msg, "loaded by BSX %s, Core loaded: %d", iface->bsx_version, iface->is_loaded("Core"));
    iface->log(iface->self, BSX_LOG_INFO, msg);
#if TP_CASE == CASE_CORE || TP_CASE == CASE_LATE
    {
        uint32_t event;
        for (event = BSX_EVENT_SAVE_LOADED; event <= BSX_EVENT_UNEQUIP_APPLIED; ++event) {
            snprintf(msg, sizeof msg, "API %u subscribe %u = %d", iface->api_version, event,
                     (int)iface->subscribe(iface->self, event, on_completion, NULL));
            iface->log(iface->self, BSX_LOG_INFO, msg);
        }
    }
#endif
#if TP_CASE == CASE_CORE
    /* Same cdal.dll as BSX: the address comes from the database BSX initialized. */
    snprintf(msg, sizeof msg, "Test::Direct %s, unknown event %d", cdal_address(4) ? "resolved" : "missing",
             (int)iface->subscribe(iface->self, 12345, on_event, NULL));
    iface->log(iface->self, BSX_LOG_INFO, msg);
    iface->subscribe(iface->self, BSX_EVENT_PLUGINS_LOADED, on_event, (void*)"core");
    {
        /* Frame first: the test sends a frame while the equip subscription is being made. */
        const int frame = (int)iface->subscribe(iface->self, BSX_EVENT_FRAME, on_frame, NULL);
        const int equip = (int)iface->subscribe(iface->self, BSX_EVENT_EQUIP, on_event, NULL);
        snprintf(msg, sizeof msg, "frame event %d, equip event %d", frame, equip);
        iface->log(iface->self, BSX_LOG_INFO, msg);
    }
#elif TP_CASE == CASE_FAILS
    iface->subscribe(iface->self, BSX_EVENT_PLUGINS_LOADED, on_event, (void*)"fails");
    iface->subscribe(iface->self, BSX_EVENT_SAVE_LOADED, on_completion, NULL);
    return 0;
#elif TP_CASE == CASE_LATE
    iface->subscribe(iface->self, BSX_EVENT_PLUGINS_LOADED, on_event, (void*)"late");
#elif TP_CASE == CASE_OLD_HEADER
    iface->subscribe(iface->self, BSX_EVENT_FRAME, on_frame, NULL);
#endif
    return 1;
}

#else
int not_a_bsx_plugin(void) { return 0; }
#endif
