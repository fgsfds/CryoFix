#pragma once
#include "render_edits.h"
#include "frame.h"

namespace dx10 {
static uintptr_t base;
static bool borderless;
static UINT refresh;
static bool showFPS, altF4, lowLatency;
static frame::Rate rate;
static HWND output;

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
        if (lowLatency && device && *device) {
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
    if (showFPS) {
        static LARGE_INTEGER frequency{};
        if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
        LARGE_INTEGER sample;
        QueryPerformanceCounter(&sample);
        rate.tick(sample.QuadPart,frequency.QuadPart);
    }
    static frame::Shortcut shortcut;
    if (altF4 && shortcut.pressed(GetAsyncKeyState(VK_MENU) < 0, GetAsyncKeyState(VK_F4) < 0)) {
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

static HRESULT WINAPI present9(IDirect3DDevice9* device) {
    pollWindow(device);
    return device->Present(nullptr,nullptr,nullptr,nullptr);
}

// The game yields for 1 ms after a gameplay frame. A coarse Windows timer
// can stretch that wait to almost a full refresh. Keep longer idle waits.
static void WINAPI frameWait(DWORD ms) {
    if (ms == 1) {
        constexpr DWORD highResolution = 0x2;
        static HANDLE timer = CreateWaitableTimerExW(nullptr,nullptr,highResolution,
                                                      TIMER_MODIFY_STATE | SYNCHRONIZE);
        LARGE_INTEGER due{};
        due.QuadPart = -10000;
        if (timer && SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)
            && WaitForSingleObject(timer,50) == WAIT_OBJECT_0) return;
    }
    Sleep(ms);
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
static HRESULT WINAPI present(IDXGISwapChain* chain, UINT interval, UINT flags) {
    pollWindow();
    unsigned slot = *reinterpret_cast<const unsigned*>(base+0x837dfe0);
    if (slot && slot < 4096) {
        float value = reinterpret_cast<const float*>(base+0x83e1998)[slot];
        if (value == 0 || value == 1) interval = UINT(value);
    }
    static UINT last = ~0u, frames;
    static ULONGLONG start;
    ULONGLONG now = GetTickCount64();
    if (last != interval) {
        last = interval;
        frames = 0;
        start = now;
        record(interval ? "DX10 VSync on" : "DX10 VSync off");
    }
    if (start && now-start >= 3000) {
        char msg[120];
        snprintf(msg,sizeof msg,"DX10 %.1f presents/s",1000.0*frames/(now-start));
        record(msg);
        start = 0;
    }
    ++frames;
    return chain->Present(interval,flags);
}

static bool stage(RenderEdits& edits, bool windowed, UINT hz, const wchar_t* ini) {
    altF4 = GetPrivateProfileIntW(L"Input",L"AltF4",1,ini) == 1;
    lowLatency = GetPrivateProfileIntW(L"Input",L"LowLatencyDX10",1,ini) == 1;
    base = uintptr_t(GetModuleHandleW(nullptr));
    if (GetPrivateProfileIntW(L"Display",L"FixFrameTiming",1,ini) == 1 && !stageTimer(edits))
        record("Frame timing correction unavailable");
    if (!stage9(edits)) record("DX9 window polling unavailable");
    auto make = reinterpret_cast<BYTE*>(base+0x453ed);
    auto draw = reinterpret_cast<BYTE*>(base+0x43d39);
    if (memcmp(make,"\xe8\xe3\x80\x1c\x00",5) || memcmp(draw,"\x8b\x41\x20\xff\xd0",5)) return false;
    createOriginal = reinterpret_cast<decltype(createOriginal)>(base+0x20d4d5);
    borderless = windowed;
    refresh = hz;
    auto redirect = [&edits](BYTE* site, uintptr_t target) {
        BYTE code[5] = {0xe8};
        DWORD offset = DWORD(target-uintptr_t(site+5));
        memcpy(code+1,&offset,4);
        return edits.add(site,code);
    };
    if (!redirect(make,uintptr_t(create)) || !redirect(draw,uintptr_t(present))) return false;
    if (GetPrivateProfileIntW(L"Display",L"ShowFPS",1,ini) == 1) {
        auto first = reinterpret_cast<BYTE*>(base+0x127778);
        auto second = reinterpret_cast<BYTE*>(base+0x12782f);
        if (!memcmp(first,"\xe8\x85\x09\xee\xff",5) && !memcmp(second,"\xe8\xce\x08\xee\xff",5)
            && !memcmp(reinterpret_cast<void*>(base+0x43d1),"\xe9\xfa\x12\x0a\x00",5)
            && !memcmp(reinterpret_cast<void*>(base+0x8102),"\xe9\x19\x2d\x06\x00",5))
            showFPS = redirect(first,uintptr_t(overlay)) && redirect(second,uintptr_t(overlay));
        if (!showFPS) record("FPS overlay unavailable");
    }
    return true;
}
}
