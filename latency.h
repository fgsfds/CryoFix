#pragma once

namespace latency {
bool enabled = true;

constexpr bool eligible(bool option, bool foreground, float visible, uintptr_t rendererType) {
    return option && foreground && visible == 1.f && rendererType == 0x27f734;
}

// The raw input thread keeps collecting packets during this wait. Sample
// buttons and movement together afterwards, before the next menu draw.
struct MenuPacer {
    HANDLE timer{};
    LARGE_INTEGER frequency{};
    bool disabled{}, reported{};
    unsigned timeouts{};

    ~MenuPacer() {
        if (timer) CloseHandle(timer);
    }

    void disable() {
        disabled = true;
        record("Menu GPU pacing unavailable or too slow, using normal polling");
    }

    void before(HWND window, void* buffer) {
        if (!enabled || disabled) return;
        // The proxy only wraps fingerprinted Steam builds. Verify the input
        // buffer, show_mouse slot and D3D9 renderer before reading its device.
        auto base = uintptr_t(GetModuleHandleW(nullptr));
        if (uintptr_t(buffer) != base + 0x2dc698 ||
            *reinterpret_cast<const int*>(base + 0x837d260) != 214) return;
        float visible = reinterpret_cast<const float*>(base + 0x83e1998)[214];
        if (visible != 1.f) return;
        auto renderer = *reinterpret_cast<const uintptr_t*>(base + 0x2dc890);
        if (!renderer || !eligible(enabled, GetForegroundWindow() == window, visible,
                *reinterpret_cast<const uintptr_t*>(renderer) - base)) return;
        auto device = *reinterpret_cast<IDirect3DDevice9**>(renderer + 0x21c);
        if (!device) return;
        if (!timer) {
            constexpr DWORD highResolution = 0x2;
            timer = CreateWaitableTimerExW(nullptr, nullptr, highResolution,
                                           TIMER_MODIFY_STATE | SYNCHRONIZE);
            if (!timer || !QueryPerformanceFrequency(&frequency)) return disable();
        }

        // Release every query in the same poll so device resets never have
        // an outstanding application reference to a previous frame's query.
        IDirect3DQuery9* event = nullptr;
        if (FAILED(device->CreateQuery(D3DQUERYTYPE_EVENT, &event)) || !event) return disable();
        LARGE_INTEGER start{}, now{}, due{};
        QueryPerformanceCounter(&start);
        due.QuadPart = -2500; // 250 microseconds in relative 100 ns units
        HRESULT hr = event->Issue(D3DISSUE_END);
        if (SUCCEEDED(hr)) {
            hr = event->GetData(nullptr, 0, D3DGETDATA_FLUSH);
            while (hr == S_FALSE) {
                QueryPerformanceCounter(&now);
                if ((now.QuadPart - start.QuadPart) * 1000 >= 5 * frequency.QuadPart) break;
                if (!SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE) ||
                    WaitForSingleObject(timer, 2) != WAIT_OBJECT_0) break;
                hr = event->GetData(nullptr, 0, D3DGETDATA_FLUSH);
            }
        }
        event->Release();
        if (FAILED(hr)) return disable();
        if (hr == S_FALSE) {
            if (++timeouts >= 8) disable();
            return;
        }
        timeouts = 0;
        if (!reported) {
            reported = true;
            record("Low-latency menu polling active (D3D9 event query)");
        }
    }
};
}
