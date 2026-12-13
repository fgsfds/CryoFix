#pragma once

namespace frame {
// Keep the engine's script ABI (whole milliseconds), but do not discard
// the fractional part of every frame. Seconds are already time-scaled.
struct SimulationClock {
    double remainder{};

    int advance(float& seconds, float scale) {
        float minimum = 0.001f;
        if (scale > 0 && scale < 1) minimum *= scale;
        if (!(seconds >= minimum)) seconds = minimum;
        if (seconds > 0.2f) seconds = 0.2f;
        double elapsed = double(seconds) * 1000.0 + remainder;
        int whole = int(elapsed);
        remainder = elapsed - whole;
        return whole;
    }
};

// Keep the low bits lost when the engine publishes a float to scripts.
// A load or set_totaltime command can replace that float between updates.
struct GameTime {
    double total{};
    float published{};
    void advance(float& current, float dt) {
        if (current != published) total = current;
        total += dt;
        current = published = float(total);
    }
};

struct StartupFade {
    float gain{};
    void advance(float dt, DWORD tick, bool restored) {
        // Loading a save restores its tick index. Preserve the engine's
        // existing fade position on that discontinuity only.
        if (restored) gain = tick >= 30 ? 1.f : tick / 30.f;
        // 30 original updates at 60 Hz. Keep later scripted fades intact.
        gain += 2.f * dt;
        if (gain >= 1.f) gain = 1.f;
    }
};

struct Limiter {
    LONGLONG period{}, deadline{};

    void configure(UINT fps, LONGLONG frequency) {
        period = fps >= 10 && fps <= 1000 ? (frequency + fps/2) / fps : 0;
        deadline = 0;
    }

    // Schedule against the last deadline so scheduler jitter does not
    // accumulate. Do not try to catch up after a stall or a loading screen.
    LONGLONG waitTicks(LONGLONG now) {
        if (!period) return 0;
        if (!deadline || now >= deadline + period) deadline = now;
        auto wait = deadline - now;
        deadline += period;
        return wait > 0 ? wait : 0;
    }
};

struct Rate {
    ULONGLONG start{};
    unsigned count{}, fps{};

    void tick(ULONGLONG now, ULONGLONG frequency) {
        auto elapsed = now - start;
        if (!start || elapsed >= frequency * 2) {
            start = now;
            fps = count = 0;
        } else {
            ++count;
            if (elapsed < frequency / 2) return;
            fps = unsigned((count * frequency + elapsed / 2) / elapsed);
            start = now;
            count = 0;
        }
    }
};

struct Shortcut {
    bool held{};
    bool pressed(bool alt, bool f4) {
        bool fire = alt && f4 && !held;
        held = f4;
        return fire;
    }
};
}
