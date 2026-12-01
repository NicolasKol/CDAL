/* Opt-in sleep observations; included by bsx_selftest.c. No policy or game writes.
 * SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0 */
#ifndef BSX_SELFTEST_SLEEP_TRACE_H
#define BSX_SELFTEST_SLEEP_TRACE_H
#include <cdal/hooks.h>
#if defined(_MSC_VER)
#include <intrin.h>
#endif

enum { ST_CALLERS = 4, ST_THREADS = 32, ST_QUEUE = 64, ST_STACK = 8 };
static const char* const st_names[] = {"condition", "requester", "receiver", "unknown"};
/* Stored ID addresses classify callers; the preceding calls are witnessed again. */
static struct st_layout_row {
    uintptr_t core, decision, returns[3];
} st_layout_data;
static const struct st_layout_row* st_layout;
static uintptr_t st_base;
static volatile LONG st_enabled;
static volatile LONG64 st_epoch;
static SRWLOCK st_lock = SRWLOCK_INIT;
static ULONGLONG st_calls, st_sequence, st_last_summary, st_second = ~(ULONGLONG)0, st_dropped;
static unsigned st_lines[ST_CALLERS], st_head, st_size;
static DWORD st_frame_tid;
typedef struct st_count {
    ULONGLONG calls, finished, sampled, cooldown, field_inferred, allowed, unknown, abnormal, unreadable;
} st_count;
typedef struct st_thread { DWORD tid; st_count caller[ST_CALLERS]; } st_thread;
static st_thread st_threads[ST_THREADS + 1];
typedef struct st_call {
    struct st_call* parent_token; /* TLS only; never placed in the queue. */
    ULONGLONG call, parent, entry_ms, ms, epoch, end_epoch;
    DWORD tid, frame_tid;
    unsigned caller, thread, sample, returned, unreadable, mids, mismatch, cf, depth;
    uintptr_t component, owner, return_pc, seconds, stack[ST_STACK];
    uint64_t result;
} st_call;
static st_call st_queue[ST_QUEUE];
#if defined(_MSC_VER)
__declspec(thread) static st_call* st_active;
#else
static __thread st_call* st_active;
#endif

static int st_ini_enabled(const char* plugin_dir) {
    wchar_t path[4096], value[32];
#ifdef BSX_SELFTEST_EARLY
    const wchar_t suffix[] = L"\\bsx_selftest_early.dll.ini";
#else
    const wchar_t suffix[] = L"\\bsx_selftest.dll.ini";
#endif
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, plugin_dir, -1, path, 4096);
    if (!n || (size_t)n + wcslen(suffix) > 4096) return 0;
    memcpy(path + n - 1, suffix, sizeof suffix);
    GetPrivateProfileStringW(L"Selftest", L"SleepTrace", L"0", value, 32, path);
    return wcscmp(value, L"1") == 0;
}
static unsigned st_caller(uintptr_t pc) {
    unsigned i;
    if (st_layout && pc >= st_base)
        for (i = 0; i < 3; ++i) if (pc - st_base == st_layout->returns[i]) return i;
    return 3;
}
static int st_allow_locked(unsigned caller, ULONGLONG ms) {
    if (ms / 1000 != st_second) {
        st_second = ms / 1000; memset(st_lines, 0, sizeof st_lines);
    }
    if (st_lines[caller] >= 2) return 0;
    ++st_lines[caller]; return 1;
}
static void st_begin(st_call* s, uintptr_t component, uintptr_t pc) {
    unsigned i;
    s->component = component; s->return_pc = pc; s->caller = st_caller(pc);
    s->tid = GetCurrentThreadId();
    s->epoch = (ULONGLONG)InterlockedCompareExchange64(&st_epoch, 0, 0);
    s->parent_token = st_active; s->parent = st_active ? st_active->call : 0;
    /* Only the core's checked owner member, not an actor walk or cached player. */
    s->unreadable = !rt_read(&s->owner, component, 8, sizeof s->owner);
    AcquireSRWLockExclusive(&st_lock);
    /* Take the budget timestamp under this lock: delayed concurrent entries
     * cannot reset an old second and overspend its allowance. */
    s->entry_ms = GetTickCount64() - load_tick;
    s->frame_tid = st_frame_tid; s->call = ++st_calls;
    for (i = 0; i < ST_THREADS; ++i) {
        if (!st_threads[i].tid) st_threads[i].tid = s->tid;
        if (st_threads[i].tid == s->tid) break;
    }
    s->thread = i; ++st_threads[i].caller[s->caller].calls;
    s->sample = st_allow_locked(s->caller, s->entry_ms);
    ReleaseSRWLockExclusive(&st_lock);
    /* OS unwinder, bounded, sampled; no guessed native stack/pointer walk. */
    if (s->sample) s->depth = CaptureStackBackTrace(1, ST_STACK, (void**)s->stack, NULL);
    st_active = s;
}
/* No APIs, locks, allocation, game reads or logging under the native read lock.
 * In particular, do not edit context, including CF or any resume/stack field. */
