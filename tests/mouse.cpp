#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <limits.h>
#include <math.h>
#include <d3d9.h>
#include <d3d10.h>
#include <stdio.h>
#include <initializer_list>

void record(const char*) {}
#include "../frame.h"
#include "../raw.h"
#include "../menu.h"

#include "../renderer.h"

int main() {
    for (int fps : {60, 120, 144, 165, 220, 240, 360}) {
        frame::GameTime timer;
        frame::StartupFade fade;
        float now = 0, step = 1.f / fps;
        for (int i = 1; i <= fps * 1800; ++i) {
            timer.advance(now,step);
            fade.advance(step,i-1,i==1);
            float expected = i*2 < fps ? 2.f*i/fps : 1.f;
            if (fabsf(fade.gain - expected) > 0.00001f) return 40;
        }
        if (fabsf(now - 1800.f) > 0.0002f) return 41;
        fade.advance(step,0,true);
        if (fade.gain != step*2) return 43;
        fade.advance(step,27049,true);
        if (fade.gain != 1.f) return 44;
        now = 7.f;
        timer.advance(now,step);
        if (now != 7.f + step) return 42;
        for (float scale : {1.f, 0.5f, 0.1f}) {
            frame::SimulationClock clock;
            int sum = 0;
            for (int i = 0; i < fps * 10; ++i) {
                float seconds = scale / fps;
                sum += clock.advance(seconds,scale);
                if (seconds != scale / fps || clock.remainder < 0 || clock.remainder >= 1) return 31;
            }
            if (abs(sum - int(scale*10000)) > 1) return 32;
        }
    }
    // Vary render time across a scale change. Zero-ms ticks must carry
    // into later frames, even when most steps take less than one ms.
    frame::SimulationClock varying;
    int elapsed = 0;
    double expectedMs = 0;
    for (int i=0; i<10000; ++i) {
        float scale = (i % 37 < 20) ? 0.1f : 1.f;
        float seconds = scale / (120 + i % 133);
        elapsed += varying.advance(seconds,scale);
        expectedMs += double(seconds) * 1000;
        if (expectedMs-elapsed < -0.001 || expectedMs-elapsed > 1.001) return 37;
    }
    frame::SimulationClock clock;
    float dt = 0.4f;
    if (clock.advance(dt,1.f) != 200 || dt != 0.2f) return 33;
    dt = 0.0002f;
    if (clock.advance(dt,1.f) != 1 || dt != 0.001f) return 34;
    frame::Limiter cap;
    for (UINT fps : {0u, 9u, 1001u, ~0u}) {
        cap.configure(fps,120000);
        if (cap.waitTicks(1000) || cap.waitTicks(1100)) return 35;
    }
    cap.configure(120,120000);
    if (cap.waitTicks(1000) || cap.waitTicks(1500) != 500 ||
        cap.waitTicks(2700) != 300 || cap.waitTicks(9000) ||
        cap.waitTicks(9800) != 200) return 36;
    renderer::showFPS = true;
    renderer::presented(S_OK,9,0);
    if (!renderer::rate.start) return 26;
    renderer::rate.fps = 90;
    renderer::presented(D3DERR_DEVICELOST,9,0);
    if (renderer::rate.start || renderer::rate.fps) return 27;
    renderer::presented(S_OK,10,1,DXGI_PRESENT_TEST);
    if (renderer::rate.start) return 28;
    renderer::presented(S_OK,10,1);
    if (!renderer::rate.start) return 29;
    renderer::presented(DXGI_STATUS_OCCLUDED,10,1);
    if (renderer::rate.start) return 30;
    latency::Budget budget;
    if (budget.consume() != 10000) return 23;
    budget.spent = 3500;
    if (budget.consume() != 6500 || budget.consume() != 10000) return 24;
    budget.spent = 13000;
    if (budget.consume() != 0 || budget.consume() != 10000) return 25;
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
    float x = 512, y = 384;
    state.lX = state.lY = 15;
    if (menu::move(state, 0, x, y, 2560, 1440) || state.lX != 15 || state.lY != 15) return 9;
    if (!menu::move(state, 1, x, y, 2560, 1440) || x != 518 || y != 392) return 10;
    if (state.lX || state.lY || state.lZ != -120 || state.rgbButtons[0] != 128) return 11;
    state.lX = -10;
    state.lY = 10;
    if (!menu::move(state, 1, x, y, 1024, 768, 2.0) || x != 498 || y != 412) return 12;
    state.lX = LONG_MAX;
    state.lY = LONG_MIN;
    if (!menu::move(state, 1, x, y, 1920, 1080) || x != 1024 || y != 0) return 13;
    state.lX = LONG_MAX;
    if (menu::move(state, 1, x, y, 0, 1080) || state.lX != LONG_MAX) return 14;
    constexpr double expected[] = {1, .03125, .0625, .125, .25, .375, .5, .625, .75, .875,
                                   1, 1.25, 1.5, 1.75, 2, 2.25, 2.5, 2.75, 3, 3.25, 3.5, 1};
    for (int level = 0; level <= 21; ++level)
        if (menu::pointerGain(level) != expected[level]) return 15;
    x = y = 0;
    for (int i = 0; i < 8; ++i) {
        state.lX = state.lY = 1;
        if (!menu::move(state, 1, x, y, 2560, 1440, menu::pointerGain(8))) return 16;
    }
    if (x < 2.3999f || x > 2.4001f || y < 3.1999f || y > 3.2001f) return 17;
    frame::Rate rate;
    for (unsigned i=0; i<=60; ++i) rate.tick(1+i*100,12000);
    if (rate.fps != 120) return 19;
    for (unsigned i=1; i<=30; ++i) rate.tick(6001+i*200,12000);
    if (rate.fps != 60) return 20;
    rate.tick(40001,12000);
    if (rate.fps != 0) return 21;
    frame::Shortcut key;
    if (key.pressed(true,false) || !key.pressed(true,true) || key.pressed(true,true)
        || key.pressed(false,false) || key.pressed(false,true) || key.pressed(true,true)) return 22;
    puts("Simulation clock, frame limiter, mouse, FPS counter and Alt+F4 checks passed");
}
