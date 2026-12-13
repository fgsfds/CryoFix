#pragma once

namespace latency {
// All durations below are in 100 ns units, like SetWaitableTimer.
constexpr LONGLONG millisecond = 10000;

struct Budget {
    LONGLONG spent{};
    LONGLONG consume() {
        auto remaining = spent < millisecond ? millisecond - spent : 0;
        spent = 0;
        return remaining;
    }
};

static bool delay(LONGLONG duration) {
    constexpr DWORD highResolution = 0x2;
    static HANDLE timer = CreateWaitableTimerExW(nullptr,nullptr,highResolution,
                                                 TIMER_MODIFY_STATE | SYNCHRONIZE);
    LARGE_INTEGER due{};
    due.QuadPart = -duration;
    return timer && SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)
        && WaitForSingleObject(timer,DWORD(duration / millisecond) + 5) == WAIT_OBJECT_0;
}

// Classic D3D9 lacks DXGI's queue limit. Mark the end of the GPU work,
// let Present do its normal blocking first, then check the marker.
// Never keep a device or query reference across frames or resets.
struct Pacer9 {
    unsigned retry{};
    bool reported{};

    IDirect3DQuery9* mark(IDirect3DDevice9* device) {
        if (retry) {
            --retry;
            return nullptr;
        }
        IDirect3DQuery9* query = nullptr;
        if (SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_EVENT,&query)) && query) {
            if (SUCCEEDED(query->Issue(D3DISSUE_END))) return query;
            query->Release();
        }
        retry = 300;
        return nullptr;
    }

    LONGLONG finish(IDirect3DQuery9* query, HRESULT result, bool menu) {
        if (!query) return 0;
        LONGLONG elapsed = 0;
        if (result == S_OK) {
            static LARGE_INTEGER frequency{};
            if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
            LARGE_INTEGER start{}, now{};
            QueryPerformanceCounter(&start);
            HRESULT status = query->GetData(nullptr,0,D3DGETDATA_FLUSH);
            // Leave room for the last poll and scheduler overhead.
            const LONGLONG limit = menu ? 5 * millisecond : millisecond;
            constexpr LONGLONG poll = 2000;
            while (status == S_FALSE && elapsed + poll <= limit) {
                if (!delay(poll)) {
                    retry = 300;
                    break;
                }
                status = query->GetData(nullptr,0,D3DGETDATA_FLUSH);
                QueryPerformanceCounter(&now);
                elapsed = (now.QuadPart-start.QuadPart)*10000000/frequency.QuadPart;
            }
            if (FAILED(status)) retry = 300;
            if (status == S_OK && !reported) {
                reported = true;
                record("DX9 GPU pacing active");
            }
        }
        query->Release();
        return elapsed;
    }
};
}