static void st_decision(cdal_context* ctx, void* user) {
    st_call* s = st_active;
    (void)user;
    if (!s) return;
    ++s->mids;
    if (ctx->rbx != s->component) s->mismatch = 1;
    s->cf = (unsigned)(ctx->rflags & 1); s->seconds = ctx->rdx;
}
static const char* st_cause(const st_call* s) {
    if (!s->returned) return "abnormal";
    if (s->mismatch || s->mids > 1 || (uint8_t)s->result > 1) return "unknown";
    if (s->mids == 1) {
        if (s->cf && !(uint8_t)s->result) return "cooldown";
        if (!s->cf && (uint8_t)s->result) return "allowed";
        return "unknown"; /* A later hook may have changed flags/result. */
    }
    return (uint8_t)s->result ? "unknown" : "field_time_inferred";
}
static void st_end(st_call* s) {
    st_count* c;
    const char* cause = st_cause(s);
    st_active = s->parent_token;
    s->ms = GetTickCount64() - load_tick;
    s->end_epoch = (ULONGLONG)InterlockedCompareExchange64(&st_epoch, 0, 0);
    AcquireSRWLockExclusive(&st_lock);
    c = &st_threads[s->thread].caller[s->caller]; ++c->finished;
    c->unreadable += s->unreadable != 0;
    if (!strcmp(cause, "cooldown")) ++c->cooldown;
    else if (!strcmp(cause, "allowed")) ++c->allowed;
    else if (!strcmp(cause, "field_time_inferred")) ++c->field_inferred;
    else if (!strcmp(cause, "abnormal")) ++c->abnormal;
    else ++c->unknown;
    if (s->sample) {
        if (st_size == ST_QUEUE) ++st_dropped;
        else {
            st_call* out = &st_queue[(st_head + st_size++) % ST_QUEUE];
            *out = *s; out->parent_token = NULL; ++c->sampled;
        }
    }
    ReleaseSRWLockExclusive(&st_lock);
}
/* Resolve copied PCs only during the logger's drain, never in the mid hook.
 * A temporary module reference prevents a concurrent unload during name lookup. */
