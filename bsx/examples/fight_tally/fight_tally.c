/* Fight Tally: a sample BSX plugin written the way a mod author outside CDAL would write one.
 *
 * It counts the hits, deaths and revives BSX observes, keeps the counts with each save, and logs
 * them when you press a hotkey (Ctrl+Alt+T by default). It reads the game only through BSX events
 * and never changes the game. Each of its three features switches itself off on its own, with one
 * log line that says why, and the others keep working:
 *
 *   combat tally   needs [BSX] CombatEvents on (the default) and a game build whose database
 *                  has the combat IDs checked;
 *   hotkey report  needs BSX's hotkey service (API 3, [BSX] Keys=1, the default);
 *   per-save data  needs [BSX] CoSave=1 (and WorldReady on, the default); without it the counts start again at
 *                  every save load and live only until the game closes.
 *
 * Every callback below runs on the game's frame thread, one at a time, so the counts need no lock.
 *
 * Build it on its own against the SDK (see CMakeLists.txt and bsx/FIRST_PLUGIN.md), or as
 * part of the CDAL CMake project on Windows (target fight_tally). Install: copy fight_tally.dll
 * and, if you want other settings, fight_tally.dll.ini to <game>/bin64/BSX/plugins. */
#include <bsx/bsx.h>
#include <bsx/hotkeys.h>
#include <cdal/cdal.h>

#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* No CDAL IDs: the plugin only uses BSX events. A plugin that reads or hooks the game lists
 * every ID it can't run without here, and BSX then loads it only when they all resolve. */
static const bsx_plugin_info info = {
    sizeof(bsx_plugin_info), BSX_API_VERSION, "Fight Tally", "1.0.0", "Example author",
    NULL, 0,   /* CDAL ids */
    NULL,      /* plugins it requires */
    NULL,      /* plugins to load first if they are installed */
    0,         /* flags: a normal-phase plugin */
    3,         /* min_api_version: hotkeys, combat events and co-save came with API 3 */
};

/* What is kept with each save. version lets a later release read older saves. */
typedef struct tally {
    uint32_t version;
    uint32_t hits, deaths, revives;
} tally;
enum { TALLY_VERSION = 1 };

static const bsx_interface* bsx;
static tally counts;
static int combat_on, report_on, per_save_on;
static bsx_cosave_handle cosave_handle;
static unsigned waiting_frames; /* frames left for co-save data after a SAVE_LOADED */
static uint32_t last_death_key; /* not kept with the save: keys only last for one session */

static void say(bsx_log_level level, const char* text) { bsx->log(bsx->self, level, text); }

static void reset(void) {
    last_death_key = 0;
    memset(&counts, 0, sizeof counts);
    counts.version = TALLY_VERSION;
}

static void report(const char* why) {
    char msg[200];
    snprintf(msg, sizeof msg, "%s: %u hits, %u deaths, %u revives since %s", why, (unsigned)counts.hits,
             (unsigned)counts.deaths, (unsigned)counts.revives,
             per_save_on ? "this save was started (kept with the save)" : "the last save load");
    say(BSX_LOG_INFO, msg);
    if (last_death_key) {
        snprintf(msg, sizeof msg, "last death: actor key %u", (unsigned)last_death_key);
        say(BSX_LOG_INFO, msg);
    }
    snprintf(msg, sizeof msg, "%u hits, %u deaths, %u revives", (unsigned)counts.hits, (unsigned)counts.deaths,
             (unsigned)counts.revives);
    bsx->set_status(bsx->self, msg);
}

/* --- Feature 1: the combat tally ------------------------------------------------------------- */

/* Copy what you need from an event payload: it is only valid during the callback. Read a field
 * only when struct_size covers it, so a later BSX with a longer payload keeps working. */
static void on_hit(uint32_t event, const void* data, void* user) {
    (void)event, (void)data, (void)user;
    counts.hits++;
}
static void on_death(uint32_t event, const void* data, void* user) {
    const bsx_death_event* e = (const bsx_death_event*)data;
    (void)event, (void)user;
    counts.deaths++;
    if (e->struct_size >= offsetof(bsx_death_event, actor_key) + sizeof e->actor_key) last_death_key = e->actor_key;
}
static void on_revive(uint32_t event, const void* data, void* user) {
    (void)event, (void)data, (void)user;
    counts.revives++;
}

static void start_combat(void) {
    static const struct { uint32_t event; bsx_event_fn fn; } events[] = {
        {BSX_EVENT_HIT, on_hit}, {BSX_EVENT_DEATH, on_death}, {BSX_EVENT_REVIVE, on_revive}};
    char msg[200];
    size_t i;
    for (i = 0; i < sizeof events / sizeof events[0]; i++) {
        bsx_result r = bsx->subscribe(bsx->self, events[i].event, events[i].fn, NULL);
        if (r != BSX_OK) {
            /* All three or none: undo the ones that worked, so the counts never mislead. */
            while (i-- > 0) bsx->unsubscribe(bsx->self, events[i].event, events[i].fn);
            snprintf(msg, sizeof msg,
                     "combat tally off (BSX result %d): bsx.log says "
                     "why if it is already set",
                     (int)r);
            say(BSX_LOG_WARN, msg);
            return;
        }
    }
    combat_on = 1;
}

/* --- Feature 2: the hotkey report ------------------------------------------------------------ */

static void on_report_key(uint32_t event, const void* data, void* user) {
    (void)event, (void)data, (void)user;
    report("tally");
}

