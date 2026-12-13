#include "identity.h"
#include <tlhelp32.h>
#include <shellapi.h>

// Keep the original file encoding, comments and newline style.
struct Setting { const char* key; const char* value; int count; };
struct Config {
    const wchar_t* path;
    const wchar_t* backup;
    const wchar_t* temp;
    char source[131072]{}, output[132096]{};
    DWORD length = 0;
    const char* expected = nullptr;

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

#include "widescreen.h"
#include "transaction.h"

static int run(const char* action) {
    Layout layout{};
    bool restore = !strcmp(action, "--restore");
    bool safe = !strcmp(action, "--safe");
    bool preview = !strcmp(action, "--preview");
    bool recovery = !strcmp(action, "--low-memory");
    if (!restore && !safe && !preview && !recovery && strcmp(action, "--apply"))
        return fail("Use --preview, --apply, --safe, --restore or --low-memory.");
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!n || n >= MAX_PATH || !wcsrchr(path, L'\\')) return fail("Setup path unavailable.");
    *wcsrchr(path, L'\\') = 0;
    if (!SetCurrentDirectoryW(path)) return fail("Cannot open the setup directory.");
    if (!preview && !gameClosed()) return fail("Close Cryostasis first.");
    char hash[65]{};
    if (!restore && (!fingerprint(L"Cryostasis.exe", hash) || !supported(hash)))
        return fail("Place setup beside the supported Steam Cryostasis.exe.");
    if (!restore && !strcmp(hash, steamLaa))
        return fail("Steam rejected this LAA-modified build (3:0000065432). Restore the original executable.");
    if (!restore) puts("Stock Steam executable. Large Address Aware disabled.");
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
        int physics = int(GetPrivateProfileIntW(L"Compatibility", L"PhysXMode", 0, L".\\CryoFix.ini"));
        if (physics < 0 || physics > 3) return fail("PhysXMode must be 0 through 3.");
        if (safe) physics = 0;
        if (recovery) physics = 2;
        Setting cfg[] = {{"@v.sx", width, 0}, {"@v.sy", height, 0}, {"@r.aspectratio", aspect, 0},
                         {"@p.hardware", physics == 3 ? "1" : "0", 0},
                         {"@p.fluids", physics == 2 ? "0" : "1", 0},
                         {"@r.diffusemap", "2", 0}, {"@r.normalmap", "2", 0},
                         {"@r.specularmap", "2", 0}, {"@r.antialiasing", "0", 0},
                         {"@r.waterreflection", "0", 0}};
        if (recovery) puts("Low texture quality, anti-aliasing and water reflections off.");
        const char* modes[] = {"unchanged", "CPU, keep fluids", "CPU, fluids off", "hardware and fluids requested"};
        printf("PhysX: %s\n", modes[physics]);
        layout.w = x;
        layout.h = y;
        layout.aspect = double(x)/y;
        auto option = [](const wchar_t* key, int def) {
            return int(GetPrivateProfileIntW(L"Widescreen", key, def, L".\\CryoFix.ini"));
        };
        int base = option(L"BaseFOV", 80);
        if (safe || base < 50 || base > 110) base = 80;
        double factor = !safe && layout.aspect > 4.0/3 ? layout.aspect * 0.75 : 1;
        layout.camera = horizontal(base, option(L"HorPlus", 1) ? factor : 1);
        layout.weaponScale = option(L"ScaleViewmodel", 1) ? factor : 1;
        layout.ui = option(L"FixUI", 1) ? 1/factor : 1;
        layout.movies = option(L"FitMovies", 1) != 0;
        char fov[24], view[24];
        snprintf(fov, sizeof fov, "%.5f", layout.camera);
        snprintf(view, sizeof view, "%.5f", horizontal(54, layout.weaponScale));
        printf("Camera %s degrees, UI width %.2f%%\n", fov, layout.ui*100);
        Setting script[] = {{"r.windowed", windowed ? "1" : "0", 0}, {"r.showlogos", skip ? "0" : "1", 0}, {"r.fov", fov, 0}, {"r.fovweapon", view, 0}};
        int settings = recovery ? int(sizeof cfg / sizeof *cfg) : 3 + (physics != 0) + (physics >= 2);
        if (!video.edit(cfg, settings) || !init.edit(script, 4))
            return fail("Missing or duplicate setting. No files changed.");
        printf("Primary %lux%lu at %lu Hz. Requested %dx%d, aspect %s, %s, logos %s.\n",
               w, h, desktop.dmDisplayFrequency, x, y, aspect, windowed ? "borderless" : "exclusive", skip ? "off" : "on");
    }
    for (int i = 0; i < Count; ++i) {
        if (!prepare(Script(i), layout, restore, safe)) {
            fprintf(stderr, "Unrecognized, changed or unreadable script: %ls\n", scripts[i].path);
            return 1;
        }
    }
    if (preview) return 0;
    if (commitFiles(restore)) return 1;
    puts(restore ? "Original files restored. Backups retained." : "Settings applied. Launch through Steam.");
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 1) return run(argv[1]);
    puts("CryoFix 0.5.3\n1  Apply INI and play via Steam\n2  Apply INI only\n3  Safe display (800x600 window)\n4  Restore scripts and settings (discards later settings)\n5  Apply low-memory profile (low textures, CPU physics, no fluids)\nOther key exits");
    int choice = getchar();
    if (choice < '1' || choice > '5') return 0;
    const char* actions[] = {"--apply", "--apply", "--safe", "--restore", "--low-memory"};
    int rc = run(actions[choice - '1']);
    if (!rc && choice == '1') {
        if (INT_PTR(ShellExecuteW(nullptr, L"open", L"steam://rungameid/7850", nullptr, nullptr, SW_SHOWNORMAL)) > 32) return 0;
        rc = fail("Steam could not be opened.");
    }
    puts("Press Enter to exit.");
    while (choice != '\n' && choice != EOF) choice = getchar();
    getchar();
    return rc;
}
