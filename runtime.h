#pragma once
#include "overrides.h"

bool bound;
static INIT_ONCE fileOnce = INIT_ONCE_STATIC_INIT;
static bool ready, recognized;

static BOOL CALLBACK prepareFiles(PINIT_ONCE, PVOID, PVOID*) {
    wchar_t exe[MAX_PATH], ini[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH - 64) return TRUE;
    auto tail = wcsrchr(exe, L'\\');
    if (!tail) return TRUE;
    char hash[65]{};
    if (!fingerprint(exe, hash) || !supported(hash)) return TRUE;
    *++tail = 0;
    wcscpy(folder, exe);
    swprintf(ini, MAX_PATH, L"%lsCryoFix.ini", folder);
    logging = GetPrivateProfileIntW(L"Diagnostics", L"EnableLogging", 1, ini) == 1;
    recognized = true;
#ifdef CRYOFIX_AUDIO
    audio::install(ini);
#endif
    ready = prepare(folder, ini, reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr)));
    if (!ready) {
        // Never overwrite a working profile after a failed validation.
        swprintf(profile, MAX_PATH, L"%lsCryoFix.fallback.cfg", folder);
        record("Runtime overrides disabled, check original files and INI");
    }
    return TRUE;
}

#ifdef CRYOFIX_AUDIO
static void ensureConfiguration() {
    InitOnceExecuteOnce(&fileOnce, prepareFiles, nullptr, nullptr);
}
#endif

static bool resolvePath(LPCSTR name, wchar_t (&full)[MAX_PATH]) {
    wchar_t relative[MAX_PATH];
    if (!MultiByteToWideChar(CP_ACP,0,name,-1,relative,MAX_PATH)) return false;
    DWORD n = GetFullPathNameW(relative,MAX_PATH,full,nullptr);
    return n && n < MAX_PATH;
}

static Config* lookup(LPCSTR name) {
    if (!name) return nullptr;
    const char* ext = strrchr(name, '.');
    if (!ext || (_stricmp(ext, ".cfg") && _stricmp(ext, ".s"))) return nullptr;
    InitOnceExecuteOnce(&fileOnce, prepareFiles, nullptr, nullptr);
    if (!recognized) return nullptr;
    wchar_t full[MAX_PATH];
    if (!resolvePath(name,full)) return nullptr;
    for (auto f : targets)
        if (f && !_wcsicmp(full, f->full)) return f;
    return nullptr;
}

// Each synchronous reader retains its own real read-only file handle and
// logical cursor. No generated script or temporary file is written to disk.
struct Reader {
    HANDLE handle;
    Config* file;
    DWORD length;
    DWORD offset;
};
static Reader readers[64];
static SRWLOCK readerLock = SRWLOCK_INIT;
static volatile LONG activeReaders;

struct ReaderGuard {
    Reader* entry = nullptr;
    explicit ReaderGuard(HANDLE h) {
        if (!InterlockedCompareExchange(&activeReaders, 0, 0)) return;
        AcquireSRWLockExclusive(&readerLock);
        for (auto& r : readers) {
            if (r.handle && r.handle == h) { entry = &r; return; }
        }
        ReleaseSRWLockExclusive(&readerLock);
    }
    ~ReaderGuard() { if (entry) ReleaseSRWLockExclusive(&readerLock); }
};

static HANDLE WINAPI gameOpen(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa,
                              DWORD mode, DWORD flags, HANDLE tpl) {
    auto file = lookup(name);
    constexpr DWORD writes = GENERIC_WRITE | GENERIC_ALL | DELETE | FILE_WRITE_DATA |
                            FILE_APPEND_DATA | FILE_WRITE_EA | FILE_WRITE_ATTRIBUTES;
    if (file == &video && (mode != OPEN_EXISTING || (access & writes) || (flags & FILE_FLAG_DELETE_ON_CLOSE)))
        return CreateFileW(profile, access, share, sa, mode, flags, tpl);
    bool sync = access == GENERIC_READ && mode == OPEN_EXISTING && !(flags & FILE_FLAG_OVERLAPPED);
    bool atlas = false;
    if (sync && name && ready && ice::enabled && !(flags & FILE_FLAG_DELETE_ON_CLOSE)) {
        const char* leaf = strrchr(name,'\\');
        if (!leaf) leaf = strrchr(name,'/');
        if (leaf && !_stricmp(leaf+1,"cryofix_ice.dds")) {
            wchar_t full[MAX_PATH];
            atlas = resolvePath(name,full) && !_wcsicmp(full,ice::path);
        }
    }
    HANDLE h = atlas ? CreateFileW(ice::backing, access, share, sa, mode, flags, tpl)
                     : CreateFileA(name, access, share, sa, mode, flags, tpl);
    if (!atlas && (!file || !ready || !file->length || !sync)) return h;
    if (h == INVALID_HANDLE_VALUE) return h;
    AcquireSRWLockExclusive(&readerLock);
    for (auto& r : readers) {
        if (!r.handle) {
            r = {h, file, atlas ? ice::size() : file->length, 0};
            InterlockedIncrement(&activeReaders);
            ReleaseSRWLockExclusive(&readerLock);
            return h;
        }
    }
    ReleaseSRWLockExclusive(&readerLock);
    CloseHandle(h);
    SetLastError(ERROR_TOO_MANY_OPEN_FILES);
    return INVALID_HANDLE_VALUE;
}

