#pragma once

// FMOD Ex 4.18.09, x86. Keep its event system and mixer running even
// when Windows has no render endpoint. Only the output client is replaced.
static void ensureConfiguration();
namespace audio {
using ReadAudio = int (WINAPI*)(void*, float*, float*, unsigned, int, int);
struct Description {
    char name[32];
    unsigned version;
    int channels;
    void *create, *release, *reset;
    ReadAudio read;
    void* unused[32];
};

constexpr unsigned capacity = 16384;
struct Queue {
    float samples[capacity * 2]{};
    unsigned head{}, count{};
    SRWLOCK lock = SRWLOCK_INIT;

    void push(const float* src, unsigned frames) {
        if (frames > capacity || !TryAcquireSRWLockExclusive(&lock)) return;
        if (frames + count > capacity) head = count = 0;
        unsigned tail = (head + count) % capacity;
        unsigned first = frames < capacity-tail ? frames : capacity-tail;
        memcpy(samples+2*tail, src, first*8);
        memcpy(samples, src+2*first, (frames-first)*8);
        count += frames;
        ReleaseSRWLockExclusive(&lock);
    }
    unsigned pop(float* dst, unsigned frames, unsigned threshold) {
        AcquireSRWLockExclusive(&lock);
        if (threshold > capacity) threshold = capacity;
        unsigned used = count < threshold ? 0 : (count < frames ? count : frames);
        unsigned first = used < capacity-head ? used : capacity-head;
        memcpy(dst, samples+2*head, first*8);
        memcpy(dst+2*first, samples, (used-first)*8);
        head = (head+used) % capacity;
        count -= used;
        ReleaseSRWLockExclusive(&lock);
        memset(dst+2*used, 0, (frames-used)*8);
        return used;
    }
    void clear() {
        AcquireSRWLockExclusive(&lock);
        head = count = 0;
        ReleaseSRWLockExclusive(&lock);
    }
};
Queue queue;
volatile LONG rate, block, listening;
HANDLE wake, initialized;
volatile LONG available;

static void signalStartup(bool ok) {
    InterlockedExchange(&available,ok);
    SetEvent(initialized);
}

int WINAPI mix(void*, float* input, float* output, unsigned frames, int inChannels, int outChannels) {
    if (!input || !output || inChannels != outChannels) return 0;
    if (input != output) memcpy(output, input, frames * inChannels * sizeof(float));
    if (inChannels == 2 && listening) {
        InterlockedExchange(&block, LONG(frames));
        queue.push(input, frames);
    }
    return 0;
}

struct Stream {
    IAudioClient* client{};
    IAudioRenderClient* render{};
    UINT32 size{};
    bool primed{}, reported{};

    void close() {
        InterlockedExchange(&listening, 0);
        if (client) client->Stop();
        if (render) render->Release();
        if (client) client->Release();
        client = nullptr;
        render = nullptr;
        primed = reported = false;
        queue.clear();
    }

    bool open(IMMDevice* device, DWORD hz) {
        WAVEFORMATEX fmt{WAVE_FORMAT_IEEE_FLOAT, 2, hz, hz*8, 8, 32, 0};
        DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM;
        if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr,
                                    reinterpret_cast<void**>(&client))) ||
            FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 600000, 0, &fmt, nullptr)) ||
            FAILED(client->GetBufferSize(&size)) || FAILED(client->SetEventHandle(wake)) ||
            FAILED(client->GetService(__uuidof(IAudioRenderClient), reinterpret_cast<void**>(&render))) ||
            FAILED(client->Start())) {
            close();
            return false;
        }
        InterlockedExchange(&listening, 1);
        return true;
    }

    bool fill(DWORD hz) {
        UINT32 padding;
        if (FAILED(client->GetCurrentPadding(&padding))) return false;
        UINT32 target = hz/40;
        if (target > size) target = size;
        if (padding >= target) return true;
        UINT32 frames = target - padding;
        BYTE* data;
        if (FAILED(render->GetBuffer(frames, &data))) return false;
        float* dst = reinterpret_cast<float*>(data);
        unsigned used = queue.pop(dst, frames, primed ? 0 : unsigned(block) + frames);
        primed = used == frames;
        bool signal = false;
        if (!reported) for (unsigned i = 0; i < used*2; ++i)
            if (dst[i] > 0.0001f || dst[i] < -0.0001f) { signal = true; break; }
        if (FAILED(render->ReleaseBuffer(frames, used ? 0 : AUDCLNT_BUFFERFLAGS_SILENT))) return false;
        if (signal) {
            reported = true;
            record("Audio: non-silent game mix delivered to Windows");
        }
        return true;
    }
};

DWORD WINAPI outputThread(void*) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
        signalStartup(false);
        return 1;
    }
    IMMDeviceEnumerator* devices = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&devices)))) {
        record("Audio: endpoint enumeration unavailable");
        signalStartup(false);
        CoUninitialize();
        return 1;
    }
    record("Audio: following Windows default playback device");
    signalStartup(true);
    Stream stream;
    LPWSTR last = nullptr;
    ULONGLONG next = 0;
    LONG hz = 0;
    bool waiting = false;
    for (;;) {
        ULONGLONG now = GetTickCount64();
        if (!rate && !hz) { WaitForSingleObject(wake, INFINITE); continue; }
        if (now >= next || hz != rate) {
            next = now + 500;
            LONG desired = rate;
            IMMDevice* device = nullptr;
            LPWSTR id = nullptr;
            if (desired && SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &device)))
                device->GetId(&id);
            if (!id || !last || wcscmp(last, id) || hz != desired || !stream.client) {
                stream.close();
                hz = desired;
                if (id && stream.open(device, hz)) {
                    record("Audio: Windows default output connected");
                    waiting = false;
                } else if (!waiting) {
                    record("Audio: waiting for Windows default output");
                    waiting = true;
                }
            }
            CoTaskMemFree(last);
            last = id;
            if (device) device->Release();
        }
        if (stream.client && !stream.fill(hz)) stream.close();
        WaitForSingleObject(wake, stream.client ? 40 : 500);
    }
}
using Version = int (WINAPI*)(void*, unsigned*);
using Settings = int (WINAPI*)(void*, float, float, float);
using Close = int (WINAPI*)(void*);
Version version;
Settings settings;
Close shutdown;
int (WINAPI* setOutput)(void*,int);
int (WINAPI* getFormat)(void*,int*,int*,int*,int*,int*,int*);
int (WINAPI* createDSP)(void*,Description*,void**);
int (WINAPI* addDSP)(void*,void*,void**);
void* mixer;
Description desc{};

