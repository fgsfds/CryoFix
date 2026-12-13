#pragma once
#include "render_edits.h"
#include "frame.h"
#include "latency.h"

namespace renderer {
static uintptr_t base;
static bool borderless;
static UINT refresh;
static bool showFPS;
static frame::Rate rate;
static frame::Limiter limiter;
static LARGE_INTEGER frequency;
static HWND output;
static latency::Budget budget;

// Both rendering paths invoke the engine's debug overlay once per frame.
static void __cdecl overlay() {
    reinterpret_cast<void(__cdecl*)()>(base+0x8102)();
    if (!rate.fps) return;
    using Text = void(__thiscall*)(void*, float, float, const char*, DWORD, int);
    auto draw = reinterpret_cast<Text>(base+0x43d1);
    auto font = reinterpret_cast<void*>(base+0x2b5490);
    char label[32];
    snprintf(label,sizeof label,"%u FPS",rate.fps);
    draw(font,13,13,label,0xff000000,0x120c);
    draw(font,12,12,label,0xffffffff,0x120c);
}

static decltype(&D3D10CreateDeviceAndSwapChain) createOriginal;

static HRESULT WINAPI create(IDXGIAdapter* adapter, D3D10_DRIVER_TYPE type, HMODULE software,
        UINT flags, UINT sdk, DXGI_SWAP_CHAIN_DESC* desc, IDXGISwapChain** chain, ID3D10Device** device) {
    DXGI_SWAP_CHAIN_DESC settings = *desc;
    settings.Windowed = borderless;
    settings.BufferDesc.RefreshRate = borderless ? DXGI_RATIONAL{0,0} : DXGI_RATIONAL{refresh,1};
    HRESULT hr = createOriginal(adapter,type,software,flags,sdk,&settings,chain,device);
    if (FAILED(hr) && !borderless) {
        settings.BufferDesc.RefreshRate = {0,0};
        hr = createOriginal(adapter,type,software,flags,sdk,&settings,chain,device);
    }
    if (SUCCEEDED(hr)) {
        output = settings.OutputWindow;
        if (device && *device) {
            IDXGIDevice1* dxgi = nullptr;
            HRESULT result = (*device)->QueryInterface(IID_PPV_ARGS(&dxgi));
            if (SUCCEEDED(result)) {
                result = dxgi->SetMaximumFrameLatency(1);
                dxgi->Release();
            }
            record(SUCCEEDED(result) ? "DX10 frame latency limited to 1" : "DX10 latency control unavailable");
        }
    }
    char msg[160];
    snprintf(msg,sizeof msg,"DX10 %s requested, desktop %u Hz, creation 0x%08lx",
             borderless ? "borderless" : "exclusive",refresh,(unsigned long)hr);
    record(msg);
    return hr;
}

static void pollWindow(IDirect3DDevice9* device = nullptr) {
    static frame::Shortcut shortcut;
    if (shortcut.pressed(GetAsyncKeyState(VK_MENU) < 0, GetAsyncKeyState(VK_F4) < 0)) {
        HWND window = output;
        if (device) {
            D3DDEVICE_CREATION_PARAMETERS params{};
            window = SUCCEEDED(device->GetCreationParameters(&params)) ? params.hFocusWindow : nullptr;
        }
        DWORD pid = 0;
        if (window && window == GetForegroundWindow() && GetWindowThreadProcessId(window,&pid)
            && pid == GetCurrentProcessId() && PostMessageW(window,WM_CLOSE,0,0))
            record("Alt+F4 requested normal game shutdown");
    }

    // Loading still presents frames while the normal input loop is suspended.
    static ULONGLONG last;
    ULONGLONG now = GetTickCount64();
    if (now-last < 250) return;
    last = now;
    MSG msg;
    // Service sent messages, leaving all queued input and WM_QUIT to the game.
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
}

// Use the same clock and count only frames accepted by either renderer.
static void presented(HRESULT hr, unsigned api, UINT interval, UINT flags = 0) {
    if (flags & DXGI_PRESENT_TEST) return;
    static UINT previousApi, previousInterval, samples;
    static ULONGLONG start;
    if (hr != S_OK) {
        rate = {};
        limiter.deadline = 0;
        return;
    }
    if (api != previousApi || interval != previousInterval) {
        start = GetTickCount64();
        samples = 0;
        previousApi = api;
        previousInterval = interval;
        rate = {};
        limiter.deadline = 0;
        if (api == 9) record("DX9 Present active");
        else record(interval ? "DX10 VSync on" : "DX10 VSync off");
    }
    if (start) {
        ULONGLONG elapsed = GetTickCount64() - start;
        if (elapsed >= 3000) {
            char msg[80];
            snprintf(msg,sizeof msg,"DX%u %.1f presents/s",api,1000.0*samples/elapsed);
            record(msg);
            start = 0;
        }
        ++samples;
    }
    if (!showFPS && !limiter.period) return;
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER sample;
    QueryPerformanceCounter(&sample);
    if (showFPS) rate.tick(sample.QuadPart,frequency.QuadPart);
    if (!limiter.period) return;
    // Loading redraws the progress bar many times within a single game
    // tick. Sleeping for each of those draws can greatly extend loading.
    static DWORD lastTick = ~0u;
    DWORD tick = *reinterpret_cast<const DWORD*>(base+0x837c524);
    if (tick == lastTick) {
        limiter.deadline = 0;
        return;
    }
    lastTick = tick;
    auto wait = limiter.waitTicks(sample.QuadPart);
    if (wait > 0) {
        auto duration = wait * 10000000 / frequency.QuadPart;
        if (duration && !latency::delay(duration))
            Sleep(DWORD((duration + latency::millisecond - 1) / latency::millisecond));
    }
}

static HRESULT WINAPI present9(IDirect3DDevice9* device) {
    pollWindow(device);
    static latency::Pacer9 pacer;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    auto query = pid == GetCurrentProcessId() ? pacer.mark(device) : nullptr;
    HRESULT hr = device->Present(nullptr,nullptr,nullptr,nullptr);
    bool menu = *reinterpret_cast<const unsigned*>(base+0x837d260) == 214 &&
                reinterpret_cast<const float*>(base+0x83e1998)[214] == 1.f;
    budget.spent = pacer.finish(query,hr,menu);
    presented(hr,9,0);
    return hr;
}

// The game yields for 1 ms after a gameplay frame. A coarse Windows timer
// can stretch that wait to almost a full refresh. Keep longer idle waits.
static void WINAPI frameWait(DWORD ms) {
    // Credit only the extra DX9 wait, never time spent inside Present.
    auto remaining = budget.consume();
    if (ms == 1 && (!remaining || latency::delay(remaining))) return;
    Sleep(ms);
}

static frame::GameTime gameTime;
static frame::StartupFade startupFade;

static void __cdecl advanceGameTime() {
    gameTime.advance(*reinterpret_cast<float*>(base+0x837c530),
                     *reinterpret_cast<const float*>(base+0x837c52c));
}

// Called with an empty x87 stack, just after the engine stores the
// time-scaled delta. The forced-FPS override still runs downstream.
static void WINAPI updateClock(float scale) {
    static frame::SimulationClock clock;
    DWORD tick = *reinterpret_cast<const DWORD*>(base+0x837c524);
    static DWORD nextTick;
    bool restored = !tick || tick != nextTick;
    nextTick = tick + 1;
    if (restored) {
        clock = {};
        gameTime = {};
    }
    float& seconds = *reinterpret_cast<float*>(base+0x837c52c);
    *reinterpret_cast<int*>(base+0x837c520) = clock.advance(seconds,scale);
    startupFade.advance(seconds,tick,restored);
}

static bool stageClock(RenderEdits& edits) {
    auto site = reinterpret_cast<BYTE*>(base+0x11a66f);
    auto pointsTo = [](const BYTE* operand, uintptr_t target) {
        DWORD address;
        memcpy(&address,operand,4);
        return address == target;
    };
    if (memcmp(site-10,"\xd8\x4c\x24\x04\xd9\x1d",6) ||
        !pointsTo(site-4,base+0x837c52c) ||
        memcmp(site,"\xd9\x05",2) || !pointsTo(site+2,base+0x837c52c) ||
        memcmp(site+6,"\xd9\xc0\xdd\x05",4) || !pointsTo(site+10,base+0x27c748) ||
        memcmp(site+26,"\xe8\x12\x3e\x0f\x00",5) ||
        site[39] != 0xa3 || !pointsTo(site+40,base+0x837c520) ||
        memcmp(site+71,"\xd9\x05",2) || !pointsTo(site+73,base+0x27a35c) ||
        memcmp(site+102,"\xdd\xd8\xd9\xee\x8b\x0d",6)) return false;

    // The running millisecond timestamp originally performed another
    // truncation. Event boundary tests subtract delta_tms from that clock,
    // so both must advance by the same integer on every tick.
    auto timestamp = reinterpret_cast<BYTE*>(base+0x11a84a);
    if (memcmp(timestamp,"\xd9\x44\x24\x14\xe8\x4d\x3c\x0f\x00\x01\x05",11) ||
        !pointsTo(timestamp+11,base+0x837c51c)) return false;
    BYTE loadDelta[] = {0xa1,0,0,0,0,0x90,0x90,0x90,0x90};
    memcpy(loadDelta+1,site+40,4);

    // push [esp+4] (scale), call stdcall, then reconstruct the original
    // x87 stack: ST(0) = seconds, ST(1) = 1000. Resume at the forced-FPS check.
    BYTE code[] = {0xff,0x74,0x24,0x04, 0xe8,0,0,0,0,
                   0xdd,0x05,0,0,0,0, 0xd9,0x05,0,0,0,0, 0xeb,0x51};
    DWORD offset = DWORD(uintptr_t(updateClock)-uintptr_t(site+9));
    memcpy(code+5,&offset,4);
    memcpy(code+11,site+10,4);
    memcpy(code+17,site+2,4);
    // Only the unpaused path reaches this addition. Clear the one live
    // x87 zero for the C++ call, restore it, then reuse the engine's dt load.
    auto sum = reinterpret_cast<BYTE*>(base+0x11a7ee);
    if (memcmp(sum-2,"\x7a\x1a\xd9\x05",4) || !pointsTo(sum+2,base+0x837c530) ||
        memcmp(sum+6,"\xd9\x05",2) || !pointsTo(sum+8,base+0x837c52c) ||
        memcmp(sum+12,"\xd9\xc0\xde\xc2\xd9\xc9\xd9\x1d",8) ||
        !pointsTo(sum+20,base+0x837c530) || memcmp(sum+24,"\xeb\x06\xd9\x05",4) ||
        !pointsTo(sum+28,base+0x837c52c)) return false;
    BYTE accumulate[] = {0xdd,0xd8,0xe8,0,0,0,0,0xd9,0xee,0xeb,0x0f};
    offset = DWORD(uintptr_t(advanceGameTime)-uintptr_t(sum+7));
    memcpy(accumulate+3,&offset,4);

    // Replace only the initial Takt / 30 factor, before the engine applies
    // the master volume, scripted audio_volume_factor and mixer update.
    auto fade = reinterpret_cast<BYTE*>(base+0x135021);
    if (memcmp(fade,"\xdb\x05",2) || !pointsTo(fade+2,base+0x837c524) ||
        memcmp(fade+6,"\xdc\x35",2) || !pointsTo(fade+8,base+0x27c9d8) ||
        memcmp(fade+12,"\xd9\x1c\x24",3)) return false;
    BYTE gain[] = {0xd9,0x05,0,0,0,0,0xeb,0x04};
    float* value = &startupFade.gain;
    memcpy(gain+2,&value,4);
    if (!edits.fits(4)) return false;
    return edits.add(site,code) && edits.add(timestamp,loadDelta) &&
           edits.add(sum,accumulate) && edits.add(fade,gain);
}

static bool stageTimer(RenderEdits& edits) {
    auto site = reinterpret_cast<BYTE*>(base+0x1279f1);
    // Sleep is an indirect import call. Validate both the surrounding
    // arguments and the relocated import slot before redirecting it.
    DWORD slot;
    memcpy(&slot,site+2,4);
    if (memcmp(site-6,"\x6a\x01\xeb\x02\x6a\x64\xff\x15",8) || slot != base+0x8464af4)
        return false;
    BYTE code[] = {0xe8,0,0,0,0,0x90};
    DWORD offset = DWORD(uintptr_t(frameWait)-uintptr_t(site+5));
    memcpy(code+1,&offset,4);
    return edits.add(site,code);
}

static bool stage9(RenderEdits& edits) {
    auto site = reinterpret_cast<BYTE*>(base+0x3fe0c);
    // Original Present passes four null arguments and the device in EAX.
    if (memcmp(site,"\x8b\x51\x44\x53\x53\x53\x53\x50\xff\xd2",10)) return false;
    BYTE code[] = {0x50,0xe8,0,0,0,0,0x90,0x90,0x90,0x90};
    DWORD offset = DWORD(uintptr_t(present9)-uintptr_t(site+6));
    memcpy(code+2,&offset,4);
    return edits.add(site,code);
}

// Use the engine's live r.vsync value. The renderer caches this bit at startup.
static HRESULT WINAPI present10(IDXGISwapChain* chain, UINT interval, UINT flags) {
    budget.spent = 0;
    pollWindow();
    unsigned slot = *reinterpret_cast<const unsigned*>(base+0x837dfe0);
    if (slot && slot < 4096) {
        float value = reinterpret_cast<const float*>(base+0x83e1998)[slot];
        if (value == 0 || value == 1) interval = UINT(value);
    }
    HRESULT hr = chain->Present(interval,flags);
    presented(hr,10,interval,flags);
    return hr;
}

inline bool stage(RenderEdits& edits, bool windowed, UINT hz, const wchar_t* ini) {
    base = uintptr_t(GetModuleHandleW(nullptr));
    QueryPerformanceFrequency(&frequency);
    limiter.configure(GetPrivateProfileIntW(L"Display",L"FPSLimit",0,ini),frequency.QuadPart);
    if (!stageClock(edits)) record("Simulation clock correction unavailable");
    else record("Simulation clock correction active");
    if (!stageTimer(edits))
        record("Frame timing correction unavailable");
    if (!stage9(edits)) record("DX9 window polling unavailable");
    auto redirect = [&edits](BYTE* site, uintptr_t target) {
        BYTE code[5] = {0xe8};
        DWORD offset = DWORD(target-uintptr_t(site+5));
        memcpy(code+1,&offset,4);
        return edits.add(site,code);
    };
    if (GetPrivateProfileIntW(L"Display",L"ShowFPS",1,ini) == 1) {
        auto first = reinterpret_cast<BYTE*>(base+0x127778);
        auto second = reinterpret_cast<BYTE*>(base+0x12782f);
        if (!memcmp(first,"\xe8\x85\x09\xee\xff",5) && !memcmp(second,"\xe8\xce\x08\xee\xff",5)
            && !memcmp(reinterpret_cast<void*>(base+0x43d1),"\xe9\xfa\x12\x0a\x00",5)
            && !memcmp(reinterpret_cast<void*>(base+0x8102),"\xe9\x19\x2d\x06\x00",5))
            showFPS = redirect(first,uintptr_t(overlay)) && redirect(second,uintptr_t(overlay));
        if (!showFPS) record("FPS overlay unavailable");
    }
    // A missing DX10 entry point must not disable the DX9 overlay.
    auto make = reinterpret_cast<BYTE*>(base+0x453ed);
    auto draw = reinterpret_cast<BYTE*>(base+0x43d39);
    if (memcmp(make,"\xe8\xe3\x80\x1c\x00",5) || memcmp(draw,"\x8b\x41\x20\xff\xd0",5)) return false;
    createOriginal = reinterpret_cast<decltype(createOriginal)>(base+0x20d4d5);
    borderless = windowed;
    refresh = hz;
    return redirect(make,uintptr_t(create)) && redirect(draw,uintptr_t(present10));
}
}
