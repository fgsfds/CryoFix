#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <d3d9.h>
#include <d3d10.h>
#define CRYOFIX_DX10
#include <limits.h>
#if !__has_include(<new>)
extern "C" void __cxa_pure_virtual() { abort(); }
inline void* operator new(size_t, void* p) noexcept { return p; }
#else
#include <new>
#endif
#include "identity.h"
#include "laa.h"
#include <dbghelp.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#define CRYOFIX_AUDIO

namespace {
using Factory = HRESULT (WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
Factory factory;
INIT_ONCE once = INIT_ONCE_STATIC_INIT;
wchar_t folder[MAX_PATH];
bool logging;
decltype(&MiniDumpWriteDump) writeDump;
LPTOP_LEVEL_EXCEPTION_FILTER previous;
LONG dumping;
DWORD memoryInterval;

void record(const char* message) {
    if (!logging) return;
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%lsCryoFix.log", folder);
    HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME t;
    GetSystemTime(&t);
    char line[512];
    int n = snprintf(line, sizeof line, "%04u-%02u-%02uT%02u:%02u:%02uZ [%lu] %s\r\n",
        t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, GetCurrentProcessId(), message);
    DWORD written;
    if (n > 0 && n < int(sizeof line)) WriteFile(file, line, n, &written, nullptr);
    CloseHandle(file);
}


// Called once from DirectInput8Create after loader initialization and recognition.
void applyLAAPatch(const wchar_t* exe, const wchar_t* ini, const char* hash) {
    laa::WaitForPreviousInstance();
    UINT mode = laa::PatchMode(GetPrivateProfileIntW(L"Compatibility", L"CheckLAAPatch", 1, ini));
    if (!mode || (strcmp(hash,steam) && strcmp(hash,steamUnpacked))) return;
    switch (laa::PerformLAAPatch(exe, mode == 1)) {
    case laa::PatchResult::Declined:
        if (!WritePrivateProfileStringW(L"Compatibility",L"CheckLAAPatch",L"0",ini))
            record("Cannot save CheckLAAPatch=0");
        break;
    case laa::PatchResult::Patched:
        record("LAA patch verified and installed, restarting");
        if (!laa::StartNewInstance(exe))
            laa::ShowError(L"Patched successfully. Restart Cryostasis through Steam.");
        ExitProcess(0);
    case laa::PatchResult::Failed:
        record("LAA patch failed");
        break;
    }
}

#include "dx10.h"
#include "audio.h"
#include "runtime.h"
#include "mouse.h"
bool rawEnabled;
void logMemory(bool scan) {
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof status;
    if (!GlobalMemoryStatusEx(&status)) return;
    constexpr ULONGLONG mib = 1024 * 1024;
    char line[192];
    snprintf(line, sizeof line, "Virtual address space: %llu MiB free of %llu MiB",
             status.ullAvailVirtual / mib, status.ullTotalVirtual / mib);
    if (scan) {
        // Use a wider cursor to stop at the 4 GiB boundary without wrapping.
        ULONGLONG cursor = 0;
        SIZE_T largest = 0;
        MEMORY_BASIC_INFORMATION region{};
        while (cursor < (1ull << 32) &&
               VirtualQuery(reinterpret_cast<void*>(uintptr_t(cursor)), &region, sizeof region)) {
            if (!region.RegionSize) break;
            if (region.State == MEM_FREE && region.RegionSize > largest) largest = region.RegionSize;
            cursor += region.RegionSize;
        }
        size_t n = strlen(line);
        snprintf(line + n, sizeof line - n, ", largest free region %llu MiB", largest / mib);
    }
    record(line);
}

LONG WINAPI onCrash(EXCEPTION_POINTERS* info) {
    if (InterlockedExchange(&dumping, 1)) return EXCEPTION_CONTINUE_SEARCH;
    if (logging) logMemory(false);
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%lsCryoFix-%lu-%llu.dmp", folder, GetCurrentProcessId(), GetTickCount64());
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    BOOL ok = FALSE;
    if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION ex{GetCurrentThreadId(), info, FALSE};
        ok = writeDump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal, &ex, nullptr, nullptr);
        CloseHandle(file);
    }
    char message[128];
    snprintf(message, sizeof message, "Exception 0x%08lx at %p, minidump %s",
             info->ExceptionRecord->ExceptionCode, info->ExceptionRecord->ExceptionAddress,
             ok ? "saved" : "failed");
    record(message);
    InterlockedExchange(&dumping, 0);
    return previous ? previous(info) : EXCEPTION_CONTINUE_SEARCH;
}

BOOL CALLBACK findWindow(HWND hwnd, LPARAM data) {
    DWORD pid;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId() && !GetWindow(hwnd, GW_OWNER) && IsWindowVisible(hwnd)) {
        wchar_t title[128]{};
        GetWindowTextW(hwnd, title, 128);
        if (_wcsnicmp(title, L"Cryostasis", 10) == 0 && !(GetWindowLongW(hwnd, GWL_STYLE) & WS_CHILD)) {
            *reinterpret_cast<HWND*>(data) = hwnd;
            return FALSE;
        }
    }
    return TRUE;
}

