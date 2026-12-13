#pragma once
#include "raw.h"
#include "menu.h"
#include "latency.h"

template<class T, class Derived>
struct InputProxy : T {
    T* real;
    LONG refs = 1;
    IID type;
    InputProxy(T* native, REFIID iid) : real(native), type(iid) {}
    HRESULT WINAPI QueryInterface(REFIID id, void** out) override {
        const IID unknown = {0,0,0,{0xc0,0,0,0,0,0,0,0x46}};
        if (!out) return E_POINTER;
        if (id != type && id != unknown) return real->QueryInterface(id, out);
        *out = static_cast<T*>(this);
        AddRef();
        return S_OK;
    }
    ULONG WINAPI AddRef() override { return InterlockedIncrement(&refs); }
    ULONG WINAPI Release() override {
        LONG left = InterlockedDecrement(&refs);
        if (!left) {
            auto self = static_cast<Derived*>(this);
            T* native = real;
            self->~Derived();
            native->Release();
            HeapFree(GetProcessHeap(), 0, self);
        }
        return left;
    }
};

struct Mouse final : InputProxy<IDirectInputDevice8A, Mouse> {
    using InputProxy::InputProxy;
    latency::MenuPacer pacer;
    HWND window{};
    bool relative{}, listening{};
    void detach() {
        if (listening) raw::stop();
        listening = false;
    }
    ~Mouse() { detach(); }
    HRESULT WINAPI GetCapabilities(LPDIDEVCAPS a) override {
        return real->GetCapabilities(a);
    }
    HRESULT WINAPI EnumObjects(LPDIENUMDEVICEOBJECTSCALLBACKA a, LPVOID b, DWORD c) override {
        return real->EnumObjects(a, b, c);
    }
    HRESULT WINAPI GetProperty(REFGUID a, LPDIPROPHEADER b) override {
        return real->GetProperty(a, b);
    }
    HRESULT WINAPI SetProperty(REFGUID a, LPCDIPROPHEADER b) override {
        return real->SetProperty(a, b);
    }
    HRESULT WINAPI Acquire() override {
        HRESULT hr = real->Acquire();
        if (hr == DI_OK) detach();
        return hr;
    }
    HRESULT WINAPI Unacquire() override {
        detach();
        return real->Unacquire();
    }
    HRESULT WINAPI GetDeviceState(DWORD size, LPVOID data) override {
        bool mouseState = relative && window && size == sizeof(DIMOUSESTATE2) && data;
        if (mouseState && listening) pacer.before(window, data);
        HRESULT hr = real->GetDeviceState(size, data);
        if (FAILED(hr)) detach();
        else if (mouseState) {
            if (!listening) {
                raw::start(window);
                listening = true;
            }
            auto& state = *static_cast<DIMOUSESTATE2*>(data);
            if (raw::poll(state)) menu::update(window, state);
        }
        return hr;
    }
    HRESULT WINAPI GetDeviceData(DWORD a, LPDIDEVICEOBJECTDATA b, LPDWORD c, DWORD d) override {
        return real->GetDeviceData(a, b, c, d);
    }
    HRESULT WINAPI SetDataFormat(LPCDIDATAFORMAT format) override {
        HRESULT hr = real->SetDataFormat(format);
        if (SUCCEEDED(hr)) {
            detach();
            relative = (format->dwFlags & DIDF_RELAXIS) && format->dwDataSize == sizeof(DIMOUSESTATE2)
                && format->dwNumObjs >= 2 && format->rgodf[0].dwOfs == DIMOFS_X
                && format->rgodf[1].dwOfs == DIMOFS_Y;
        }
        return hr;
    }
    HRESULT WINAPI SetEventNotification(HANDLE event) override {
        return real->SetEventNotification(event);
    }
    HRESULT WINAPI SetCooperativeLevel(HWND hwnd, DWORD flags) override {
        HRESULT hr = real->SetCooperativeLevel(hwnd, flags);
        if (SUCCEEDED(hr)) {
            detach();
            window = hwnd;
        }
        return hr;
    }
    HRESULT WINAPI GetObjectInfo(LPDIDEVICEOBJECTINSTANCEA a, DWORD b, DWORD c) override {
        return real->GetObjectInfo(a, b, c);
    }
    HRESULT WINAPI GetDeviceInfo(LPDIDEVICEINSTANCEA a) override {
        return real->GetDeviceInfo(a);
    }
    HRESULT WINAPI RunControlPanel(HWND a, DWORD b) override {
        return real->RunControlPanel(a, b);
    }
    HRESULT WINAPI Initialize(HINSTANCE a, DWORD b, REFGUID c) override {
        return real->Initialize(a, b, c);
    }
    HRESULT WINAPI CreateEffect(REFGUID a, LPCDIEFFECT b, LPDIRECTINPUTEFFECT *c, LPUNKNOWN d) override {
        return real->CreateEffect(a, b, c, d);
    }
    HRESULT WINAPI EnumEffects(LPDIENUMEFFECTSCALLBACKA a, LPVOID b, DWORD c) override {
        return real->EnumEffects(a, b, c);
    }
    HRESULT WINAPI GetEffectInfo(LPDIEFFECTINFOA a, REFGUID b) override {
        return real->GetEffectInfo(a, b);
    }
    HRESULT WINAPI GetForceFeedbackState(LPDWORD a) override {
        return real->GetForceFeedbackState(a);
    }
    HRESULT WINAPI SendForceFeedbackCommand(DWORD a) override {
        return real->SendForceFeedbackCommand(a);
    }
    HRESULT WINAPI EnumCreatedEffectObjects(LPDIENUMCREATEDEFFECTOBJECTSCALLBACK a, LPVOID b, DWORD c) override {
        return real->EnumCreatedEffectObjects(a, b, c);
    }
    HRESULT WINAPI Escape(LPDIEFFESCAPE a) override {
        return real->Escape(a);
    }
    HRESULT WINAPI Poll() override {
        return real->Poll();
    }
    HRESULT WINAPI SendDeviceData(DWORD a, LPCDIDEVICEOBJECTDATA b, LPDWORD c, DWORD d) override {
        return real->SendDeviceData(a, b, c, d);
    }
    HRESULT WINAPI EnumEffectsInFile(LPCSTR a, LPDIENUMEFFECTSINFILECALLBACK b, LPVOID c, DWORD d) override {
        return real->EnumEffectsInFile(a, b, c, d);
    }
    HRESULT WINAPI WriteEffectToFile(LPCSTR a, DWORD b, LPDIFILEEFFECT c, DWORD d) override {
        return real->WriteEffectToFile(a, b, c, d);
    }
    HRESULT WINAPI BuildActionMap(LPDIACTIONFORMATA a, LPCSTR b, DWORD c) override {
        return real->BuildActionMap(a, b, c);
    }
    HRESULT WINAPI SetActionMap(LPDIACTIONFORMATA a, LPCSTR b, DWORD c) override {
        return real->SetActionMap(a, b, c);
    }
    HRESULT WINAPI GetImageInfo(LPDIDEVICEIMAGEINFOHEADERA a) override {
        return real->GetImageInfo(a);
    }
};

