#pragma once

namespace dx10 {
static uintptr_t base;
static bool borderless;
static UINT refresh;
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
    char msg[160];
    snprintf(msg,sizeof msg,"DX10 %s requested, desktop %u Hz, creation 0x%08lx",
             borderless ? "borderless" : "exclusive",refresh,(unsigned long)hr);
    record(msg);
    return hr;
}

// Loading still presents frames while the normal input loop is suspended.
static void pollWindow() {
    static ULONGLONG last;
    ULONGLONG now = GetTickCount64();
    if (now-last < 250) return;
    last = now;
    MSG msg;
    // Service sent messages, leaving all queued input and WM_QUIT to the game.
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
}

static HRESULT WINAPI present9(IDirect3DDevice9* device) {
    pollWindow();
    return device->Present(nullptr,nullptr,nullptr,nullptr);
}

static bool install9() {
    auto site = reinterpret_cast<BYTE*>(base+0x3fe0c);
    // Original Present passes four null arguments and the device in EAX.
    if (memcmp(site,"\x8b\x51\x44\x53\x53\x53\x53\x50\xff\xd2",10)) return false;
    BYTE code[] = {0x50,0xe8,0,0,0,0,0x90,0x90,0x90,0x90};
    DWORD offset = DWORD(uintptr_t(present9)-uintptr_t(site+6));
    memcpy(code+2,&offset,4);
    DWORD old, unused;
    if (!VirtualProtect(site,sizeof code,PAGE_EXECUTE_READWRITE,&old)) return false;
    memcpy(site,code,sizeof code);
    FlushInstructionCache(GetCurrentProcess(),site,sizeof code);
    VirtualProtect(site,sizeof code,old,&unused);
    return true;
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

static bool install(bool windowed, UINT hz) {
    base = uintptr_t(GetModuleHandleW(nullptr));
    if (!install9()) record("DX9 window polling unavailable");
    auto make = reinterpret_cast<BYTE*>(base+0x453ed);
    auto draw = reinterpret_cast<BYTE*>(base+0x43d39);
    if (memcmp(make,"\xe8\xe3\x80\x1c\x00",5) || memcmp(draw,"\x8b\x41\x20\xff\xd0",5)) return false;
    createOriginal = reinterpret_cast<decltype(createOriginal)>(base+0x20d4d5);
    borderless = windowed;
    refresh = hz;
    DWORD oldMake, oldDraw, unused;
    if (!VirtualProtect(make,5,PAGE_EXECUTE_READWRITE,&oldMake)) return false;
    if (!VirtualProtect(draw,5,PAGE_EXECUTE_READWRITE,&oldDraw)) {
        VirtualProtect(make,5,oldMake,&unused);
        return false;
    }
    auto redirect = [](BYTE* site, uintptr_t target) {
        DWORD offset = DWORD(target-uintptr_t(site+5));
        site[0] = 0xe8;
        memcpy(site+1,&offset,4);
        FlushInstructionCache(GetCurrentProcess(),site,5);
    };
    redirect(make,uintptr_t(create));
    redirect(draw,uintptr_t(present));
    VirtualProtect(draw,5,oldDraw,&unused);
    VirtualProtect(make,5,oldMake,&unused);
    return true;
}
}
