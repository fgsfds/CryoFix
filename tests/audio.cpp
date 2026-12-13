#include "../identity.h"
#include <mmdeviceapi.h>
#include <audioclient.h>

static void record(const char*) {}
static void ensureConfiguration() {}
#include "../audio.h"

static int WINAPI fakeVersion(void*, unsigned* value) { *value=0x41809; return 0; }
static int selections;
static int WINAPI fakeOutput(void*,int) { ++selections; return 0; }

static int attachments;
static int WINAPI fakeSettings(void*, float, float, float) { return 0; }
static int WINAPI fakeFormat(void*, int* hz, int*, int* channels, int*, int*, int*) {
    *hz=48000;
    *channels=2;
    return 0;
}
static int WINAPI fakeCreate(void* system, audio::Description*, void** dsp) {
    *dsp=system;
    return 0;
}
static int WINAPI fakeAdd(void* system, void* dsp, void**) {
    if (system!=dsp) return 1;
    ++attachments;
    return 0;
}
static int WINAPI fakeClose(void*) { return 0; }

int main() {
    using namespace audio;
    float in[]{1,2,3,4,5,6}, out[8]{};
    mix(nullptr,in,out,3,2,2);
    if (queue.count || memcmp(in,out,sizeof in)) return 1;
    listening = 1;
    queue.head = capacity-1;
    mix(nullptr,in,out,3,2,2);
    if (block != 3 || queue.pop(out,2,4) || queue.count != 3) return 2;
    if (queue.pop(out,2,3) != 2 || memcmp(in,out,4*sizeof(float))) return 3;
    if (queue.pop(out,2,0) != 1 || out[0]!=5 || out[1]!=6 || out[2] || out[3]) return 4;
    queue.push(in,3);
    Stream stream;
    stream.close();
    if (listening || queue.count) return 5;
    queue.count=capacity;
    if (queue.pop(out,2,capacity+2)!=2) return 9;
    queue.clear();
    version=fakeVersion;
    setOutput=fakeOutput;
    unsigned value{};
    initialized=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if (!initialized) return 6;
    signalStartup(false);
    if (start(&stream,&value) || selections || mixer) return 7;
    signalStartup(true);
    if (start(&stream,&value) || selections!=1 || mixer!=&stream) return 8;
    wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if (!wake) return 10;
    settings=fakeSettings;
    getFormat=fakeFormat;
    createDSP=fakeCreate;
    addDSP=fakeAdd;
    audio::shutdown=fakeClose;
    // Load without a playback device, then rebuild twice without System::close.
    // FMOD may recycle its system pointer. Repeated settings are not a reload.
    attach(&stream,1,1,1);
    attach(&stream,1,1,1);
    if (attachments!=1 || rate!=48000) return 11;
    for (int i=0;i<2;++i) {
        void* current = i ? static_cast<void*>(&value) : static_cast<void*>(&stream);
        queue.push(in,3);
        if (start(current,&value) || rate || queue.count || mixer!=current) return 12;
        if (attach(current,1,1,1) || rate!=48000 || attachments!=2+i) return 13;
    }
    listening=1;
    desc.read(nullptr,in,out,3,2,2);
    if (queue.pop(out,3,0)!=3 || memcmp(in,out,sizeof in)) return 14;
    stop(&stream);
    if (!rate || mixer!=&value) return 15;
    stop(&value);
    if (rate || mixer || block) return 16;
    CloseHandle(wake);
    CloseHandle(initialized);
    puts("Audio queue, stereo passthrough, mixer reload and disconnect checks passed");
}