DWORD WINAPI inspectDisplay(void*) {
    HWND hwnd = nullptr;
    for (int i = 0; i < 60 && !hwnd; ++i) {
        Sleep(250);
        EnumWindows(findWindow, reinterpret_cast<LPARAM>(&hwnd));
    }
    if (!hwnd) { record("Game window not found"); return 0; }
    Sleep(1500);
    RECT client{}, outer{};
    DEVMODEW mode{};
    mode.dmSize = sizeof mode;
    if (!GetClientRect(hwnd, &client) || !GetWindowRect(hwnd, &outer) ||
        !EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode)) return 0;
    char message[192];
    snprintf(message, sizeof message, "Client %ldx%ld, window %ldx%ld at %ld,%ld, primary %lux%lu at %lu Hz, style 0x%08lx",
             client.right, client.bottom, outer.right - outer.left, outer.bottom - outer.top,
             outer.left, outer.top, mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency,
             (unsigned long)GetWindowLongW(hwnd, GWL_STYLE));
    record(message);
    record(GetModuleHandleW(L"PhysXLoader.dll") ? "PhysXLoader loaded" : "PhysXLoader not detected");
    logMemory(true);
    while (memoryInterval && IsWindow(hwnd)) {
        Sleep(memoryInterval);
        if (IsWindow(hwnd)) logMemory(true);
    }
    return 0;
}

BOOL CALLBACK initialize(PINIT_ONCE, PVOID, PVOID*) {
    // Delay all initialization until the first call outside the loader lock.
    wchar_t system[MAX_PATH];
    UINT size = GetSystemDirectoryW(system, MAX_PATH);
    if (!size || size > MAX_PATH - 16) return TRUE;
    wcscat(system, L"\\dinput8.dll");
    auto input = LoadLibraryExW(system, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (input) factory = reinterpret_cast<Factory>(GetProcAddress(input, "DirectInput8Create"));
    wchar_t exe[MAX_PATH];
    DWORD length = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!length || length >= MAX_PATH) return TRUE;
    auto name = wcsrchr(exe, L'\\');
    if (!name || _wcsicmp(name + 1, L"Cryostasis.exe") || name - exe > MAX_PATH - 64) return TRUE;
    wcsncpy(folder, exe, name - exe + 1);
    wchar_t ini[MAX_PATH];
    swprintf(ini, MAX_PATH, L"%lsCryoFix.ini", folder);
    logging = GetPrivateProfileIntW(L"Diagnostics", L"EnableLogging", 1, ini) == 1;
    record("CryoFix 0.6.9 x86");
    if (!bound) record("Runtime file overrides unavailable");
    char hash[65]{};
    bool known = fingerprint(exe, hash) && supported(hash);
    record(*hash ? hash : "SHA-256 unavailable");
    record(known ? "Steam build recognized" : "Unknown build, diagnostics only");
    if (known) applyLAAPatch(exe, ini, hash);
    rawEnabled = known && GetPrivateProfileIntW(L"Input", L"RawMouseInput", 1, ini) == 1;
    latency::enabled = GetPrivateProfileIntW(L"Input", L"LowLatencyMenu", 1, ini) == 1;
    menu::systemSpeed = GetPrivateProfileIntW(L"Input", L"UseSystemMenuSensitivity", 1, ini) == 1;
    UINT speed = GetPrivateProfileIntW(L"Input", L"MenuMouseSpeed", 100, ini);
    menu::speed = speed <= 400 ? int(speed) : 100;
    HMODULE pinned;
    if (rawEnabled && !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_PIN, folder, &pinned)) rawEnabled = false;
    if (known && !rawEnabled) record("Raw mouse disabled");
    if (known && logging) {
        record((laa::HasLargeAddressSpace() || laa::IsModuleLAA(GetModuleHandleW(nullptr)))
               ? "Large Address Aware enabled"
               : "Large Address Aware disabled");
        DWORD seconds = GetPrivateProfileIntW(L"Diagnostics", L"MemoryInterval", 30, ini);
        memoryInterval = seconds >= 5 && seconds <= 3600 ? seconds * 1000 : 0;
        HANDLE worker = CreateThread(nullptr, 0, inspectDisplay, nullptr, 0, nullptr);
        if (worker) CloseHandle(worker);
    }
    if (GetPrivateProfileIntW(L"Diagnostics", L"EnableCrashDumps", 1, ini) == 1) {
        auto dbg = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (dbg) writeDump = reinterpret_cast<decltype(writeDump)>(GetProcAddress(dbg, "MiniDumpWriteDump"));
        // The exception filter remains installed until process exit.
        HMODULE self;
        if (writeDump && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                GET_MODULE_HANDLE_EX_FLAG_PIN, folder, &self)) {
            previous = SetUnhandledExceptionFilter(onCrash);
            record("Minidumps enabled");
        } else record("Minidumps unavailable");
    } else record("Minidumps disabled");
    return TRUE;
}
}

extern "C" BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) bound = bindGameFiles();
    return TRUE;
}

extern "C" HRESULT WINAPI DirectInput8Create(
    HINSTANCE instance, DWORD version, REFIID iid, LPVOID* result, LPUNKNOWN outer) {
    InitOnceExecuteOnce(&once, initialize, nullptr, nullptr);
    if (!factory) {
        record("System DirectInput unavailable");
        return E_FAIL;
    }
    HRESULT hr = factory(instance, version, iid, result, outer);
    if (rawEnabled && SUCCEEDED(hr) && !outer && result && *result) attach(*result, iid);
    char message[80];
    snprintf(message, sizeof message, "DirectInput8Create returned 0x%08lx", (unsigned long)hr);
    record(message);
    return hr;
}
#ifdef _MSC_VER
#pragma comment(linker, "/export:DirectInput8Create=_DirectInput8Create@20")
#endif
