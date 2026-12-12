#include "identity.h"
#include <tlhelp32.h>
#include <shellapi.h>

// Keep the original file encoding, comments and newline style.
struct Setting { const char* key; const char* value; int count; };
struct Config {
    const wchar_t* path;
    const wchar_t* backup;
    const wchar_t* temp;
    char source[65536]{}, output[66000]{};
    DWORD length = 0;

    bool read(const wchar_t* file) {
        HANDLE h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD n = 0;
        bool ok = ReadFile(h, source, sizeof source, &n, nullptr) && n && n < sizeof source && !memchr(source, 0, n);
        CloseHandle(h);
        if (ok) source[n] = 0;
        return ok;
    }

    bool edit(Setting* settings, int count) {
        char* dst = output;
        for (const char* line = source; *line;) {
            const char* end = strchr(line, '\n');
            end = end ? end + 1 : line + strlen(line);
            const char* key = line + strspn(line, " \t");
            for (int i = 0; i < count; ++i) {
                auto& s = settings[i];
                size_t n = strlen(s.key);
                if (_strnicmp(key, s.key, n) || !strchr(" \t=", key[n]) || !key[n]) continue;
                if (++s.count != 1) return false;
                const char* start = key + n;
                start += strspn(start, " \t=");
                const char* stop = start + strcspn(start, " \t\r\n/");
                if (start == stop) return false;
                memcpy(dst, line, start - line);
                dst += start - line;
                memcpy(dst, s.value, strlen(s.value));
                dst += strlen(s.value);
                line = stop;
                break;
            }
            memcpy(dst, line, end - line);
            dst += end - line;
            line = end;
        }
        length = DWORD(dst - output);
        for (int i = 0; i < count; ++i) if (settings[i].count != 1) return false;
        return true;
    }

