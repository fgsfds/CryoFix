#include "../identity.h"
#include <stdarg.h>
#include <math.h>
#include <shellapi.h>

namespace {
wchar_t folder[MAX_PATH];
bool logging;
void record(const char* message) { puts(message); }
#include "../runtime.h"
}

// Exercise the same virtual-file readers on machines without the game.
static bool prepareFixture() {
    auto& fixture = video;
    fixture.path = L"fixture.cfg";
    swprintf(fixture.full,MAX_PATH,L"%ls%ls",folder,fixture.path);
    if (!fixture.read(fixture.full)) return false;
    Setting settings[] = {{"@v.sx","2560",0},{"@v.sy","1440",0}};
    if (!fixture.edit(settings,2) || strcmp(settings[0].original,"800") ||
        strcmp(settings[1].original,"600") || !strstr(fixture.output,"@v.sx = 2560") ||
        !strstr(fixture.output,"@v.sy = 1440") || !strstr(fixture.output,"@audio_volume = 80")) return false;
    targets[0] = &fixture;
    return true;
}

static bool testGauges() {
    static BYTE site[] = {0xd9,0x1c,0x24, 0xd9,0x04,0x24, 0xd9,0xc0, 0xd9,0xe8, 0xde,0xf1};
    RenderEdits edits;
    if (!stageHud(edits,site,.75f) || site[0]!=0xd9 || site[1]!=0x1c ||
        !edits.apply() || stageHud(edits,site,.5f)) return false;
    float* scaleAddress;
    memcpy(&scaleAddress,site+2,sizeof scaleAddress);
    if (site[0]!=0xd9 || site[1]!=0x05 || site[6]!=0xd8 || site[7]!=0xf1 ||
        *scaleAddress!=.75f) return false;
    static Config out{L"test"};
    Layout l{};
    l.weaponScale = 4.0/3;
    const double scales[] = {1., .75, .5625};
    for (double scale : scales) {
        l.ui = scale;
        out.length = 0;
        if (!renderLine(out,Gauges,517,"      vector.x = wp_movex\r\n",l) ||
            !renderLine(out,Viewmodel,1405,"   r.fovweapon = 45\r\n",l)) return false;
        if (scale == 1) {
            if (strstr(out.output,"wp_movez")) return false;
        } else {
            if (!strstr(out.output,"gui_index != PlayerCurrentWeapon") ||
                !strstr(out.output,"r.fovweapon = 45\r\n") ||
                !strstr(out.output,scale == .75 ? "0.1380712" : "0.3221661")) return false;
        }
    }
    return true;
}

static bool testLoading() {
    static Config out{L"loading"};
    Layout l{};
    l.ui = .75;
    const char* draw = "   render_pic\r\n";
    const char* zoom = "  call Calc_Camera_Zoom\r\n";
    if (!renderLine(out,Saves,1216,draw,l) || strcmp(out.output,draw)) return false;
    if (!renderLine(out,Saves,1230,draw,l) || !strstr(out.output,"2drect.w *= 0.7500000")) return false;
    out.length = 0;
    if (!renderLine(out,Hud,738,zoom,l) || strcmp(out.output,zoom)) return false;
    out.length = 0;
    if (!renderLine(out,Chronos,1191,"  call camnone\r\n",l) ||
        strcmp(out.output,"  call camnone\r\n  r.fov = 80\r\n")) return false;
    return true;
}

