#pragma once

// One continuous BC1 surface. Keep the original diary blocks in the centre
// so texture filtering can cross both joins without wrapping to the other edge.
namespace ice {
constexpr wchar_t name[] = L"Data\\Textures\\Interface\\Menu\\cryofix_ice.dds";
constexpr wchar_t source[] = L"Data\\Textures\\Interface\\Menu\\mainmenu_background.dds";
struct Block { WORD light, dark; DWORD indices; };
struct Atlas { DWORD header[32]; Block blocks[256*1024]; };
static Atlas atlas;
static int stride;
static DWORD size() { return DWORD(sizeof atlas.header + 256*stride*sizeof(Block)); }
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
static Color pixel(const Block& b, int x, int y) {
    auto unpack = [](WORD v) {
        return Color{(v>>11)*255.f/31, ((v>>5)&63)*255.f/63, (v&31)*255.f/31};
    };
    Color a = unpack(b.light), c = unpack(b.dark);
    unsigned index = (b.indices >> (2*(4*y+x))) & 3;
    float t = index < 2 ? float(index) : (b.light > b.dark ? (index-1)/3.f : .5f);
    return {lerp(a.r,c.r,t),lerp(a.g,c.g,t),lerp(a.b,c.b,t)};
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

static float ramp(float t) { return t >= 1 ? 1 : smooth(t); }

// Encode each block along its local brightness range. Select the nearest
// actual RGB565 level after quantisation, including the two interpolants.
static Block encode(const Color* samples) {
    auto luma = [](Color c) { return (c.r+2*c.g+c.b)*.25f; };
    Color lo=samples[0], hi=lo;
    for (int k=1;k<16;++k) {
        if (luma(samples[k])<luma(lo)) lo=samples[k];
        if (luma(samples[k])>luma(hi)) hi=samples[k];
    }
    Block b{rgb(hi,3),rgb(lo,-3),0};
    if (b.light<=b.dark) { b.light=rgb(hi,7); b.dark=rgb(hi,-7); }
    float top=luma(pixel(b,0,0));
    b.indices=1;
    float bottom=luma(pixel(b,0,0));
    b.indices=0;
    for (int k=0;k<16;++k) {
        float level=3*(luma(samples[k])-bottom)/(top-bottom);
        unsigned code=level<.5f ? 1 : level<1.5f ? 3 : level<2.5f ? 2 : 0;
        b.indices |= code << (2*k);
    }
    return b;
}

static void generate(double ui) {
    stride = ui > .501 ? 512 : 1024;
    const int margin=(stride-256)/2;
    atlas.header[4]=stride*4;
    atlas.header[5]=size()-sizeof atlas.header;
    // Expand backwards so the source and destination can share storage.
    for (int row=255;row>=0;--row)
        memmove(atlas.blocks+row*stride+margin,atlas.blocks+row*256,256*sizeof(Block));
    for (int side=0;side<2;++side) {
        Color edge[1024], soft[1024];
        int start=side ? margin+255 : margin;
        int dir=side ? 1 : -1;
        for (int j=0;j<1024;++j)
            edge[j]=pixel(atlas.blocks[j/4*stride+start],side ? 3 : 0,j%4);

        for (int j=0;j<1024;++j) {
            Color mean{};
            for (int k=-16;k<=16;++k) {
                Color c=edge[j+k<0 ? 0 : j+k>1023 ? 1023 : j+k];
                float weight=(17-abs(k))/289.f;
                mean.r+=weight*c.r; mean.g+=weight*c.g; mean.b+=weight*c.b;
            }
            soft[j]=mean;
        }

        for (int j=0;j<256;++j) {
            for (int i=0;i<margin;++i) {
                Color samples[16];
                for (int k=0;k<16;++k) {
                    int col=i*4+(side ? k%4 : 3-k%4), row=j*4+k/4;
                    float d=col+1.f, x=256+d+side*3000, y=256.f+row;
                    // Let the large shadows drift away from the source, while
                    // the fine details become independent within a few texels.
                    float wave=35*noise(x/147,y/134)+9*noise(x/53,y/49);
                    float v=y+wave+x*.15f;
                    float broad=16*noise(x/186,v/139)+9*noise(x/67,v/38);
                    float fine=6*noise(x/31,v/16)+4*noise(x/13,v/7)
                              +2.5f*noise(x/5,v/4)+1.6f*grain(col+side*2048,row);
                    float light=broad*ramp(d/65)+fine*ramp(d/13)-18*ramp(d/850);
                    float blend=ramp(d/115);
                    int index=row+int(wave*ramp(d/90));
                    Color a=edge[row], b=soft[index<0 ? 0 : index>1023 ? 1023 : index];
                    float t=ramp(d/15);
                    Color c{lerp(a.r,b.r,t),lerp(a.g,b.g,t),lerp(a.b,b.b,t)};
                    // Disperse the notebook shadow into the surrounding snow.
                    samples[k]={lerp(c.r,78,blend)+light,lerp(c.g,82,blend)+light,
                                lerp(c.b,85,blend)+light};
                }
                atlas.blocks[j*stride+start+dir*(i+1)]=encode(samples);
            }
        }
    }
}

static bool prepare(const wchar_t* root, double ui) {
    if (wcslen(root)+sizeof(source)/sizeof(wchar_t) > MAX_PATH) return false;
    swprintf(path,MAX_PATH,L"%ls%ls",root,name);
    swprintf(backing,MAX_PATH,L"%ls%ls",root,source);
    char hash[65]{};
    HANDLE h = CreateFileW(backing,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD bytes;
    constexpr DWORD originalSize=128+256*256*sizeof(Block);
    bool ok = GetFileSize(h,nullptr) == originalSize &&
              ReadFile(h,&atlas,originalSize,&bytes,nullptr) && bytes == originalSize &&
              digestBytes(reinterpret_cast<const BYTE*>(&atlas),bytes,hash) &&
              !strcmp(hash,"7885be29a5e6f6f25b48dd9fedcf63d02c1b1986564eb6456fa74edc005b9a76");
    CloseHandle(h);
    if (ok) generate(ui);
    return ok;
}
}
