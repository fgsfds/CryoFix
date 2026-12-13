#pragma once
#include "render_edits.h"
// Keep the original file encoding, comments and newline style.
struct Setting { const char* key; const char* value; int count; char original[32]{}; };
struct Config {
    const wchar_t* path;
    const char* expected = nullptr;
    wchar_t full[MAX_PATH]{};
    char source[131072]{}, output[132096]{};
    DWORD length = 0;
    volatile LONG observed = 0;

    bool read(const wchar_t* file) {
        HANDLE h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD n = 0;
        bool ok = ReadFile(h, source, sizeof source, &n, nullptr) && n && n < sizeof source && !memchr(source, 0, n);
        CloseHandle(h);
        if (ok) source[n] = 0;
        return ok;
    }

    bool matches(const char* hash) const {
        char digest[65]{};
        return digestBytes(reinterpret_cast<const BYTE*>(source),strlen(source),digest) &&
               !strcmp(digest,hash);
    }

    static bool number(const char* start, const char* stop) {
        if (start < stop && *start == '-') ++start;
        bool point = false, digit = false;
        for (; start < stop; ++start) {
            if (*start >= '0' && *start <= '9') digit = true;
            else if (*start == '.' && !point) point = true;
            else return false;
        }
        return digit;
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
                if (size_t(end-key) <= n || _strnicmp(key, s.key, n) || !strchr(" \t=", key[n])) continue;
                if (++s.count != 1) return false;
                const char* start = key + n;
                start += strspn(start, " \t=");
                const char* stop = start + strcspn(start, " \t\r\n/");
                size_t digits = stop - start;
                if (digits >= sizeof s.original || !number(start,stop)) return false;
                if (size_t(dst-output) + (start-line) + strlen(s.value) >= sizeof output) return false;
                memcpy(s.original, start, digits);
                memcpy(dst, line, start - line);
                dst += start - line;
                memcpy(dst, s.value, strlen(s.value));
                dst += strlen(s.value);
                line = stop;
                break;
            }
            if (size_t(dst-output) + (end-line) >= sizeof output) return false;
            memcpy(dst, line, end - line);
            dst += end - line;
            line = end;
        }
        *dst = 0;
        length = DWORD(dst - output);
        for (int i = 0; i < count; ++i) if (settings[i].count != 1) return false;
        return true;
    }
};

static Config video{L"config.cfg"};
static Config init{L"Data\\Scripts\\init.cfg"};
static Config saveScript{L"Data\\Scripts\\game\\saveconfig.s",
    "9d11158c366504c301dd17b6a9ee80fa1b959561a06380cfdcd41b40360c224f"};

#include "widescreen.h"

static Config material{L"Data\\Scripts\\description\\Materials\\Default\\Menu.cfg"};
static Config* targets[Count + 4];
static wchar_t profile[MAX_PATH];

static bool fail(const char* why) {
    record(why);
    return false;
}

// Substitute original numbers only for settings managed by this session.
// The game can still save controls, audio and unrelated video preferences.
static bool preservePreferences(const Setting* cfg, int count) {
    auto& f = saveScript;
    int found = 0;
    for (auto p = f.source; *p;) {
        auto next = strchr(p, '\n');
        next = next ? next+1 : p+strlen(p);
        bool replaced = false;
        for (int i = 0; i < count; ++i) {
            char pattern[96];
            int n = snprintf(pattern, sizeof pattern, "   str_ax = \"%s\"", cfg[i].key);
            if (strncmp(p, pattern, n) || !strchr("\r\n ", p[n])) continue;
            if (strncmp(next, "   call save_", 13)) return false;
            if (!append(f, "   str_ax = \"%s = %s\"\r\n   call save_string\r\n",
                        cfg[i].key, cfg[i].original)) return false;
            next = strchr(next, '\n');
            if (!next) return false;
            ++next;
            ++found;
            replaced = true;
            break;
        }
        if (!replaced && !append(f, "%.*s", int(next-p), p)) return false;
        p = next;
    }
    return found == count;
}

// The engine uses a fixed 4:3 projection for its 3D HUD and first-person
// models. Keep the vertical scale and the world camera untouched.
static bool stageHud(RenderEdits& edits, BYTE* site, float scale) {
    static float width;
    static constexpr BYTE original[] = {
        0xd9,0x1c,0x24, 0xd9,0x04,0x24, 0xd9,0xc0, 0xd9,0xe8, 0xde,0xf1
    };
    if (memcmp(site, original, sizeof original)) return false;

    // ST(0) already contains the rounded tan(fov/2). Replace the redundant
    // spill/reload and reciprocal with fld [width], fdiv st(0),st(1).
    // Leave the tangent on the stack for the vertical projection.
    BYTE code[] = {0xd9,0x05,0,0,0,0, 0xd8,0xf1, 0x90,0x90,0x90,0x90};
    static_assert(sizeof code == sizeof original && sizeof(void*) == 4);
    float* value = &width;
    memcpy(code+2, &value, sizeof value);
    width = scale;
    return edits.add(site,code);
}

