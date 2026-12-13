#pragma once

namespace menu {
int speed = 100;
bool systemSpeed = true;

// Linear Windows pointer gain with Enhance pointer precision off.
// Keep fractional pixels until the game draws the cursor.
constexpr double pointerGain(int level) {
    if (level < 1 || level > 20) return 1.0;
    if (level <= 2) return level / 32.0;
    if (level <= 10) return (level - 2) / 8.0;
    return 1.0 + (level - 10) / 4.0;
}

double sensitivity() {
    if (!systemSpeed) return 1.0;
    static ULONGLONG refresh;
    static int level = -1;
    ULONGLONG now = GetTickCount64();
    if (now >= refresh) {
        refresh = now + 1000;
        int value = 0;
        if (!SystemParametersInfoW(SPI_GETMOUSESPEED, 0, &value, 0)) value = 0;
        if (value != level) {
            level = value;
            char line[128];
            snprintf(line, sizeof line, "Menu Windows pointer speed %d, linear gain %.5f, trim %d%%",
                     level, pointerGain(level), speed);
            record(level ? line : "Windows mouse speed unavailable, using unit gain");
        }
    }
    return pointerGain(level);
}

float advance(float position, LONG delta, int units, int pixels, double gain) {
    double next = position + double(delta) * units * speed * gain / (100.0 * pixels);
    return next < 0 ? 0.f : next > units ? float(units) : float(next);
}

bool move(DIMOUSESTATE2& state, float visible, float& x, float& y, int width, int height, double gain = 1.0) {
    if (visible != 1.f || !speed || width <= 0 || height <= 0 ||
        !(x >= 0 && x <= 1024 && y >= 0 && y <= 768)) return false;
    x = advance(x, state.lX, 1024, width, gain);
    y = advance(y, state.lY, 768, height, gain);
    // The engine will read the updated script position, then add the
    // DirectInput axes with its own resolution multiplier. Consume them here.
    state.lX = state.lY = 0;
    return true;
}

void update(HWND window, DIMOUSESTATE2& state) {
    if (!speed || (!state.lX && !state.lY) || GetForegroundWindow() != window) return;

    // Only the fingerprinted Steam engine's own input buffer and script slots.
    // Addresses below are offsets from the loaded module, not file offsets.
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (reinterpret_cast<uintptr_t>(&state) != base + 0x2dc698) return;
    auto index = [base](uintptr_t offset) { return *reinterpret_cast<const int*>(base + offset); };
    if (index(0x837d298) != 202 || index(0x837d294) != 203 || index(0x837d260) != 214) return;
    auto vars = reinterpret_cast<float*>(base + 0x83e1998);
    RECT client{};
    if (vars[214] != 1.f || !GetClientRect(window, &client)) return;
    if (move(state, vars[214], vars[202], vars[203], client.right, client.bottom, sensitivity())) {
        static bool reported;
        if (!reported) {
            reported = true;
            record("Menu cursor using resolution-independent raw movement");
        }
    }
}
}
