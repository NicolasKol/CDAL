// CDAL.CrashTest.asi: breaks the game on purpose, inside a hook placed through CDAL, to test
// crash notes (CDAL/crash-<time>-<pid>.txt) and hang notes (CDAL/hang-<time>-<pid>.txt) in the
// game. Never ship it to players.
//
// It puts a mid hook on Game::Update (id 33, once per frame) owned by "CDAL Crash Test", and
// DelaySeconds after the hook (CDAL.CrashTest.ini next to the .asi, default 60) does what Mode
// says, inside that hook:
//   Mode=crash     reads address 0 (the default). The crash note names CDAL.CrashTest.asi.
//   Mode=deadlock  waits for a lock another thread of this mod holds and never lets go.
//   Mode=spin      loops for ever.
//   Mode=exit      ends the game with ExitProcess(0), as a mod that closes the game silently would.
//   Mode=terminate ends it with TerminateProcess on itself (exit code 0), skipping DLL shutdown, as the
//                  game's own Exit does (PF-024): the exit note then says "through TerminateProcess".
// Steps: docs/maintainers/MAINTAINING.md, "Testing crash notes in game" and "Testing hang notes in game".
// Build: part of the CDAL CMake project on Windows (target cdal_crashtest).
#include <windows.h>

#include <cdal/cdal.hpp>  // built with CDAL_SHARED: addresses come from cdal.dll
#include <cdal/hooks.hpp>
#include <cdal/ids.hpp>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <string>

namespace {

namespace ids = cdal::ids;

wchar_t g_dir[MAX_PATH];  // folder of this .asi
cdal::hooks::MidHook g_frame;
std::atomic<ULONGLONG> g_crash_at{0};
enum class Mode { Crash, Deadlock, Spin, Exit, Terminate };
Mode g_mode = Mode::Crash;
CRITICAL_SECTION g_lock;
volatile std::uint64_t g_spins = 0;

void log(const char* fmt, ...) {
    wchar_t path[MAX_PATH + 32];
    _snwprintf_s(path, _countof(path), _TRUNCATE, L"%ls\\CDAL.CrashTest.log", g_dir);
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"a") || !f) return;
    va_list args;
    va_start(args, fmt);
    std::vfprintf(f, fmt, args);
    va_end(args);
    std::fputc('\n', f);
    std::fclose(f);
}

// Its own function, never inlined, so the crash address is inside this module.
__declspec(noinline) void crash_now() {
    volatile int* volatile p = nullptr;
    *p = 1;
}

// Holds g_lock for good: the hook then waits for it on the game's thread.
DWORD WINAPI hold_lock(LPVOID) {
    ::EnterCriticalSection(&g_lock);
    HANDLE never = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
    for (;;) ::WaitForSingleObject(never, INFINITE);
}

__declspec(noinline) void spin_step(std::uint64_t i) { g_spins = g_spins * 6364136223846793005ull + i; }

__declspec(noinline) void break_now() {
    switch (g_mode) {
        case Mode::Deadlock:
            ::EnterCriticalSection(&g_lock);  // never returns
            break;
        case Mode::Spin:
            for (std::uint64_t i = 0;; ++i) spin_step(i);
        case Mode::Exit:
            ::ExitProcess(0);
        case Mode::Terminate:
            ::TerminateProcess(::GetCurrentProcess(), 0);
            g_spins = 0;  // not a tail call: this frame stays on the stack
            break;
        default:
            crash_now();
    }
}

DWORD WINAPI run(LPVOID) {
    ::Sleep(20000);  // let the game unpack; never hook inside DllMain

    wchar_t ini[MAX_PATH + 32];
    _snwprintf_s(ini, _countof(ini), _TRUNCATE, L"%ls\\CDAL.CrashTest.ini", g_dir);
    const UINT delay = ::GetPrivateProfileIntW(L"CrashTest", L"DelaySeconds", 60, ini);
    wchar_t mode[32] = L"";
    ::GetPrivateProfileStringW(L"CrashTest", L"Mode", L"crash", mode, 32, ini);
    g_mode = _wcsicmp(mode, L"deadlock") == 0 ? Mode::Deadlock
             : _wcsicmp(mode, L"spin") == 0   ? Mode::Spin
             : _wcsicmp(mode, L"exit") == 0   ? Mode::Exit
             : _wcsicmp(mode, L"terminate") == 0 ? Mode::Terminate
                                              : Mode::Crash;
    const char* what = g_mode == Mode::Deadlock ? "deadlocks" : g_mode == Mode::Spin ? "loops for ever"
                       : g_mode == Mode::Exit || g_mode == Mode::Terminate ? "closes itself" : "crashes";
    if (g_mode == Mode::Deadlock) {
        ::InitializeCriticalSection(&g_lock);
        if (HANDLE t = ::CreateThread(nullptr, 0, hold_lock, nullptr, 0, nullptr)) ::CloseHandle(t);
    }

    if (!cdal::init()) {
        log("CDAL unavailable, no crash: %s", cdal::last_error().c_str());
        return 0;
    }
    std::string missing;
    if (!cdal::require({ids::Game::Update}, &missing)) {
        log("CDAL %s lacks Game::Update, no crash: %s", cdal::build().c_str(), missing.c_str());
        return 0;
    }
    std::string err;
    g_frame = cdal::hooks::MidHook::create(
        ids::Game::Update,
        [](cdal_context&) {
            const ULONGLONG at = g_crash_at.load(std::memory_order_relaxed);
            if (at && ::GetTickCount64() >= at) break_now();
        },
        {"CDAL Crash Test", 0}, &err);
    if (!g_frame) {
        log("hook on Game::Update refused, no crash: %s", err.c_str());
        return 0;
    }
    g_crash_at = ::GetTickCount64() + 1000ull * delay;
    log("CDAL %s: hooked Game::Update; the game %s on purpose in %u s. Then look for CDAL\\%s.", cdal::build().c_str(),
        what, delay,
        g_mode == Mode::Crash ? "crash-*.txt" : g_mode == Mode::Exit || g_mode == Mode::Terminate ? "exit-*.txt and session.json" : "hang-*.txt (after about 60 s)");
    return 0;
}

// ASI loaders also load every .asi into the game's crashpad_handler.exe: only start in the game.
bool in_game_process() {
    wchar_t path[MAX_PATH * 4];
    const DWORD n = ::GetModuleFileNameW(nullptr, path, MAX_PATH * 4);
    const wchar_t* name = path + n;
    while (name > path && name[-1] != L'\\' && name[-1] != L'/') --name;
    return ::CompareStringOrdinal(name, -1, L"CrimsonDesert.exe", -1, TRUE) == CSTR_EQUAL;
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH && in_game_process()) {
        ::DisableThreadLibraryCalls(module);
        const DWORD n = ::GetModuleFileNameW(module, g_dir, MAX_PATH);
        for (DWORD i = n; i > 0; --i)
            if (g_dir[i - 1] == L'\\' || g_dir[i - 1] == L'/') {
                g_dir[i - 1] = L'\0';
                break;
            }
        if (HANDLE t = ::CreateThread(nullptr, 0, run, nullptr, 0, nullptr)) ::CloseHandle(t);
    }
    return TRUE;
}
