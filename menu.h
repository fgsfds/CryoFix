#pragma once

namespace menu {
int speed = 100;

float advance(float position, LONG delta, int units, int pixels) {
    double next = position + double(delta) * units * speed / (100.0 * pixels);
    return next < 0 ? 0.f : next > units ? float(units) : float(next);
}

bool move(DIMOUSESTATE2& state, float visible, float& x, float& y, int width, int height) {
    if (visible != 1.f || !speed || width <= 0 || height <= 0 ||
        !(x >= 0 && x <= 1024 && y >= 0 && y <= 768)) return false;
    x = advance(x, state.lX, 1024, width);
    y = advance(y, state.lY, 768, height);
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
    if (!GetClientRect(window, &client)) return;
    if (move(state, vars[214], vars[202], vars[203], client.right, client.bottom)) {
        static bool reported;
        if (!reported) {
            reported = true;
            record("Menu cursor using resolution-independent raw movement");
        }
    }
}
}
