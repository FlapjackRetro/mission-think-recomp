#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "native32.h"
#include "recomp_trace.h"
#include "window.h"

#define GAME_BASE  0x00400000u
#define GAME_ENTRY 0x00401000u
#define GAME_WINMAIN 0x004AE287u  /* Borland startup descriptor at 0x004D102C, offset 0x18 */
#define AFTER_CAPACITY_CHECKS 0x0041D170u  /* Called only after both startup size checks succeed. */

/* Mission compares dwAvailVirtual with 6,000,000 using a signed branch.
 * A large-address-aware Win32 host can have more than 2 GiB available. */
static void WINAPI game_memory_status(LPMEMORYSTATUS status) {
    GlobalMemoryStatus(status);
    if (status->dwAvailVirtual > INT32_MAX) status->dwAvailVirtual = INT32_MAX;
}

/* The Borland disk-space routine multiplies all three factors in 32 bits
 * before the game's signed 10 MiB check. Preserve the real cluster size. */
static BOOL WINAPI game_disk_space(LPCSTR root, LPDWORD sectors, LPDWORD bytes,
                                   LPDWORD available, LPDWORD total) {
    DWORD s, b, free_clusters, all_clusters;
    if (!GetDiskFreeSpaceA(root, &s, &b, &free_clusters, &all_clusters)) return FALSE;
    ULONGLONG cluster_size = (ULONGLONG)s * b;
    DWORD limit = cluster_size ? (DWORD)(INT32_MAX / cluster_size) : 0;
    if (sectors) *sectors = s;
    if (bytes) *bytes = b;
    if (available) *available = min(free_clusters, limit);
    if (total) *total = min(all_clusters, limit);
    return TRUE;
}

static DWORD WINAPI game_profile(LPCSTR section, LPCSTR key, LPCSTR fallback,
                                 LPSTR result, DWORD size, LPCSTR file) {
    if (file && !_stricmp(file, "tlcapps.ini")) file = ".\\tlc.ini";
    if (file && !_stricmp(file, "SSMWINCD.INI")) file = ".\\SSMWINCD.INI";
    return GetPrivateProfileStringA(section, key, fallback, result, size, file);
}

static uint32_t stop_at_entry;
static void startup_trace(uint32_t va) {
    if (va == GAME_ENTRY) fprintf(stderr, "[mission] Entered translated PE entry %08X\n", va);
    if (va == GAME_WINMAIN) {
        fprintf(stderr, "[mission] Entered translated WinMain %08X\n", va);
    }
    if (va == stop_at_entry) {
        recomp_trace_flush();
        ExitProcess(0);
    }
}

recomp_func_t recomp_lookup_manual(uint32_t va) {
    (void)va;
    return NULL;
}

static DWORD WINAPI run_game(void *unused) {
    (void)unused;
    native32_call_guest(GAME_ENTRY, 0, NULL);
    return 0;
}

int main(int argc, char **argv) {
    char dir[MAX_PATH];
    DWORD length = GetModuleFileNameA(NULL, dir, sizeof dir);
    if (!length || length >= sizeof dir) return 1;
    char *slash = strrchr(dir, '\\');
    if (!slash) return 1;
    *slash = '\0';
    if (!SetCurrentDirectoryA(dir) || !SetDllDirectoryA(dir)) return 1;
    const char *exe = "SSMWIN32.EXE";
    if (GetFileAttributesA(exe) == INVALID_FILE_ATTRIBUTES) {
        fprintf(stderr, "Missing original SSMWIN32.EXE beside the host.\n");
        return 1;
    }

    native32_hold_image(exe, GAME_BASE);
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--verify-startup")) {
            stop_at_entry = GAME_WINMAIN;
            continue;
        }
        if (!strcmp(argv[i], "--verify-capacity")) {
            stop_at_entry = AFTER_CAPACITY_CHECKS;
            continue;
        }
        int consumed = recomp_trace_arg(argc, argv, i);
        if (!consumed) {
            recomp_trace_help();
            return 1;
        }
        i += consumed - 1;
    }
    native32_init();
    SetProcessDPIAware();
    recomp_trace_extra = startup_trace;
    if (!native32_map(exe, GAME_BASE)) {
        fprintf(stderr, "Could not map SSMWIN32.EXE at 0x%08X\n", GAME_BASE);
        return 2;
    }
    native32_redirect("GlobalMemoryStatus", game_memory_status);
    native32_redirect("GetDiskFreeSpaceA", game_disk_space);
    native32_redirect("GetPrivateProfileStringA", game_profile);
    mission_window_init();
    int missing = native32_bind(GAME_BASE, NULL, 0);
    if (missing) {
        fprintf(stderr, "%d unresolved imports\n", missing);
        return 2;
    }
    fprintf(stderr, "[mission] Imports bound. Calling translated entry 0x%08X\n", GAME_ENTRY);
    HANDLE guest = CreateThread(NULL, 64u << 20, run_game, NULL,
                                STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!guest) return 3;
    DWORD code = 3;
    if (WaitForSingleObject(guest, INFINITE) == WAIT_OBJECT_0)
        GetExitCodeThread(guest, &code);
    CloseHandle(guest);
    return (int)code;
}
