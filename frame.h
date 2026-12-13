#pragma once

namespace frame {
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