    bool stage(const char* data, DWORD size) {
        HANDLE h = CreateFileW(temp, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD written;
        bool ok = WriteFile(h, data, size, &written, nullptr) && written == size && FlushFileBuffers(h);
        CloseHandle(h);
        if (!ok) DeleteFileW(temp);
        return ok;
    }
    bool replace() {
        if (MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        DeleteFileW(temp);
        return false;
    }
};

static Config video{L"config.cfg", L"config.cfg.CryoFix.bak", L"config.cfg.CryoFix.tmp"};
static Config init{L"Data\\Scripts\\init.cfg", L"Data\\Scripts\\init.cfg.CryoFix.bak", L"Data\\Scripts\\init.cfg.CryoFix.tmp"};

static bool gameClosed() {
    HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W item{};
    item.dwSize = sizeof item;
    bool clear = Process32FirstW(list, &item);
    if (clear) do {
        if (!_wcsicmp(item.szExeFile, L"Cryostasis.exe")) { clear = false; break; }
    } while (Process32NextW(list, &item));
    CloseHandle(list);
    return clear;
}

static int fail(const char* why) { fprintf(stderr, "%s\n", why); return 1; }

static int run(const char* action) {
    bool restore = !strcmp(action, "--restore");
    bool safe = !strcmp(action, "--safe");
    bool preview = !strcmp(action, "--preview");
    if (!restore && !safe && !preview && strcmp(action, "--apply"))
        return fail("Use --preview, --apply, --safe or --restore.");
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!n || n >= MAX_PATH || !wcsrchr(path, L'\\')) return fail("Setup path unavailable.");
    *wcsrchr(path, L'\\') = 0;
    if (!SetCurrentDirectoryW(path)) return fail("Cannot open the setup directory.");
    if (!preview && !gameClosed()) return fail("Close Cryostasis first.");
    char hash[65]{};
    if (!restore && (!fingerprint(L"Cryostasis.exe", hash) || strcmp(hash, steam)))
        return fail("Place setup beside the supported Steam Cryostasis.exe.");
    if (restore) {
        if (!video.read(video.backup) || !init.read(init.backup)) return fail("Both original backups are required.");
        video.length = DWORD(strlen(video.source));
        init.length = DWORD(strlen(init.source));
        memcpy(video.output, video.source, video.length);
        memcpy(init.output, init.source, init.length);
    } else {
        if (!video.read(video.path) || !init.read(init.path)) return fail("Cannot read game settings.");
        DEVMODEW desktop{};
        desktop.dmSize = sizeof desktop;
        if (!EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &desktop)) return fail("Cannot query primary display.");
        DWORD w = desktop.dmPelsWidth, h = desktop.dmPelsHeight;
        int x = GetPrivateProfileIntW(L"Display", L"Width", 0, L".\\CryoFix.ini");
        int y = GetPrivateProfileIntW(L"Display", L"Height", 0, L".\\CryoFix.ini");
        bool windowed = safe || GetPrivateProfileIntW(L"Display", L"Borderless", 1, L".\\CryoFix.ini") != 0;
        bool skip = safe || GetPrivateProfileIntW(L"Display", L"SkipLogos", 1, L".\\CryoFix.ini") != 0;
        if (windowed && strstr(video.source, "@r.shadermodel = 4"))
            puts("Warning: Shader Model 4 may ignore windowed mode. Shader settings will be preserved.");
        if (safe) { x = 800; y = 600; }
        bool valid = x >= 800 && y >= 600 && DWORD(x) <= w && DWORD(y) <= h;
        if (valid && !windowed) {
            valid = false;
            DEVMODEW mode{};
            mode.dmSize = sizeof mode;
            for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i)
                if (mode.dmPelsWidth == DWORD(x) && mode.dmPelsHeight == DWORD(y) &&
                    mode.dmBitsPerPel == desktop.dmBitsPerPel) { valid = true; break; }
        }
        if (!valid) {
            if (x || y) puts("Unsupported size. Falling back to desktop.");
            x = int(w); y = int(h);
        }
        if (x < 800 || y < 600) return fail("Desktop too small.");
        char width[16], height[16], aspect[32];
        snprintf(width, sizeof width, "%d", x);
        snprintf(height, sizeof height, "%d", y);
        snprintf(aspect, sizeof aspect, "%.6f", double(x) / y);
        Setting cfg[] = {{"@v.sx", width, 0}, {"@v.sy", height, 0}, {"@r.aspectratio", aspect, 0}};
        Setting script[] = {{"r.windowed", windowed ? "1" : "0", 0}, {"r.showlogos", skip ? "0" : "1", 0}};
        if (!video.edit(cfg, 3) || !init.edit(script, 2)) return fail("Missing or duplicate display setting. No files changed.");
        printf("Primary %lux%lu at %lu Hz. Requested %dx%d, aspect %s, %s, logos %s.\n",
               w, h, desktop.dmDisplayFrequency, x, y, aspect, windowed ? "borderless" : "exclusive", skip ? "off" : "on");
        if (preview) return 0;
        bool a = GetFileAttributesW(video.backup) != INVALID_FILE_ATTRIBUTES;
        bool b = GetFileAttributesW(init.backup) != INVALID_FILE_ATTRIBUTES;
        if (a != b) return fail("Incomplete backup pair. Check the .CryoFix.bak files.");
        if (!a) {
            if (!CopyFileW(video.path, video.backup, TRUE)) return fail("Cannot back up config.cfg.");
            if (!CopyFileW(init.path, init.backup, TRUE)) {
                DeleteFileW(video.backup);
                return fail("Cannot back up init.cfg.");
            }
        }
    }
    if (!video.read(video.path) || !video.stage(video.output, video.length)) return fail("Cannot stage config.cfg.");
    if (!init.stage(init.output, init.length)) { DeleteFileW(video.temp); return fail("Cannot stage init.cfg."); }
    if (!video.replace()) { DeleteFileW(init.temp); return fail("Cannot replace config.cfg."); }
    if (!init.replace()) {
        if (!video.stage(video.source, DWORD(strlen(video.source))) || !video.replace())
            return fail("Rollback failed. Restore both .CryoFix.bak files manually.");
        return fail("Cannot replace init.cfg. Rolled back config.cfg.");
    }
    puts(restore ? "Original files restored. Backups retained." : "Settings applied. Launch through Steam.");
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 1) return run(argv[1]);
    puts("CryoFix 0.2.0\n1  Apply INI and play via Steam\n2  Apply INI only\n3  Safe display (800x600 window)\n4  Restore both original files (discards later settings)\nOther key exits");
    int choice = getchar();
    if (choice < '1' || choice > '4') return 0;
    int rc = run(choice == '4' ? "--restore" : choice == '3' ? "--safe" : "--apply");
    if (!rc && choice == '1') {
        if (INT_PTR(ShellExecuteW(nullptr, L"open", L"steam://rungameid/7850", nullptr, nullptr, SW_SHOWNORMAL)) > 32) return 0;
        rc = fail("Steam could not be opened.");
    }
    puts("Press Enter to exit.");
    while (choice != '\n' && choice != EOF) choice = getchar();
    getchar();
    return rc;
}