struct InputFactory final : InputProxy<IDirectInput8A, InputFactory> {
    using InputProxy::InputProxy;
    HRESULT WINAPI CreateDevice(REFGUID a, LPDIRECTINPUTDEVICE8A *b, LPUNKNOWN c) override {
        HRESULT hr = real->CreateDevice(a, b, c);
        const GUID systemMouse = {0x6f1d2b60,0xd5a0,0x11cf,{0xbf,0xc7,0x44,0x45,0x53,0x54,0,0}};
        if (SUCCEEDED(hr) && a == systemMouse && !c) {
            const IID mouseIID = {0x54d41080,0xdc15,0x4833,{0xa4,0x1b,0x74,0x8f,0x73,0xa3,0x81,0x79}};
            if (void* mem = HeapAlloc(GetProcessHeap(), 0, sizeof(Mouse)))
                *b = new(mem) Mouse(*b, mouseIID);
        }
        return hr;
    }
    HRESULT WINAPI EnumDevices(DWORD a, LPDIENUMDEVICESCALLBACKA b, LPVOID c, DWORD d) override {
        return real->EnumDevices(a, b, c, d);
    }
    HRESULT WINAPI GetDeviceStatus(REFGUID a) override {
        return real->GetDeviceStatus(a);
    }
    HRESULT WINAPI RunControlPanel(HWND a, DWORD b) override {
        return real->RunControlPanel(a, b);
    }
    HRESULT WINAPI Initialize(HINSTANCE a, DWORD b) override {
        return real->Initialize(a, b);
    }
    HRESULT WINAPI FindDevice(REFGUID a, LPCSTR b, LPGUID c) override {
        return real->FindDevice(a, b, c);
    }
    HRESULT WINAPI EnumDevicesBySemantics(LPCSTR a, LPDIACTIONFORMATA b, LPDIENUMDEVICESBYSEMANTICSCBA c, LPVOID d, DWORD e) override {
        return real->EnumDevicesBySemantics(a, b, c, d, e);
    }
    HRESULT WINAPI ConfigureDevices(LPDICONFIGUREDEVICESCALLBACK a, LPDICONFIGUREDEVICESPARAMSA b, DWORD c, LPVOID d) override {
        return real->ConfigureDevices(a, b, c, d);
    }
};

void attach(void*& obj, REFIID iid) {
    const IID ansi = {0xbf798030,0x483a,0x4da2,{0xaa,0x99,0x5d,0x64,0xed,0x36,0x97,0x00}};
    if (iid != ansi) return;
    if (void* mem = HeapAlloc(GetProcessHeap(), 0, sizeof(InputFactory)))
        obj = new(mem) InputFactory(static_cast<IDirectInput8A*>(obj), iid);
}
