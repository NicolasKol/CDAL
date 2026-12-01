# Patch step for SafetyHook v0.7.0 (FetchContent PATCH_COMMAND in CMakeLists.txt).
#
# While SafetyHook writes a hook, trap_threads() makes the target's page (and the
# trampoline's) non-executable, so another thread that runs into it faults and is moved.
# The thread writing the hook keeps running too: it returns through VirtualProtect's body
# in kernelbase.dll and NtProtectVirtualMemory in ntdll.dll, and takes C runtime locks. If
# the hooked function shares a page with that code, the writing thread faults on its own
# page and the trap handler resumes it on the same fault forever. SafetyHook only checks
# the first 0x20 bytes at &VirtualProtect, which in a DLL is kernel32's stub, not the body.
# Windows update KB5132061 (build 26100.9974) put kernelbase!Sleep on VirtualProtect's page,
# so hooking Sleep hung the game at start-up.
#
# The patch keeps both pages executable when either lies in one of those modules, as
# SafetyHook already does for a target inside the hooking module itself.
#
# Run as: cmake -DSAFETYHOOK_SOURCE=<source dir> -P safetyhook-system-pages.cmake
# It is idempotent, and it stops the build if SafetyHook's code has moved, so a SafetyHook
# update has to look at this again.

if(NOT SAFETYHOOK_SOURCE)
    message(FATAL_ERROR "safetyhook-system-pages.cmake: pass -DSAFETYHOOK_SOURCE=<dir>")
endif()
set(file "${SAFETYHOOK_SOURCE}/src/os.windows.cpp")
file(READ "${file}" text)
string(REPLACE "\r\n" "\n" text "${text}")  # git may check it out with CRLF

set(marker "CDAL patch: system pages")
string(FIND "${text}" "${marker}" already)
if(already EQUAL -1)
    set(helper_anchor [=[static std::mutex virtual_protect_mutex;]=])
    set(helper [=[// CDAL patch: system pages (cmake/safetyhook-system-pages.cmake in CDAL).
// Modules whose code the hooking thread itself runs while trap_threads() has a page
// non-executable: VirtualProtect's body (kernelbase.dll, behind kernel32's stub),
// NtProtectVirtualMemory and the exception dispatcher (ntdll.dll), and the C and C++
// runtimes. A page in one of them must stay executable while it is written.
static bool cdal_runs_while_trapping(void* allocation_base) {
    static const wchar_t* const names[] = {L"ntdll.dll", L"kernelbase.dll", L"kernel32.dll", L"ucrtbase.dll",
        L"ucrtbased.dll", L"vcruntime140.dll", L"vcruntime140d.dll", L"vcruntime140_1.dll", L"vcruntime140_1d.dll",
        L"msvcp140.dll", L"msvcp140d.dll", L"msvcrt.dll"};

    if (allocation_base == nullptr) {
        return false;
    }

    for (auto* name : names) {
        auto* module = GetModuleHandleW(name);

        if (module != nullptr && reinterpret_cast<void*>(module) == allocation_base) {
            return true;
        }
    }

    return false;
}

static std::mutex virtual_protect_mutex;]=])

    set(check_anchor [=[    if (!(from_page_end < vp_start || vp_end < from_page_start)) {
        new_protect = PAGE_EXECUTE_READWRITE;
    }
]=])
    set(check [=[    if (!(from_page_end < vp_start || vp_end < from_page_start)) {
        new_protect = PAGE_EXECUTE_READWRITE;
    }

    // CDAL patch: system pages. &VirtualProtect above is kernel32's stub; the body that runs
    // is elsewhere, so check the modules themselves, for the target and the trampoline.
    if (cdal_runs_while_trapping(from_mbi.AllocationBase) || cdal_runs_while_trapping(to_mbi.AllocationBase)) {
        new_protect = PAGE_EXECUTE_READWRITE;
    }
]=])

    foreach(anchor IN ITEMS helper_anchor check_anchor)
        string(FIND "${text}" "${${anchor}}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "safetyhook-system-pages.cmake: ${file} no longer has the code this patch changes "
                                "(${anchor}). SafetyHook was updated: check trap_threads() and update the patch.")
        endif()
    endforeach()

    string(REPLACE "${helper_anchor}" "${helper}" text "${text}")
    string(REPLACE "${check_anchor}" "${check}" text "${text}")
endif()

set(crt_anchor [=[L"vcruntime140.dll", L"vcruntime140_1.dll", L"msvcp140.dll"};]=])
string(FIND "${text}" "${crt_anchor}" crt_old)
if(NOT crt_old EQUAL -1)
    string(REPLACE "${crt_anchor}" [=[L"ucrtbased.dll",
        L"vcruntime140.dll", L"vcruntime140d.dll", L"vcruntime140_1.dll", L"vcruntime140_1d.dll",
        L"msvcp140.dll", L"msvcp140d.dll", L"msvcrt.dll"};]=] text "${text}")
endif()

set(trap_marker "CDAL patch: trap reuse cleanup")
string(FIND "${text}" "${trap_marker}" trap_already)
if(trap_already EQUAL -1)
    set(trap_anchor [=[        m_traps.insert_or_assign(from, std::move(info));]=])
    string(FIND "${text}" "${trap_anchor}" trap_at)
    if(trap_at EQUAL -1)
        message(FATAL_ERROR "safetyhook-system-pages.cmake: ${file} no longer has add_trap anchor.")
    endif()
    string(REPLACE "${trap_anchor}" [=[        // CDAL patch: trap reuse cleanup. Evict stale traps overlapping either endpoint (e.g. reused trampolines).
        for (auto it = m_traps.begin(); it != m_traps.end();) {
            const auto& e = it->second;
            const bool overlap_from = from < e.from + e.len && e.from < from + len;
            const bool overlap_to = to < e.from + e.len && e.from < to + len;
            if (overlap_from || overlap_to) {
                it = m_traps.erase(it);
            } else {
                ++it;
            }
        }
        m_traps.insert_or_assign(from, std::move(info));]=] text "${text}")
endif()

file(WRITE "${file}" "${text}")
message(STATUS "SafetyHook: applied CDAL patches to ${file}")