static bool testWorld() {
    constexpr double rad = world::radians;
    const int widths[] = {1440,1920,2560,3840};
    for (int w : widths) {
        double scale = world::factor(80,w/1440.);
        // Sweep through scripted angles, including the Chronos transition.
        for (int step=60; step<=440; ++step) {
            float input = float(step*.25*rad);
            float output = world::project(input,scale);
            if (fabs(tan(output*.5)/tan(input*.5) - w/1440.) > .00001) return false;
            if (w == 1440 && input != output) return false;
        }
    }
    if (fabs(world::project(float(80*rad),world::factor(95,1))/rad - 95) > .0001) return false;
    if (world::project(0,2) != 0 || world::project(4,2) != 4) return false;

    static BYTE image[0x2d6a60];
    BYTE* site = image + 0x1361d5;
    RenderEdits edits;
    if (world::stage(edits,image,2)) return false;
    auto angle = reinterpret_cast<float*>(image + 0x2d6a5c);
    BYTE* half = image + 0x27a160;
    site[0]=0xd9; site[1]=5; site[6]=0xdc; site[7]=0x0d;
    memcpy(site+2,&angle,4);
    memcpy(site+8,&half,4);
    if (!world::stage(edits,image,4./3) || site[0]!=0xd9 || !edits.apply() ||
        world::stage(edits,image,4./3)) return false;
    DWORD offset;
    memcpy(&offset,site+7,4);
    if (site[0]!=0xff || site[1]!=0x35 || site[6]!=0xe8 ||
        uintptr_t(site+11)+offset != uintptr_t(world::halfAngle)) return false;
    float value = world::halfAngle(float(80*rad));
    return *angle == 2*value && fabs(*angle/rad-96.41834)<.0001;
}

static bool testIce() {
    using namespace ice;
    const double scales[] = {.75,.375};
    for (double ui : scales) {
        // A deliberately asymmetric source exposes wrapping and overwritten rows.
        for (int j=0;j<256;++j)
            for (int i=0;i<256;++i)
                atlas.blocks[j*256+i] = {WORD(0x632c+j),0x4208,DWORD(i)};
        generate(ui);
        if (stride!=(ui==.75 ? 512 : 1024)) return false;
        int margin=(stride-256)/2;
        for (int j=0;j<256;++j) {
            auto row=atlas.blocks+j*stride;
            if (!memcmp(row,row+stride-margin,margin*sizeof(Block))) return false;
            for (int i=0;i<256;++i) {
                auto& b=row[margin+i];
                if (b.light!=0x632c+j || b.dark!=0x4208 || b.indices!=DWORD(i)) return false;
            }
        }
    }
    return true;
}

static bool testFailures() {
    // The second page is inaccessible. The first edit must never become live.
    static BYTE site[] = {1,2};
    const BYTE code[] = {3,4};
    RenderEdits edits;
    if (!edits.add(site,code) || !edits.add(nullptr,code) || edits.apply() ||
        site[0]!=1 || site[1]!=2) return false;

    static Config cfg{L"test"};
    const char* malformed[] = {"x = .", "x = --1", "x = 1..2", "x = 2-1", "x = 1\nx = 2"};
    for (auto line : malformed) {
        strcpy(cfg.source,line);
        Setting value{"x","10",0};
        if (cfg.edit(&value,1)) return false;
    }
    strcpy(cfg.source,"x = -0.5 // comment\r\n");
    Setting value{"x","10",0};
    return cfg.edit(&value,1) && !strcmp(cfg.output,"x = 10 // comment\r\n");
}

