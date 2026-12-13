#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <limits.h>
#include <stdio.h>

void record(const char*) {}
#include "../raw.h"

int main() {
    Motion motion;
    DIMOUSESTATE2 state{7, 8, -120, {0x80, 0, 0x80}};
    if (motion.read(state) || state.lX != 7 || state.lY != 8) return 1;

    RAWMOUSE packet{};
    packet.lLastX = -3;
    packet.lLastY = 2;
    for (int i = 0; i < 100; ++i) motion.push(packet);
    if (!motion.read(state) || state.lX != -300 || state.lY != 200) return 2;
    if (state.lZ != -120 || state.rgbButtons[0] != 128 || state.rgbButtons[2] != 128) return 3;
    state.lX = 5;
    if (!motion.read(state) || state.lX || state.lY) return 4;

    packet.lLastX = -300;
    packet.lLastY = 200;
    motion.push(packet);
    if (!motion.read(state) || state.lX != -300 || state.lY != 200) return 5;
    motion.push(packet);
    packet.usFlags = MOUSE_MOVE_ABSOLUTE;
    motion.push(packet);
    if (motion.read(state)) return 6;
    packet.usFlags = 0;
    packet.lLastX = LONG_MAX;
    packet.lLastY = LONG_MIN;
    motion.push(packet);
    motion.push(packet);
    if (!motion.read(state) || state.lX != LONG_MAX || state.lY != LONG_MIN) return 7;
    raw::motion.push(packet);
    raw::stop();
    if (raw::motion.read(state)) return 8;
    puts("Raw mouse checks passed");
}
