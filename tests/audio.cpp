#include "../identity.h"
#include <mmdeviceapi.h>
#include <audioclient.h>

static void record(const char*) {}
static void ensureConfiguration() {}
#include "../audio.h"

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
    puts("Audio queue, stereo passthrough and disconnect checks passed");
}