int main(int argc, char** argv) {
    if (!testFailures()) return 17;
    if (!testIce()) return 16;
    if (!testWorld()) return 15;
    if (!testLoading()) return 14;
    if (!testGauges()) return 13;
    DWORD n = GetCurrentDirectoryW(MAX_PATH, folder);
    if (!n || n > MAX_PATH-70) return 1;
    wcscat(folder, L"\\");
    wchar_t ini[MAX_PATH];
    swprintf(ini, MAX_PATH, L"%lsCryoFix.ini", folder);
    bool fixture = argc == 2 && !strcmp(argv[1],"--fixture");
    if (fixture ? !prepareFixture() : !prepare(folder, ini)) return 2;
    // Use the same readers as the DLL without modifying the test process imports.
    InitOnceExecuteOnce(&fileOnce, prepareFiles, nullptr, nullptr);
    recognized = ready = true;
    if (fixture) {
        swprintf(profile,MAX_PATH,L"%lswrite-check.cfg",folder);
        // Opening for append must target the profile even without GENERIC_WRITE.
        HANDLE write = gameOpen("fixture.cfg",FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,
                                OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (write != INVALID_HANDLE_VALUE) { gameClose(write); return 18; }
        if (GetLastError()!=ERROR_FILE_NOT_FOUND) return 19;
    }
    for (auto file : targets) {
        if (!file || !file->length) continue;
        char path[MAX_PATH];
        if (!WideCharToMultiByte(CP_ACP, 0, file->path, -1, path, MAX_PATH, nullptr, nullptr)) return 3;
        auto open = [&]() { return gameOpen(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); };
        HANDLE a = open(), b = open();
        DWORD high = 1, bytes = 0;
        if (a == INVALID_HANDLE_VALUE || b == INVALID_HANDLE_VALUE ||
            gameSize(a, &high) != file->length || high) return 4;
        char block[511];
        for (DWORD pos = 0; pos < file->length; pos += bytes) {
            if (!gameRead(a, block, sizeof block, &bytes, nullptr) || !bytes ||
                bytes > file->length - pos || memcmp(file->output+pos, block, bytes)) return 5;
        }
        if (!gameRead(a, block, 1, &bytes, nullptr) || bytes ||
            gameSeek(b, 0, nullptr, FILE_CURRENT) != 0 ||
            gameSeek(b, -1, nullptr, FILE_END) != file->length-1 ||
            !gameRead(b, block, 1, &bytes, nullptr) || bytes != 1 ||
            block[0] != file->output[file->length-1] ||
            gameSeek(b, -2, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER) return 6;
        if (!gameClose(a) || !gameClose(b) || activeReaders) return 7;
    }
    if (scripts[GameRun].length) {
        const char* script = scripts[GameRun].output;
        const char* snapshot = strstr(script,"call start_save_player_state");
        const char* gate = strstr(script,"if (cryo_start_time = 0)");
        const char* autosave = strstr(script,"if (new_game=0) call AutoSave");
        if (!snapshot || !gate || !autosave || gate >= autosave || autosave >= snapshot ||
            !strstr(script,"cryo_start_time >= 0.266666")) return 41;
    }
    if (scripts[Menu].length) {
        const char* init = strstr(scripts[Menu].output, "if (first_time_run)");
        const char* cursor = strstr(scripts[Menu].output, "mouse_pos_x = 512");
        const char* end = strstr(scripts[Menu].output, "first_time_run = 0");
        if (!init || !cursor || !end || cursor < init || cursor > end ||
            !strstr(cursor, "mouse_pos_y = 384") || strstr(cursor + 1, "mouse_pos_x = 512")) return 31;
    }
    if (ice::enabled) {
        if (!strstr(material.output,"shader CryoFix_Ice") ||
            !strstr(material.output,"cryofix_ice.bmp")) return 12;
        const char* first = strstr(scripts[Menu].output,"CryoFix_Ice");
        const char* second = first ? strstr(first+1,"CryoFix_Ice") : nullptr;
        const char* third = second ? strstr(second+1,"CryoFix_Ice") : nullptr;
        if (!third || strstr(third+1,"CryoFix_Ice") ||
            !strstr(scripts[Menu].output,"call RenderMenu_Ice")) return 8;
        HANDLE h = gameOpen("data\\textures\\interface\\menu\\cryofix_ice.dds",
                            GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        char magic[4];
        DWORD nread;
        if (h == INVALID_HANDLE_VALUE || gameSize(h,nullptr) != ice::size() ||
            !gameRead(h,magic,4,&nread,nullptr) || nread!=4 || memcmp(magic,"DDS ",4) ||
            !gameClose(h)) return 9;
        if (ice::atlas.header[4]!=DWORD(ice::stride*4) ||
            ice::atlas.header[5]!=ice::size()-128) return 10;
    }
    printf("Video: %.80s\n", video.output);
    printf("Forced CPU=%d no fluids=%d low textures=%d\n",
           !!strstr(video.output,"@p.hardware = 0"), !!strstr(video.output,"@p.fluids = 0"),
           !!strstr(video.output,"@r.diffusemap = 2"));
    printf("Movie fitting=%d\n", !!strstr(scripts[Video].output, "2drect.w = 1024.0000"));
    printf("Menu: transformed=%d background=%d\n",int(scripts[Menu].length != 0),
           !!strstr(scripts[Menu].output, "CryoFix_Ice"));
    return 0;
}
