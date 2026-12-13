#pragma once

// At startup, validate all renderer sites and prepare all scripts before
// changing any code. A failed permission change must leave the game intact.
struct RenderEdits {
    struct Edit {
        BYTE* site;
        DWORD length, protection;
        BYTE code[24];
    };
    Edit edits[12]{}; // DX9 Present, DX10 create/present, timer, three clock sites, audio fade, HUD, world and two debug overlay calls
    unsigned count{};

    bool fits(unsigned n) const { return n <= sizeof edits / sizeof *edits - count; }

    template<size_t N>
    bool add(BYTE* site, const BYTE (&code)[N]) {
        static_assert(N <= sizeof(Edit::code));
        if (!fits(1)) return false;
        auto& edit = edits[count++];
        edit.site = site;
        edit.length = N;
        memcpy(edit.code, code, N);
        return true;
    }

    bool apply() {
        unsigned writable = 0;
        for (; writable < count; ++writable) {
            auto& e = edits[writable];
            if (!VirtualProtect(e.site,e.length,PAGE_EXECUTE_READWRITE,&e.protection)) break;
        }
        bool ok = writable == count;
        if (ok) for (unsigned i=0; i<count; ++i) {
            auto& e = edits[i];
            memcpy(e.site,e.code,e.length);
            FlushInstructionCache(GetCurrentProcess(),e.site,e.length);
        }
        // Reverse order also handles multiple sites on the same page.
        while (writable) {
            auto& e = edits[--writable];
            DWORD unused;
            VirtualProtect(e.site,e.length,e.protection,&unused);
        }
        return ok;
    }
};
