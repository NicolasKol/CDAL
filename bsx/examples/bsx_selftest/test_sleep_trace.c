/* Real CDAL hooks on synthetic native sleep control flow, never game code.
 * SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cdal/hooks.h>
#include <cdal/ids.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static ULONGLONG WINAPI fixture_clock(void);
static const char* fixture_build(void);
static int fixture_matched(void);
static int fixture_supports(uint32_t, int);
static cdal_result fixture_value(uint32_t, uint64_t*);
static cdal_result fixture_require(const uint32_t*, uint32_t, char*, size_t);
static uintptr_t fixture_address(uint32_t);
static cdal_result fixture_function(uint32_t, void*, void**, const cdal_hook_options*, cdal_hook_handle*);
static cdal_result fixture_mid(uint32_t, cdal_mid_fn, void*, const cdal_hook_options*, cdal_hook_handle*);
static HMODULE WINAPI fixture_module(LPCWSTR);
#define GetTickCount64 fixture_clock
#define cdal_build_name fixture_build
#define cdal_build_matched fixture_matched
#define cdal_build_supports fixture_supports
#define cdal_value fixture_value
#define cdal_require fixture_require
#define cdal_address fixture_address
#define cdal_hook_function_id fixture_function
#define cdal_hook_mid_id fixture_mid
#define GetModuleHandleW fixture_module
#include "bsx_selftest.c"
#undef GetTickCount64
#undef cdal_build_name
#undef cdal_build_matched
#undef cdal_build_supports
#undef cdal_value
#undef cdal_require
#undef cdal_address
#undef cdal_hook_function_id
#undef cdal_hook_mid_id
#undef GetModuleHandleW
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while(0)
static ULONGLONG now_ms;
static unsigned char* code;
static int stored = 1;
static const struct st_layout_row fixture_layout = {0x1000,0x1099,{0x4009,0x6009,0x8009}};
static int matched = 1, require_fail, required_calls, install_calls, fail_at = -1;
static const char* build_name = "1.0.0.3460";
static const char* supported_build = "1.0.0.3460";
static volatile LONG unlocks;
static DWORD incoming_error;
static ULONGLONG WINAPI fixture_clock(void) { return now_ms; }
static const char* fixture_build(void) { return build_name; }
static int fixture_matched(void) { return matched; }
static int fixture_supports(uint32_t id, int checked) { (void)id; (void)checked; return matched && stored; }
static cdal_result fixture_value(uint32_t id, uint64_t* out) {
    if (id != CDAL_ID_TimeWrap_CooldownSeconds) return CDAL_E_UNKNOWN_ID;
    *out = 0x1F8; return CDAL_OK;
}
static HMODULE WINAPI fixture_module(LPCWSTR name) { (void)name; return (HMODULE)code; }
static cdal_result fixture_require(const uint32_t* ids, uint32_t n, char* missing, size_t size) {
    ++required_calls;
    if (require_fail || n != 6 || ids[0] != CDAL_ID_TimeWrap_CheckCanTimeWrapCore ||
        ids[1] != CDAL_ID_TimeWrap_CooldownDecision || ids[2] != CDAL_ID_TimeWrap_ConditionCheckReturn) {
        snprintf(missing,size,"fixture_missing"); return CDAL_E_UNRESOLVED;
    }
    return CDAL_OK;
}
static uintptr_t fixture_address(uint32_t id) {
    if (id == CDAL_ID_TimeWrap_CheckCanTimeWrapCore) return (uintptr_t)code + fixture_layout.core;
    if (id == CDAL_ID_TimeWrap_CooldownDecision) return (uintptr_t)code + fixture_layout.decision;
    if (id == CDAL_ID_TimeWrap_ConditionCheckReturn) return (uintptr_t)code + fixture_layout.returns[0];
    if (id == CDAL_ID_TimeWrap_RequesterReturn) return (uintptr_t)code + fixture_layout.returns[1];
    if (id == CDAL_ID_TimeWrap_ReceiverReturn) return (uintptr_t)code + fixture_layout.returns[2];
    return 0;
}
static cdal_result fixture_function(uint32_t id, void* detour, void** original, const cdal_hook_options* owner, cdal_hook_handle* out) {
    if (install_calls++ == fail_at || owner->priority || strcmp(owner->owner,PLUGIN_NAME)) return CDAL_E_ARGS;
    return cdal_hook_function(fixture_address(id),detour,original,owner,out);
}
static cdal_result fixture_mid(uint32_t id, cdal_mid_fn fn, void* user, const cdal_hook_options* owner, cdal_hook_handle* out) {
    if (install_calls++ == fail_at || owner->priority || strcmp(owner->owner,PLUGIN_NAME)) return CDAL_E_ARGS;
    return cdal_hook_mid(fixture_address(id),fn,user,owner,out);
}
__declspec(noinline) static uint64_t fake_unlock(uintptr_t lock, uint64_t flag) {
    (void)lock;
    if ((uint8_t)flag != 1) abort();
    InterlockedIncrement(&unlocks); incoming_error = GetLastError(); SetLastError(4321);
    return 0xFEDCBA9876543200;
}
static void* lock_vtable[5];
static void** lock_object = lock_vtable;
static unsigned char component[0x210];
static void put64(unsigned offset, uint64_t value) { memcpy(component+offset,&value,8); }
static int make_code(void) {
    unsigned i;
    unsigned char* core;
    /* Preserve exact entry, comparison and unlock/return boundaries. The body
     * before the comparison is a synthetic field predicate and clock input. */
    const unsigned char entry[] = {0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0xd9,
        0x33,0xc0,0x80,0x79,0x10,0x00,0x0f,0x84,0x8f,0x00,0x00,0x00,
        0x48,0x8b,0x51,0x18,0x48,0x8b,0x41,0x20,0x48,0x89,0x44,0x24,0x50};
    const unsigned char tail[] = {0x48,0x3b,0x93,0xf8,0x01,0,0,0x48,0x8b,0x4c,0x24,0x50,0xb2,1,0x48,0x8b,1,0x73,0x10,
        0xff,0x50,0x20,0x32,0xc0,0x48,0x8b,0x5c,0x24,0x58,0x48,0x83,0xc4,0x40,0x5f,0xc3,
        0xff,0x50,0x20,0xb0,1,0x48,0x8b,0x5c,0x24,0x58,0x48,0x83,0xc4,0x40,0x5f,0xc3};
    code = VirtualAlloc(NULL,0x3000000,MEM_RESERVE,PAGE_EXECUTE_READWRITE);
    CHECK(code);
    st_layout = &fixture_layout;
    core = code + st_layout->core;
    CHECK(VirtualAlloc(code + (st_layout->core & ~(uintptr_t)0xfff),0x2000,MEM_COMMIT,PAGE_EXECUTE_READWRITE));
    memset(core,0x90,0xc5); memcpy(core,entry,sizeof entry); memcpy(core+0x92,tail,sizeof tail);
    for (i=0;i<3;++i) {
        unsigned char* pc = code + st_layout->returns[i];
        int32_t rel = (int32_t)(core-pc);
        CHECK(VirtualAlloc(code + ((st_layout->returns[i]-9) & ~(uintptr_t)0xfff),0x2000,MEM_COMMIT,PAGE_EXECUTE_READWRITE));
        memcpy(pc-9,"\x48\x83\xec\x28\xe8",5); memcpy(pc-4,&rel,4);
        memcpy(pc,"\x48\x83\xc4\x28\xc3",5);
    }
    CHECK(FlushInstructionCache(GetCurrentProcess(),code,0x3000000));
    lock_vtable[4] = (void*)fake_unlock;
    put64(8,0x123456789ABCDEF0); put64(0x18,99); put64(0x20,(uintptr_t)&lock_object); put64(0x1f8,100);
    component[0x10] = 1;
    return 0;
}
static int gates(const char* plugins, const char* ini) {
    const char* off[] = {NULL,"0","yes","2","-1","1junk"};
    unsigned i;
    for(i=0;i<6;++i) {
        CHECK(WritePrivateProfileStringA("Selftest","SleepTrace",off[i],ini)); st_start(plugins);
        CHECK(!st_enabled && !required_calls && !install_calls && !cdal_hook_count());
    }
    CHECK(WritePrivateProfileStringA("Selftest","SleepTrace","1",ini));
    matched=0; st_start(plugins); CHECK(!required_calls && !install_calls);
    matched=1; stored=0; build_name="future-data"; st_start(plugins); CHECK(!install_calls); stored=1;
    build_name=supported_build; require_fail=1; st_start(plugins); CHECK(!st_enabled && !install_calls);
    require_fail=0;
    code[fixture_layout.decision]=0x90; st_start(plugins); CHECK(!st_enabled && !install_calls);
    code[fixture_layout.decision]=0x48;
    for (i=0;i<2;++i) {
        fail_at=(int)i; install_calls=0; st_start(plugins);
        CHECK(!st_enabled && install_calls==(int)i+1 && !cdal_hook_count() && !st_handles[0] && !st_handles[1]);
    }
    fail_at=-1; install_calls=0; st_start(plugins);
    CHECK(st_enabled && install_calls==2 && cdal_hook_count()==2);
    return 0;
}
static int forwarding(void) {
    unsigned i;
    st_core_fn volatile call;
    main_tid=GetCurrentThreadId(); st_frame_locked();
    for(i=0;i<3;++i) {
        ULONGLONG before = st_calls;
        call=(st_core_fn)(code+st_layout->returns[i]-9);
        SetLastError(1234); put64(0x18,99);
        CHECK(call((uintptr_t)component)==0xFEDCBA9876543200);
        CHECK(GetLastError()==4321 && incoming_error==1234 && st_calls==before+1);
        CHECK(st_threads[0].caller[i].cooldown==1);
        CHECK(st_queue[(st_head+st_size-1)%ST_QUEUE].return_pc==(uintptr_t)code+st_layout->returns[i]);
        put64(0x18,100); CHECK(call((uintptr_t)component)==0xFEDCBA9876543201);
        put64(0x18,101); CHECK(call((uintptr_t)component)==0xFEDCBA9876543201);
        CHECK(st_threads[0].caller[i].allowed==2);
        component[0x10]=0; CHECK(call((uintptr_t)component)==0); component[0x10]=1;
        CHECK(st_threads[0].caller[i].field_inferred==1 && st_threads[0].caller[i].sampled==2);
    }
    CHECK(unlocks==9 && !st_active);
    /* Full mid context byte preservation, including every XMM/flag/stack field. */
    {
        cdal_context ctx, before;
        st_call s={0};
        memset(&ctx,0xA5,sizeof ctx); ctx.rbx=(uintptr_t)component; ctx.rflags=0xAD7;
        before=ctx; s.component=ctx.rbx; st_active=&s;
        st_decision(&ctx,NULL);
        CHECK(!memcmp(&ctx,&before,sizeof ctx) && s.cf==1 && s.mids==1 && !s.mismatch);
        ctx.rbx=1; before=ctx; st_decision(&ctx,NULL);
        CHECK(!memcmp(&ctx,&before,sizeof ctx) && s.mismatch && s.mids==2);
        st_active=NULL; st_decision(&ctx,NULL); CHECK(!memcmp(&ctx,&before,sizeof ctx));
    }
    return 0;
}
static unsigned nested;
static uint64_t fake_nested(uintptr_t arg) {
    cdal_context ctx={0};
    if (!nested) { nested=1; if(st_core(arg)!=0) abort(); nested=0; }
    ctx.rbx=arg; ctx.rflags=1; ctx.rdx=99; st_decision(&ctx,NULL);
    return 0;
}
static uint64_t fake_fault(uintptr_t arg) {
    (void)arg; RaiseException(0xE0424242,0,0,NULL); return 0;
}
static DWORD WINAPI worker(LPVOID unused) {
    st_core_fn call=(st_core_fn)(code+st_layout->returns[2]-9);
    (void)unused; call((uintptr_t)component); return st_active ? 1 : 0;
}
int main(int argc, char** argv) {
    char plugins[2048],ini[2048],log[2048],text[65536];
    FILE* file; size_t bytes; unsigned i; HANDLE thread; DWORD status;
    st_core_fn saved;
    CHECK(argc==2 || argc==3);
    if (argc==3) supported_build=build_name=argv[2];
    CreateDirectoryA(argv[1],NULL);
    snprintf(plugins,sizeof plugins,"%s/plugins",argv[1]); CreateDirectoryA(plugins,NULL);
    snprintf(ini,sizeof ini,"%s/bsx_selftest.dll.ini",plugins);
    snprintf(log,sizeof log,"%s/sleep-trace.log",argv[1]);
    logfile=CreateFileA(log,FILE_APPEND_DATA,FILE_SHARE_READ,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    CHECK(logfile!=INVALID_HANDLE_VALUE && !make_code() && !gates(plugins,ini) && !forwarding());
    st_flush_locked();
    saved=st_original; st_original=fake_nested; now_ms=1000;
    CHECK(st_core((uintptr_t)component)==0 && !st_active);
    CHECK(st_threads[0].caller[3].cooldown==2);
    st_original=fake_fault;
    __try { st_core(1); CHECK(0); }
    __except(GetExceptionCode()==0xE0424242 ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {}
    CHECK(!st_active && st_threads[0].caller[3].abnormal==1 && st_threads[0].caller[3].unreadable==1);
    st_original=saved;
    thread=CreateThread(NULL,0,worker,NULL,0,NULL);
    CHECK(thread && WaitForSingleObject(thread,10000)==WAIT_OBJECT_0 && GetExitCodeThread(thread,&status) && !status);
    CloseHandle(thread); CHECK(st_threads[1].tid && st_threads[1].tid!=main_tid);
    /* Queue saturation is visible; counters keep accumulating after suppression. */
    for(i=0;i<40;++i) {
        st_core_fn call=(st_core_fn)(code+st_layout->returns[0]-9);
        now_ms+=1000; call((uintptr_t)component); call((uintptr_t)component);
    }
    CHECK(st_size==ST_QUEUE && st_dropped>0);
    st_flush_locked(); CHECK(!st_size);
    st_summary_locked(9999); CHECK(!st_last_summary);
    st_summary_locked(10000); CHECK(st_last_summary==10000);
    st_summary_locked(19999); CHECK(st_last_summary==10000);
    st_summary_locked(now_ms); CHECK(st_last_summary==now_ms);
    for(i=0;i<ST_THREADS;++i) st_threads[i].tid=main_tid+i+1;
    { st_call s={0}; st_begin(&s,1,0); CHECK(s.thread==ST_THREADS); s.returned=1; st_end(&s); }
    st_flush_locked(); st_summary_locked(now_ms+10000);
    InterlockedExchange(&st_enabled,0);
    CHECK(cdal_unhook(st_handles[1])==CDAL_OK && cdal_unhook(st_handles[0])==CDAL_OK && !cdal_hook_count());
    CloseHandle(logfile); logfile=INVALID_HANDLE_VALUE;
    CHECK(!fopen_s(&file,log,"rb")); bytes=fread(text,1,sizeof text-1,file); fclose(file); text[bytes]=0;
    CHECK(strstr(text,"cause=cooldown") && strstr(text,"main=no") && strstr(text,"tid=0 overflow=1"));
    CHECK(strstr(text,"hooks=2 ids=580,581,582") && strstr(text,"site_mismatch") && !write_errors);
    /* Retained CDAL trampolines target this allocation until process exit. */
    puts("sleep trace: real function/mid hooks, below/equal/above/field-false paths, caller identity and full result forwarding passed");
    puts("sleep trace: default-off, rollback, context preservation, TLS nesting/SEH, threads, budget, queue overflow and summaries passed");
    return 0;
}
