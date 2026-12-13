#pragma once

// One consumer (the game's system mouse). DirectInput already registers the
// mouse with Windows. A second registration would redirect buttons and wheel.
struct Motion {
    LONGLONG x{}, y{};
    bool active{};

    void push(const RAWMOUSE& packet) {
        if (packet.usFlags & MOUSE_MOVE_ABSOLUTE) {
            *this = {};
        } else if (packet.lLastX || packet.lLastY) {
            x += packet.lLastX;
            y += packet.lLastY;
            active = true;
        }
    }

    static LONG axis(LONGLONG value) {
        return value > LONG_MAX ? LONG_MAX : value < LONG_MIN ? LONG_MIN : LONG(value);
    }

    bool read(DIMOUSESTATE2& state) {
        if (!active) return false;
        state.lX = axis(x);
        state.lY = axis(y);
        x = y = 0;
        return true;
    }
};

namespace raw {
SRWLOCK lock = SRWLOCK_INIT;
Motion motion;
HWND game, sink;
HHOOK observer;
bool reported;
ULONGLONG lastMotion;

LRESULT CALLBACK message(int code, WPARAM action, LPARAM data) {
    if (code == HC_ACTION && action == PM_REMOVE) {
        const auto& msg = *reinterpret_cast<const MSG*>(data);
        if (msg.message == WM_INPUT) {
            RAWINPUT input{};
            UINT bytes = sizeof input;
            UINT n = GetRawInputData(reinterpret_cast<HRAWINPUT>(msg.lParam), RID_INPUT,
                                     &input, &bytes, sizeof(RAWINPUTHEADER));
            if (n == UINT(-1) || input.header.dwType == RIM_TYPEMOUSE) {
                HWND foreground = GetForegroundWindow();
                AcquireSRWLockExclusive(&lock);
                if (n == UINT(-1) || n < sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE))
                    motion = {};
                else if (msg.hwnd == sink && game && foreground == game)
                    motion.push(input.data.mouse);
                else if (foreground != game)
                    motion = {};
                ReleaseSRWLockExclusive(&lock);
            }
        }
    }
    return CallNextHookEx(nullptr, code, action, data);
}

void stop() {
    if (observer) UnhookWindowsHookEx(observer);
    observer = nullptr;
    AcquireSRWLockExclusive(&lock);
    game = sink = nullptr;
    motion = {};
    ReleaseSRWLockExclusive(&lock);
}

void start(HWND window) {
    stop();
    RAWINPUTDEVICE devices[32];
    UINT count = 32;
    UINT n = GetRegisteredRawInputDevices(devices, &count, sizeof *devices);
    for (UINT i = 0; n <= 32 && i < n; ++i) {
        const auto& d = devices[i];
        if (d.usUsagePage != 1 || d.usUsage != 2 || !d.hwndTarget) continue;
        DWORD pid = 0;
        DWORD thread = GetWindowThreadProcessId(d.hwndTarget, &pid);
        if (!thread || pid != GetCurrentProcessId()) continue;
        AcquireSRWLockExclusive(&lock);
        game = window;
        sink = d.hwndTarget;
        ReleaseSRWLockExclusive(&lock);
        observer = SetWindowsHookExW(WH_GETMESSAGE, message, nullptr, thread);
        if (observer) {
            record("Raw mouse observing DirectInput WM_INPUT on the game process");
            return;
        }
    }
    record("Raw mouse unavailable, using DirectInput");
}

bool poll(DIMOUSESTATE2& state) {
    HWND foreground = GetForegroundWindow();
    AcquireSRWLockExclusive(&lock);
    // Fall back if a driver or overlay redirects raw input after acquisition.
    ULONGLONG now = GetTickCount64();
    if (motion.x || motion.y) lastMotion = now;
    if (foreground != game || ((state.lX || state.lY) && now - lastMotion > 100))
        motion = {};
    bool used = motion.read(state);
    ReleaseSRWLockExclusive(&lock);
    if (used && !reported) {
        reported = true;
        record("Raw relative mouse counts delivered");
    }
    return used;
}
}
