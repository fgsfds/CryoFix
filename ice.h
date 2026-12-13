#pragma once

// A single BC1 atlas. The two centre columns meet opposite sides of the
// notebook. Narrow screens crop towards those columns instead of scaling.
namespace ice {
constexpr wchar_t name[] = L"Data\\Textures\\Interface\\Menu\\cryofix_ice.dds";
constexpr wchar_t source[] = L"Data\\Textures\\Interface\\Menu\\mainmenu_background.dds";
struct Block { WORD light, dark; DWORD indices; };
struct Atlas { DWORD header[32]; Block rows[256][256]; };
static_assert(sizeof(Atlas) == 524416);
static Atlas atlas;
static bool enabled;
static wchar_t path[MAX_PATH], backing[MAX_PATH];

static float grain(unsigned x, unsigned y) {
    unsigned n = x*0x9e3779b9u + y*0x85ebca6bu;
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return float(n >> 16)/32768.f - 1;
}

static float lerp(float a, float b, float f) { return a + (b-a)*f; }
static float smooth(float t) { return t*t*(3-2*t); }
static float noise(float x, float y) {
    unsigned i = unsigned(x), j = unsigned(y);
    float u = smooth(x-i), v = smooth(y-j);
    return lerp(lerp(grain(i,j),grain(i+1,j),u),
                lerp(grain(i,j+1),grain(i+1,j+1),u),v);
}

struct Color { float r,g,b; };
static Color average(const Block& b) {
    return {float((b.light>>11)+(b.dark>>11))*4.11f,
            float(((b.light>>5)&63)+((b.dark>>5)&63))*2.024f,
            float((b.light&31)+(b.dark&31))*4.11f};
}

static int channel(float value, int maxValue) {
    if (value <= 0) return 0;
    if (value >= 255) return maxValue;
    return int(value*maxValue/255+0.5f);
}

static WORD rgb(Color c, float delta) {
    return WORD((channel(c.r+delta,31)<<11) |
                (channel(c.g+delta,63)<<5) |
                 channel(c.b+delta,31));
}

static void generate() {
    for (int side = 0; side < 2; ++side) {
        Color edge[256];
        for (int j=0; j<256; ++j) edge[j] = average(atlas.rows[j][side ? 255 : 0]);
        for (int j=0; j<256; ++j) {
            Color mean{};
            for (int k=-16; k<=16; ++k) {
                auto c = edge[j+k<0 ? 0 : j+k>255 ? 255 : j+k];
                mean.r += c.r/33; mean.g += c.g/33; mean.b += c.b/33;
            }
            for (int i=0; i<128; ++i) {
                int column = side ? 128+i : 127-i;
                float d = i/127.f;
                float fade = smooth(i<10 ? i/10.f : 1);
                float x = column*8.f + 256, y = j*4.f + 256;
                // Break up broad patches with wind-shaped ridges and fine frost.
                float warp = noise(x/150,y/130)*42 + noise(x/39,y/45)*9;
                float v = y + warp + x*0.12f;
                float light = 13*noise(x/260,v/190) + 8*noise(x/85,v/54)
                            + 5*noise(x/34,v/19) + 3*noise(x/14,v/8)
                            + 2*grain(column,j) - 16*d*d;
                Color c{lerp(edge[j].r,mean.r-4*d,fade),
                        lerp(edge[j].g,mean.g,fade),
                        lerp(edge[j].b,mean.b+5*d,fade)};
                Block& b = atlas.rows[j][column];
                b.light = rgb(c,light*fade+6);
                b.dark = rgb(c,light*fade-6);
                b.indices = 0;
                for (int k=0; k<16; ++k) {
                    float g = grain(column*4+k%4,j*4+k/4);
                    b.indices |= (g < -0.8f ? 1u : g < 0 ? 3u : g < 0.8f ? 2u : 0u) << (2*k);
                }
            }
        }
    }
}

static bool prepare(const wchar_t* root) {
    if (wcslen(root)+sizeof(source)/sizeof(wchar_t) > MAX_PATH) return false;
    swprintf(path,MAX_PATH,L"%ls%ls",root,name);
    swprintf(backing,MAX_PATH,L"%ls%ls",root,source);
    char hash[65]{};
    if (!fingerprint(backing,hash) || strcmp(hash,"7885be29a5e6f6f25b48dd9fedcf63d02c1b1986564eb6456fa74edc005b9a76")) return false;
    HANDLE h = CreateFileW(backing,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD bytes;
    bool ok = ReadFile(h,&atlas,sizeof atlas,&bytes,nullptr) && bytes == sizeof atlas;
    CloseHandle(h);
    if (ok) generate();
    return ok;
}
}