static void resetMixer() {
    mixer = nullptr;
    InterlockedExchange(&rate,0);
    InterlockedExchange(&block,0);
    queue.clear();
    SetEvent(wake);
}

int WINAPI start(void* system, unsigned* value) {
    ensureConfiguration();
    int rc = version(system,value);
    if (!initialized || rc || !value || *value != 0x41809) return rc;
    // The game calls getVersion once per EventSystem creation. Loading
    // releases the old mixer through the event API without System::close.
    // Even the same address may now refer to a new FMOD system.
    if (mixer) {
        record("Audio: game recreated FMOD, resetting mixer attachment");
        resetMixer();
    }
    // Only switch FMOD to silent output once the worker can follow devices.
    // No endpoint is required yet. The user may connect one after startup.
    if (WaitForSingleObject(initialized,2000) != WAIT_OBJECT_0 || !available) {
        record("Audio: worker unavailable, keeping original FMOD output");
        return rc;
    }
    if (!setOutput(system, 2)) {
        mixer = system;
        record("Audio: persistent FMOD mixer selected");
    }
    return rc;
}

int WINAPI attach(void* system, float a, float b, float c) {
    int rc = settings(system,a,b,c);
    if (!wake || system != mixer || rate) return rc;
    int hz = 0, channels = 0;
    void* dsp = nullptr;
    void* connection = nullptr;
    strcpy(desc.name, "CryoFix stereo output");
    desc.version = 1;
    desc.read = mix;
    if (getFormat(system,&hz,nullptr,&channels,nullptr,nullptr,nullptr) || channels != 2 ||
        hz < 8000 || hz > 192000 || createDSP(system,&desc,&dsp) || addDSP(system,dsp,&connection)) {
        record("Audio: stereo mixer attachment failed");
        return rc;
    }
    InterlockedExchange(&rate,hz);
    SetEvent(wake);
    record("Audio: FMOD stereo mixer attached");
    return rc;
}

int WINAPI stop(void* system) {
    if (wake && system == mixer) resetMixer();
    return shutdown(system);
}

void install(const wchar_t* ini) {
    if (!GetPrivateProfileIntW(L"Audio",L"FollowDefaultDevice",1,ini)) return;
    auto lib = GetModuleHandleW(L"fmodex.dll");
    wchar_t file[MAX_PATH];
    char digest[65]{};
    DWORD length = lib ? GetModuleFileNameW(lib,file,MAX_PATH) : 0;
    if (!length || length >= MAX_PATH || !fingerprint(file,digest) ||
        strcmp(digest,"74ee8b333bb4055b554b4da716dc6b925341728a8f228be0d824a92dc473a6f1")) return;
    setOutput = loadProc<decltype(setOutput)>(lib,"FMOD_System_SetOutput");
    getFormat = loadProc<decltype(getFormat)>(lib,"FMOD_System_GetSoftwareFormat");
    createDSP = loadProc<decltype(createDSP)>(lib,"FMOD_System_CreateDSP");
    addDSP = loadProc<decltype(addDSP)>(lib,"FMOD_System_AddDSP");
    if (!setOutput || !getFormat || !createDSP || !addDSP) return;
    wake = CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if (!wake) return;
    initialized = CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HANDLE thread = initialized ? CreateThread(nullptr,0,outputThread,nullptr,0,nullptr) : nullptr;
    if (!thread) {
        if (initialized) CloseHandle(initialized);
        CloseHandle(wake);
        initialized = wake = nullptr;
        return;
    }
    CloseHandle(thread);
}

void bind(BYTE* base) {
    auto lib = GetModuleHandleW(L"fmodex.dll");
    if (!lib) return;
    auto v = reinterpret_cast<Version*>(base+0x8464e78);
    auto s = reinterpret_cast<Settings*>(base+0x8464e8c);
    auto q = reinterpret_cast<Close*>(base+0x8464ec4);
    version = *v;
    settings = *s;
    shutdown = *q;
    if (uintptr_t(version) != uintptr_t(GetProcAddress(lib,"?getVersion@System@FMOD@@QAG?AW4FMOD_RESULT@@PAI@Z")) ||
        uintptr_t(settings) != uintptr_t(GetProcAddress(lib,"?set3DSettings@System@FMOD@@QAG?AW4FMOD_RESULT@@MMM@Z")) ||
        uintptr_t(shutdown) != uintptr_t(GetProcAddress(lib,"?close@System@FMOD@@QAG?AW4FMOD_RESULT@@XZ"))) return;
    DWORD old;
    if (!VirtualProtect(base+0x8464000,4096,PAGE_READWRITE,&old)) return;
    *v = start;
    *s = attach;
    *q = stop;
    VirtualProtect(base+0x8464000,4096,old,&old);

}
}