// The world renderer has already selected gameplay, zoom or cinematic FOV
// here. Only its transient projection receives Hor+. The script variable
// stays in 4:3 degrees, including when the game serializes it.
namespace world {
constexpr double radians = 3.141592653589793 / 180;
static float* angle;
static double scale;

static double factor(int base, double width) {
    return width * tan(base*radians/2) / tan(80*radians/2);
}

static float project(float input, double multiplier) {
    if (!(input > 0 && input < 3.14159265f) || multiplier == 1) return input;
    return float(2 * atan(tan(input * .5) * multiplier));
}

static float WINAPI halfAngle(float input) {
    // Also update the value saved/restored around the separate 3D HUD pass.
    *angle = project(input, scale);
    return *angle * .5f;
}

static bool stage(RenderEdits& edits, BYTE* image, double multiplier) {
    BYTE* site = image + 0x1361d5;
    auto current = reinterpret_cast<float*>(image + 0x2d6a5c);
    // fld [world angle]; fmul [0.5]. Check relocated operands as well.
    BYTE expected[] = {0xd9,0x05,0,0,0,0, 0xdc,0x0d,0,0,0,0};
    BYTE* half = image + 0x27a160;
    static_assert(sizeof current == 4);
    memcpy(expected+2,&current,4);
    memcpy(expected+8,&half,4);
    if (memcmp(site,expected,sizeof expected)) return false;
    // push [world angle]; call stdcall helper; nop. The game's tangent
    // routine still receives the half-angle in ST(0).
    BYTE code[] = {0xff,0x35,0,0,0,0, 0xe8,0,0,0,0,0x90};
    DWORD offset = DWORD(uintptr_t(halfAngle)-uintptr_t(site+11));
    memcpy(code+2,&current,4);
    memcpy(code+7,&offset,4);
    angle = current;
    scale = multiplier;
    return edits.add(site,code);
}
}

static bool safeModeRequested() {
    int count = 0;
    auto args = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!args) return false;
    bool safe = false;
    for (int i = 1; i < count; ++i)
        if (!_wcsicmp(args[i], L"--safe-mode")) safe = true;
    LocalFree(args);
    return safe;
}

static bool resolution(const wchar_t* ini, int& x, int& y) {
    wchar_t value[64];
    if (GetPrivateProfileStringW(L"Display", L"Resolution", L"0", value, 64, ini) == 63)
        return false;
    auto cursor = value;
    auto spaces = [&] { while (*cursor == L' ' || *cursor == L'\t') ++cursor; };
    auto number = [&] (int& result) {
        spaces();
        if (*cursor < L'0' || *cursor > L'9') return false;
        result = 0;
        while (*cursor >= L'0' && *cursor <= L'9') {
            if (result > 9999) return false;
            result = result * 10 + (*cursor++ - L'0');
        }
        spaces();
        return true;
    };
    if (!number(x)) return false;
    if (x == 0) return !*cursor || *cursor == L';';
    if (*cursor != L'x' && *cursor != L'X') return false;
    ++cursor;
    return number(y) && (!*cursor || *cursor == L';');
}