static void st_pc(char* out, size_t size, uintptr_t pc) {
    HMODULE module = NULL;
    char path[512], *name;
    if (!pc || !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCSTR)pc, &module)) {
        snprintf(out, size, "unknown+0x%llX", (unsigned long long)pc); return;
    }
    if (!GetModuleFileNameA(module, path, sizeof path)) strcpy_s(path, sizeof path, "unknown_module");
    path[sizeof path - 1] = 0;
    name = strrchr(path, '\\'); name = name ? name + 1 : path;
    { char* p; for (p = name; *p; ++p) if (*p <= ' ' || *p == ',' || *p == '=') *p = '_'; }
    snprintf(out, size, "%s+0x%llX", name, (unsigned long long)(pc - (uintptr_t)module));
    FreeLibrary(module);
}
/* Called with log_lock; hooks never acquire log_lock. */
static void st_flush_locked(void) {
    st_call s;
    char line[4096], pc[600], stack[1200], frame[600];
    unsigned i, truncated;
    if (!st_enabled) return;
    for (;;) {
        AcquireSRWLockExclusive(&st_lock);
        if (!st_size) { ReleaseSRWLockExclusive(&st_lock); break; }
        s = st_queue[st_head]; st_head = (st_head + 1) % ST_QUEUE; --st_size;
        ReleaseSRWLockExclusive(&st_lock);
        st_pc(pc, sizeof pc, s.return_pc); stack[0] = 0; truncated = 0;
        for (i = 0; i < s.depth; ++i) {
            size_t used = strlen(stack);
            st_pc(frame, sizeof frame, s.stack[i]);
            if ((size_t)snprintf(stack + used, sizeof stack - used, "%s%s", i ? "," : "", frame) >= sizeof stack - used) {
                truncated = 1; break;
            }
        }
        snprintf(line, sizeof line,
            "SLEEP_TRACE seq=%llu call=%llu parent=%llu ms=%llu entry_ms=%llu tid=%lu main=%s main_tid=%lu"
            " caller=%s pc=%s component=0x%llX owner=0x%llX unreadable=%u epoch=%llu end_epoch=%llu"
            " returned=%u result=0x%llX result_al=%u mids=%u mismatch=%u cf=%u seconds=%llu"
            " field_time=%s cause=%s stack_truncated=%u stack=%s\n",
            ++st_sequence, s.call, s.parent, s.ms, s.entry_ms, (unsigned long)s.tid,
            s.frame_tid ? (s.tid == s.frame_tid ? "yes" : "no") : "unknown", (unsigned long)s.frame_tid,
            st_names[s.caller], pc, (unsigned long long)s.component, (unsigned long long)s.owner,
            s.unreadable, s.epoch, s.end_epoch, s.returned, (unsigned long long)s.result, (unsigned)(uint8_t)s.result,
            s.mids, s.mismatch, s.cf, (unsigned long long)s.seconds,
            s.mids == 1 && !s.mismatch ? "pass" : "not_observed", st_cause(&s), truncated, s.depth ? stack : "unknown");
        write_record(line, (DWORD)strlen(line));
    }
}
static void st_frame_locked(void) {
    char line[160];
    int first = 0;
    if (!st_enabled) return;
    AcquireSRWLockExclusive(&st_lock);
    if (!st_frame_tid) {
        st_frame_tid = main_tid; first = 1;
        snprintf(line, sizeof line, "SLEEP_TRACE_FRAME seq=%llu ms=%llu tid=%lu\n",
                 ++st_sequence, GetTickCount64() - load_tick, (unsigned long)main_tid);
    }
    ReleaseSRWLockExclusive(&st_lock);
    if (first) write_record(line, (DWORD)strlen(line));
}
static void st_summary_locked(ULONGLONG ms) {
    unsigned t, e;
    char line[512];
    st_thread snapshot[ST_THREADS + 1];
    ULONGLONG calls, dropped;
    DWORD frame_tid;
    if (!st_enabled || ms - st_last_summary < 10000) return;
    st_last_summary = ms;
    AcquireSRWLockExclusive(&st_lock);
    memcpy(snapshot, st_threads, sizeof snapshot); calls = st_calls; dropped = st_dropped; frame_tid = st_frame_tid;
    ReleaseSRWLockExclusive(&st_lock);
    snprintf(line, sizeof line, "SLEEP_TRACE_TICK seq=%llu ms=%llu calls=%llu main_tid=%lu dropped=%llu write_errors=%llu\n",
        ++st_sequence, ms, calls, (unsigned long)frame_tid, dropped,
        (ULONGLONG)InterlockedCompareExchange64(&write_errors, 0, 0));
    write_record(line, (DWORD)strlen(line));
    for (t = 0; t <= ST_THREADS; ++t) for (e = 0; e < ST_CALLERS; ++e) {
        const st_count* c = &snapshot[t].caller[e];
        if (!c->calls) continue;
        snprintf(line, sizeof line, "SLEEP_TRACE_SUMMARY seq=%llu ms=%llu tid=%lu overflow=%u caller=%s"
            " calls=%llu finished=%llu sampled=%llu cooldown=%llu field_inferred=%llu allowed=%llu"
            " unknown=%llu abnormal=%llu unreadable=%llu\n",
            ++st_sequence, ms, (unsigned long)snapshot[t].tid, t == ST_THREADS, st_names[e],
            c->calls,c->finished,c->sampled,c->cooldown,c->field_inferred,c->allowed,c->unknown,c->abnormal,c->unreadable);
        write_record(line, (DWORD)strlen(line));
    }
}
#if defined(CDAL_HAS_HOOKS) && defined(_MSC_VER)
typedef uint64_t (*st_core_fn)(uintptr_t);
static st_core_fn st_original;
static cdal_hook_handle st_handles[2];
__declspec(noinline) static uint64_t st_core(uintptr_t component) {
    DWORD incoming = GetLastError();
    st_call s = {0};
    uint64_t result;
    if (!st_enabled) return st_original(component);
    st_begin(&s, component, (uintptr_t)_ReturnAddress());
    SetLastError(incoming);
    __try { s.result = st_original(component); s.returned = 1; }
    __finally { DWORD native_error = GetLastError(); st_end(&s); SetLastError(native_error); }
    result = s.result;
    return result;
}
/* Read original bytes so another CDAL hook does not hide a changed native site.
 * All addresses here are metadata checks; the two installations use IDs. */