static BOOL WINAPI gameDelete(LPCSTR name) {
    if (lookup(name) == &video) return DeleteFileW(profile);
    return DeleteFileA(name);
}

static BOOL WINAPI gameClose(HANDLE h) {
    {
        ReaderGuard guard(h);
        if (guard.entry) {
            *guard.entry = {};
            InterlockedDecrement(&activeReaders);
        }
    }
    return CloseHandle(h);
}

static DWORD WINAPI gameSize(HANDLE h, DWORD* high) {
    ReaderGuard guard(h);
    if (!guard.entry) return GetFileSize(h, high);
    if (high) *high = 0;
    return guard.entry->length;
}

static DWORD WINAPI gameSeek(HANDLE h, LONG low, LONG* high, DWORD method) {
    ReaderGuard guard(h);
    auto r = guard.entry;
    if (!r) return SetFilePointer(h, low, high, method);
    LARGE_INTEGER distance{};
    distance.QuadPart = low;
    if (high) distance.HighPart = *high;
    LONGLONG base = method == FILE_CURRENT ? r->offset : method == FILE_END ? r->length : 0;
    if (method > FILE_END || distance.QuadPart < -base || distance.QuadPart >= MAXDWORD-base) {
        SetLastError(distance.QuadPart < -base ? ERROR_NEGATIVE_SEEK : ERROR_INVALID_PARAMETER);
        return INVALID_SET_FILE_POINTER;
    }
    if (high) *high = 0;
    return r->offset = DWORD(base + distance.QuadPart);
}

static BOOL WINAPI gameRead(HANDLE h, void* buffer, DWORD request, DWORD* bytes, OVERLAPPED* async) {
    ReaderGuard guard(h);
    auto r = guard.entry;
    if (!r) return ReadFile(h, buffer, request, bytes, async);
    if (bytes) *bytes = 0;
    if (async || !bytes || (!buffer && request)) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    DWORD left = r->offset < r->length ? r->length-r->offset : 0;
    DWORD size = request < left ? request : left;
    if (size) {
        const char* data = r->file ? r->file->output : reinterpret_cast<const char*>(&ice::atlas);
        memcpy(buffer, data + r->offset, size);
        r->offset += size;
        *bytes = size;
        if (!r->file) {
            static LONG seen;
            if (!InterlockedExchange(&seen,1)) record("Runtime read cryofix_ice.dds");
        } else if (!InterlockedExchange(&r->file->observed, 1)) {
            Config& file = *r->file;
            char line[160];
            snprintf(line, sizeof line, "Runtime read %ls (%lu bytes)", file.path, file.length);
            record(line);
        }
    }
    return TRUE;
}

// DirectInput is initialized after the engine starts loading configuration.
// Only redirect imports belonging to the known 32-bit game image.
[[maybe_unused]] static bool bindGameFiles() {
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    auto name = wcsrchr(path,L'\\');
    if (!name || !gameFilename(name+1)) return false;
    auto base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != 0x49f72584 || (nt->OptionalHeader.SizeOfImage != 0x84cc000 &&
        nt->OptionalHeader.SizeOfImage != 0x8476000)) return false;
    struct Binding { DWORD offset; const char* name; uintptr_t handler; };
    const Binding bindings[] = {
        {0x8464a6c, "CreateFileA", reinterpret_cast<uintptr_t>(gameOpen)},
        {0x8464a60, "DeleteFileA", reinterpret_cast<uintptr_t>(gameDelete)},
        {0x8464ae8, "GetFileSize", reinterpret_cast<uintptr_t>(gameSize)},
        {0x8464a88, "SetFilePointer", reinterpret_cast<uintptr_t>(gameSeek)},
        {0x8464a8c, "ReadFile", reinterpret_cast<uintptr_t>(gameRead)},
        {0x8464a38, "CloseHandle", reinterpret_cast<uintptr_t>(gameClose)},
    };
    HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    for (auto& entry : bindings) {
        auto slot = reinterpret_cast<FARPROC*>(base + entry.offset);
        if (!kernel || *slot != GetProcAddress(kernel, entry.name)) return false;
    }
    DWORD old;
    BYTE* page = base + 0x8464000;
    if (!VirtualProtect(page, 4096, PAGE_READWRITE, &old)) return false;
    for (auto& entry : bindings) *reinterpret_cast<uintptr_t*>(base + entry.offset) = entry.handler;
    VirtualProtect(page, 4096, old, &old);
#ifdef CRYOFIX_AUDIO
    audio::bind(base);
#endif
    return true;
}
