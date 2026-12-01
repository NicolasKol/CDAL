// For test_hooks: a DLL that stands in for a mod. cdal_test_exit_now closes the game with
// ExitProcess, as a mod that closes it would; cdal_test_call_through calls back into the caller,
// as a mod's hook on the game's quit path would, so the game's own ExitProcess has this DLL on the
// stack without having called it.
#include <windows.h>

extern "C" __declspec(dllexport) __declspec(noinline) void cdal_test_exit_now(UINT code) {
    ::ExitProcess(code);
}

static volatile int g_after = 0;

extern "C" __declspec(dllexport) __declspec(noinline) void cdal_test_call_through(void (*fn)(UINT), UINT code) {
    fn(code);
    g_after = 1;  // not a tail call: this frame stays on the stack
}

// A mod that ends the game with TerminateProcess on itself, skipping DLL shutdown.
extern "C" __declspec(dllexport) __declspec(noinline) void cdal_test_terminate_now(UINT code) {
    ::TerminateProcess(::GetCurrentProcess(), code);
    g_after = 2;  // not a tail call: this frame stays on the stack
}