static void start_report(void) {
    const bsx_hotkeys_service_v1* keys = (const bsx_hotkeys_service_v1*)bsx->get_service(BSX_HOTKEYS_SERVICE);
    /* Settings come from fight_tally.dll.ini next to the DLL; missing keys use these defaults. */
    const int32_t vk = bsx->config_int(bsx->self, "Report", "Key", 0x54);           /* T */
    const int32_t mods = bsx->config_int(bsx->self, "Report", "Modifiers", 3);      /* Ctrl+Alt */
    uint64_t token = 0;
    bsx_result r;
    char msg[160];
    /* A service is a struct of function pointers: check its size before you use a field. */
    if (!keys || keys->struct_size < sizeof *keys || !keys->register_key) {
        say(BSX_LOG_WARN, "hotkey report off: this BSX has no hotkey service");
        return;
    }
    r = keys->register_key(bsx->self, (uint32_t)vk, (uint32_t)mods, on_report_key, NULL, NULL, &token);
    if (r != BSX_OK) {
        snprintf(msg, sizeof msg, "hotkey report off: key %d with modifiers %d refused (BSX result %d)", (int)vk,
                 (int)mods, (int)r);
        say(BSX_LOG_WARN, msg);
        return;
    }
    report_on = 1;
}

/* --- Feature 3: per-save data ---------------------------------------------------------------- */

static int on_cosave_save(void* user, bsx_cosave_writer* writer) {
    (void)user;
    return writer->write(writer->context, &counts, sizeof counts) == BSX_OK;
}

static void on_cosave_load(void* user, const bsx_cosave_reader* reader) {
    tally loaded;
    (void)user;
    waiting_frames = 0;
    /* Data from disk is not trusted: check status, size and version before you use it. */
    if (reader->status == BSX_COSAVE_PRESENT && reader->size == sizeof loaded) {
        memcpy(&loaded, reader->bytes, sizeof loaded);
        if (loaded.version == TALLY_VERSION) {
            counts = loaded;
            report("save loaded");
            return;
        }
    }
    reset(); /* a new save, an older save without our data, or data we can't read */
    if (reader->status != BSX_COSAVE_PENDING) report("save loaded");
}

/* With co-save: a load whose save co-save did not see (for example one BSX could not match to a
   slot) gets no load callback. Start again then too, so old counts never carry over silently. */
static void on_save_loaded_cosave(uint32_t event, const void* data, void* user) {
    (void)event, (void)data, (void)user;
    waiting_frames = 600; /* about 10 s at 60 fps; the co-save callback normally comes a few frames later */
}
static void on_frame(uint32_t event, const void* data, void* user) {
    (void)event, (void)data, (void)user;
    if (waiting_frames && !--waiting_frames) {
        reset();
        report("save loaded without co-save data");
    }
}

/* Without co-save: start again at every save load. */
static void on_save_loaded(uint32_t event, const void* data, void* user) {
    (void)event, (void)data, (void)user;
    reset();
    report("save loaded");
}

static void start_per_save(void) {
    static const bsx_cosave_callbacks callbacks = {sizeof(bsx_cosave_callbacks), on_cosave_save, on_cosave_load, NULL};
    const bsx_cosave_service_v1* service = (const bsx_cosave_service_v1*)bsx->get_service(BSX_COSAVE_SERVICE);
    char msg[160];
    bsx_result r = BSX_E_UNAVAILABLE;
    if (service && service->struct_size >= sizeof *service && service->register_data)
        r = service->register_data(bsx->self, "tally", &callbacks, &cosave_handle);
    if (r == BSX_OK) {
        per_save_on = 1;
        /* Optional: without these two, a load co-save did not see keeps the previous counts. */
        if (bsx->subscribe(bsx->self, BSX_EVENT_FRAME, on_frame, NULL) == BSX_OK &&
            bsx->subscribe(bsx->self, BSX_EVENT_SAVE_LOADED, on_save_loaded_cosave, NULL) != BSX_OK)
            bsx->unsubscribe(bsx->self, BSX_EVENT_FRAME, on_frame);
        return;
    }
    if (service)
        snprintf(msg, sizeof msg, "per-save data off (BSX result %d); counts start again at each save load", (int)r);
    else
        snprintf(msg, sizeof msg, "per-save data off: set [BSX] CoSave=1 in BSX/bsx.ini; counts "
                                  "start again at each save load");
    say(BSX_LOG_WARN, msg);
    if (bsx->subscribe(bsx->self, BSX_EVENT_SAVE_LOADED, on_save_loaded, NULL) != BSX_OK)
        say(BSX_LOG_WARN, "no SAVE_LOADED event either: counts run for the whole session");
}

/* --- Entry points ---------------------------------------------------------------------------- */

BSX_EXPORT const bsx_plugin_info* bsx_plugin_query(void) { return &info; }

BSX_EXPORT int bsx_plugin_load(const bsx_interface* iface) {
    char msg[200];
    bsx = iface;
    reset();
    start_combat();
    start_report();
    start_per_save();
    snprintf(msg, sizeof msg, "Fight Tally 1.0.0 on BSX %s, game build %s: combat tally %s, hotkey report %s, "
             "per-save data %s", iface->bsx_version, cdal_build_name(), combat_on ? "on" : "off",
             report_on ? "on" : "off", per_save_on ? "on" : "off");
    say(BSX_LOG_INFO, msg);
    /* Returning 0 would mark the plugin failed. Keep running with what works: the log says what is off. */
    return 1;
}