static int st_sites(void) {
    unsigned i;
    unsigned char bytes[17];
    int32_t displacement;
    uint64_t cooldown = 0;
    const unsigned char expected[] = {0x48,0x8b,0x4c,0x24,0x50,0xb2,0x01,0x48,0x8b,0x01,0x73,0x10};
    uintptr_t core = cdal_address(CDAL_ID_TimeWrap_CheckCanTimeWrapCore);
    if (!st_base || core != st_base + st_layout->core ||
        cdal_address(CDAL_ID_TimeWrap_CooldownDecision) != st_base + st_layout->decision ||
        cdal_address(CDAL_ID_TimeWrap_ConditionCheckReturn) != st_base + st_layout->returns[0]) return 0;
    if (cdal_read_original(st_base + st_layout->decision - 7, bytes, 7, NULL) != CDAL_OK ||
        memcmp(bytes, "\x48\x3b\x93", 3)) return 0;
    memcpy(&displacement, bytes + 3, 4);
    if (cdal_value(CDAL_ID_TimeWrap_CooldownSeconds, &cooldown) != CDAL_OK ||
        cooldown > 0x10000 || displacement < 0 || (uint64_t)displacement != cooldown) return 0;
    if (cdal_read_original(st_base + st_layout->decision, bytes, sizeof expected, NULL) != CDAL_OK ||
        memcmp(bytes, expected, sizeof expected)) return 0;
    for (i = 0; i < 3; ++i) {
        uintptr_t pc = st_base + st_layout->returns[i];
        if (cdal_read_original(pc - 5, bytes, 5, NULL) != CDAL_OK || bytes[0] != 0xe8) return 0;
        memcpy(&displacement, bytes + 1, 4);
        if (pc + (intptr_t)displacement != core) return 0;
    }
    return 1;
}
#endif
static void st_start(const char* plugin_dir) {
    char line[1024];
    if (!st_ini_enabled(plugin_dir)) {
        const char off[] = "SLEEP_TRACE_CONFIG enabled=0\n";
        write_record(off, (DWORD)(sizeof off - 1)); return;
    }
#if defined(CDAL_HAS_HOOKS) && defined(_MSC_VER)
    {
        const uint32_t needed[] = {CDAL_ID_TimeWrap_CheckCanTimeWrapCore, CDAL_ID_TimeWrap_CooldownDecision,
            CDAL_ID_TimeWrap_ConditionCheckReturn, CDAL_ID_TimeWrap_RequesterReturn,
            CDAL_ID_TimeWrap_ReceiverReturn, CDAL_ID_TimeWrap_CooldownSeconds};
        const cdal_hook_options owner = {sizeof owner, PLUGIN_NAME, 0};
        const char* build = cdal_build_name();
        char missing[512] = "";
        cdal_result result = CDAL_E_ARGS;
        unsigned i;
        st_layout = NULL;
        if (!cdal_build_matched()) {
            snprintf(line, sizeof line, "SLEEP_TRACE_CONFIG enabled=0 requested=1 build=%s reason=unchecked_layout\n", build);
            write_record(line, (DWORD)strlen(line)); return;
        }
        result = cdal_require(needed, (uint32_t)(sizeof needed / sizeof *needed), missing, sizeof missing);
        for (i = 0; result == CDAL_OK && i < sizeof needed / sizeof *needed; ++i)
            if (!cdal_build_supports(needed[i], 0)) result = CDAL_E_ARGS;
        st_base = (uintptr_t)GetModuleHandleW(NULL);
        if (result == CDAL_OK) {
            uintptr_t* fields[] = {&st_layout_data.core, &st_layout_data.decision,
                &st_layout_data.returns[0], &st_layout_data.returns[1], &st_layout_data.returns[2]};
            for (i = 0; i < 5; ++i) {
                uintptr_t address = cdal_address(needed[i]);
                if (address < st_base) { result = CDAL_E_ARGS; break; }
                *fields[i] = address - st_base;
            }
            st_layout = &st_layout_data;
        }
        if (result == CDAL_OK && !st_sites()) { result = CDAL_E_ARGS; strcpy_s(missing, sizeof missing, "site_mismatch"); }
        /* Mid first. Before enabled publication both hooks are transparent. */
        if (result == CDAL_OK) result = cdal_hook_mid_id(needed[1], st_decision, NULL, &owner, &st_handles[0]);
        if (result == CDAL_OK) result = cdal_hook_function_id(needed[0], (void*)st_core, (void**)&st_original, &owner, &st_handles[1]);
        if (result != CDAL_OK) {
            snprintf(line, sizeof line, "SLEEP_TRACE_CONFIG enabled=0 requested=1 build=%s result=%d detail=%s\n",
                     build, (int)result, missing[0] ? missing : cdal_last_error());
            write_record(line, (DWORD)strlen(line));
            for (i = 2; i; --i) if (st_handles[i - 1]) {
                cdal_result removed = cdal_unhook(st_handles[i - 1]);
                if (removed == CDAL_OK) st_handles[i - 1] = 0;
                else {
                    snprintf(line, sizeof line, "SLEEP_TRACE_ERROR reason=unhook_failed result=%d\n", (int)removed);
                    write_record(line, (DWORD)strlen(line));
                }
            }
            return;
        }
        AcquireSRWLockExclusive(&log_lock);
        snprintf(line, sizeof line, "SLEEP_TRACE_CONFIG enabled=1 build=%s hooks=2 ids=580,581,582,772,773,774"
                 " lines_per_second=14 per_caller_second=2 summary_ms=10000 threads=32 queue=64 stack=8\n", build);
        write_record(line, (DWORD)strlen(line));
        InterlockedExchange(&st_enabled, 1);
        ReleaseSRWLockExclusive(&log_lock);
    }
#else
    strcpy_s(line, sizeof line, "SLEEP_TRACE_CONFIG enabled=0 requested=1 reason=hooks_or_msvc_not_built\n");
    write_record(line, (DWORD)strlen(line));
#endif
}
#endif