static bool prepare(const wchar_t* root, const wchar_t* ini, BYTE* image = nullptr) {
    RenderEdits edits;
    Layout layout{};
    const bool safe = safeModeRequested();
    const bool recovery = !safe && GetPrivateProfileIntW(L"Compatibility", L"LowMemory", 0, ini) == 1;
    targets[0] = &video;
    targets[1] = &init;
    targets[2] = &saveScript;
    if (!safe) for (int i = 0; i < Count; ++i) targets[i+3] = &scripts[i];
    swprintf(profile, MAX_PATH, L"%lsCryoFix.user.cfg", root);
    for (auto f : targets) {
        if (!f) continue;
        swprintf(f->full, MAX_PATH, L"%ls%ls", root, f->path);
        if (!f->read(f->full)) return fail("Cannot read game settings or scripts");
        if (f->expected && !f->matches(f->expected)) {
            char line[300];
            snprintf(line, sizeof line, "Unrecognized script %ls. Restore originals before using runtime overrides.", f->path);
            return fail(line);
        }
    }
    if (GetFileAttributesW(profile) != INVALID_FILE_ATTRIBUTES && !video.read(profile))
        return fail("Cannot read CryoFix.user.cfg");
    DEVMODEW desktop{};
    desktop.dmSize = sizeof desktop;
    if (!EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &desktop)) return fail("Cannot query primary display.");
    DWORD w = desktop.dmPelsWidth, h = desktop.dmPelsHeight;
    int x = 0, y = 0;
    bool parsed = safe || resolution(ini, x, y);
    bool windowed = safe || GetPrivateProfileIntW(L"Display", L"Borderless", 1, ini) != 0;
    bool skip = safe || GetPrivateProfileIntW(L"Display", L"SkipLogos", 1, ini) != 0;
    if (safe) { x = 800; y = 600; }
    bool valid = parsed && x >= 800 && y >= 600 && DWORD(x) <= w && DWORD(y) <= h;
    if (valid && !windowed) {
        valid = false;
        DEVMODEW mode{};
        mode.dmSize = sizeof mode;
        for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i)
            if (mode.dmPelsWidth == DWORD(x) && mode.dmPelsHeight == DWORD(y) &&
                mode.dmBitsPerPel == desktop.dmBitsPerPel) { valid = true; break; }
    }
    if (!valid) {
        if (!parsed || x || y) record("Unsupported size, using desktop");
        x = int(w); y = int(h);
    }
    if (x < 800 || y < 600) return fail("Desktop too small.");
    char width[16], height[16], aspect[32];
    snprintf(width, sizeof width, "%d", x);
    snprintf(height, sizeof height, "%d", y);
    snprintf(aspect, sizeof aspect, "%.6f", double(x) / y);
    int physics = int(GetPrivateProfileIntW(L"Compatibility", L"PhysXMode", 0, ini));
    if (safe) physics = 0;
    if (recovery) physics = 2;
    if (physics < 0 || physics > 3) return fail("PhysXMode must be 0 through 3.");
    Setting cfg[] = {{"@v.sx", width, 0}, {"@v.sy", height, 0}, {"@r.aspectratio", aspect, 0},
                     {"@p.hardware", physics == 3 ? "1" : "0", 0},
                     {"@p.fluids", physics == 2 ? "0" : "1", 0},
                     {"@r.diffusemap", "2", 0}, {"@r.normalmap", "2", 0},
                     {"@r.specularmap", "2", 0}, {"@r.antialiasing", "0", 0},
                     {"@r.waterreflection", "0", 0}};
    const char* modes[] = {"unchanged", "CPU, keep fluids", "CPU, fluids off", "hardware and fluids requested"};
    layout.w = x;
    layout.h = y;
    layout.aspect = double(x)/y;
    auto option = [ini](const wchar_t* key, int def) {
        return int(GetPrivateProfileIntW(L"Widescreen", key, def, ini));
    };
    int base = option(L"BaseFOV", 80);
    if (safe || base < 50 || base > 110) base = 80;
    double factor = !safe && layout.aspect > 4.0/3 ? layout.aspect * 0.75 : 1;
    double projection = world::factor(base, factor);
    layout.weaponScale = factor;
    const bool fixUI = option(L"FixUI", 1) != 0;
    layout.ui = fixUI ? 1/factor : 1;
    layout.movies = fixUI;
    ice::enabled = layout.ui < 1 && ice::prepare(root,layout.ui);
    if (ice::enabled) {
        swprintf(material.full,MAX_PATH,L"%ls%ls",root,material.path);
        if (material.read(material.full) && material.matches("906742d44c9fb4a998ec3613ce974688d459c46ebade72fd641e13fa2f5f4095") &&
            append(material,"%s\r\nshader CryoFix_Ice\r\n{\r\n   effect \"diffuse_simple.fx\"\r\n"
                            "   targetblend_replace\r\n   temptextures\r\n"
                            "   texture_diffusemap \"interface\\menu\\cryofix_ice.bmp\"\r\n}\r\n",material.source)) {
            targets[Count+3] = &material;
            layout.iceShader = true;
        }
    }
#ifdef CRYOFIX_RENDERER
    if (!safe) layout.liveSync = renderer::stage(edits,windowed,desktop.dmDisplayFrequency,ini);
#endif
    char fov[24], view[24];
    snprintf(fov, sizeof fov, "%.5f", horizontal(base, factor));
    snprintf(view, sizeof view, "%.5f", horizontal(54, layout.weaponScale));
    Setting script[] = {{"r.windowed", windowed ? "1" : "0", 0}, {"r.showlogos", skip ? "0" : "1", 0}, {"r.fovweapon", view, 0}};
    int settings = recovery ? int(sizeof cfg / sizeof *cfg) : 3 + (physics != 0) + (physics >= 2);
    if (!video.edit(cfg, settings) || !init.edit(script, 3))
        return fail("Missing, duplicate or invalid setting. No files changed.");
    if (!preservePreferences(cfg, settings)) return fail("Unsupported preferences script");
    if (!safe) {
        for (int i = 0; i < Count; ++i)
            if (!transform(Script(i), layout)) return fail("Script override too large");
    }
    if (image && layout.ui < 1 && !stageHud(edits,image + 0x7a8f7,float(layout.ui)))
        return fail("Unexpected 3D HUD projection");
    if (image && !safe && projection != 1 && !world::stage(edits,image,projection))
        return fail("Unexpected world projection");
    if (!edits.apply()) return fail("Cannot enable renderer overrides");
    if (image && layout.ui < 1) record("Corrected 3D HUD projection");
    if (image && !safe && projection != 1) record("World camera projection corrected");
    char details[256];
    snprintf(details, sizeof details, "Runtime %dx%d %s, logos %s, FOV %s, viewmodel %s, UI %.2f%%, PhysX %s%s%s",
             x, y, windowed ? "borderless" : "exclusive", skip ? "off" : "on", fov, view,
             layout.ui * 100, modes[physics], safe ? ", safe mode" : "", recovery ? ", low memory" : "");
    record(details);
    return true;
}
