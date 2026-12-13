#pragma once
#include <math.h>
#include <stdarg.h>

// This manifest describes the English Steam scripts. Generate from verified
// originals on each run so applying twice never scales coordinates twice.
enum Script { Chronos, Viewmodel, Menu, Options, Widgets, Saves, Credits, Hud, Events, Video, Gauges, GameRun, Count };
#define SCRIPT(path, hash) {L"Data\\" path, hash}
static Config scripts[] = {
    SCRIPT(L"Areas\\BIOS90\\Scripts\\chronos.cfg", "232753f7c4e11808c3d924200bbf2444a16dd78de167300a73a41cc60413b40b"),
    SCRIPT(L"Scripts\\description\\weapon.cfg", "08071472b85ddebfdf169742872931d9b9f0da0c4b693f3930ecfea6c7a254b7"),
    SCRIPT(L"Scripts\\menu\\menu.s", "17c5248566909cec90a354c028714266bf72e3aaa6f1ae29df537559f57bc9b5"),
    SCRIPT(L"Scripts\\menu\\menu_options.s", "4083568eb12c676debb096e0dd5c6d42eaa49ffef3e96667e7a8bf557981012e"),
    SCRIPT(L"Scripts\\menu\\menu_gui.s", "daab0e3c2721833497b4b6448e9b3ea9e1b6ebfd84620c71588d190376f941a5"),
    SCRIPT(L"Scripts\\menu\\menu_saveload.s", "bc20337d0e7508e3b64dc7653089da7feb4c6773cffaa6449841c61285938a80"),
    SCRIPT(L"Scripts\\menu\\menu_credits.s", "fe8757e73c3ea7c62878befb1424b47a8fdf2e9462df2104c30c7e5d20e18804"),
    SCRIPT(L"Scripts\\gui\\gui.cfg", "11c37ca00e55f910a4068d5cae46bd425592e5090ed1be657522c7651a59b5e8"),
    SCRIPT(L"Scripts\\gui\\showevent.cfg", "583f7d13946a780d8934c16bf8097a675f9f56c5d83e7619ffe9f3f5f5299b52"),
    SCRIPT(L"Scripts\\gui\\video.cfg", "783812a48d9c3e2bdbadb1f88ecda9d247c0f8f1a94b5a51fddccc8c2d1c67c2"),
    SCRIPT(L"Scripts\\gui\\showweapon.cfg", "65db9a47132e8f6393771c5e3311f0e53b2b7b5ccfeea8edf991027421d5585f"),
    SCRIPT(L"Scripts\\game\\game.s", "e68277135b3fdb4334b1a88ae048d7b6e7c6466c44587a0269997e723112b3fa"),
};
#undef SCRIPT
static_assert(sizeof scripts / sizeof *scripts == Count);

#include "ice.h"

struct Layout {
    double aspect, ui, weaponScale;
    bool movies, liveSync, iceShader;
    int w, h;
};

static double horizontal(double base, double factor) {
    constexpr double halfDegree = 3.141592653589793 / 360;
    return atan(tan(base * halfDegree) * factor) / halfDegree;
}

static bool append(Config& file, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    size_t left = sizeof file.output - file.length;
    int n = vsnprintf(file.output + file.length, left, fmt, args);
    va_end(args);
    if (n < 0 || size_t(n) >= left) return false;
    file.length += n;
    return true;
}

static bool renderLine(Config& file, Script id, int number, const char* raw, const Layout& l) {
    const char* s = raw + strspn(raw, " \t");
    if (!strncmp(s, "//", 2)) return append(file, "%s", raw);
    if (id == GameRun) {
        // Preserve the 16-update minimum on slow PCs. A zero timer after
        // tick 16 means the snapshot is complete or a later save was loaded.
        if (number == 101) return append(file,"float cryo_start_time\r\n%s",raw);
        if (number == 145) return append(file,
            "   if (Takt <= 1) cryo_start_time = 0\r\n"
            "   if (Takt <= 16) cryo_start_time += delta_t\r\n"
            "   if (Takt > 16)\r\n"
            "   if (cryo_start_time > 0) cryo_start_time += delta_t\r\n"
            "   if (AutoSaveAvailable = 0)\r\n"
            "   if (Takt > 16)\r\n"
            "   if (cryo_start_time = 0)\r\n"
            "   {\r\n"
            "      if (new_game=0) call AutoSave\r\n"
            "   }\r\n"
            "   if (Takt >= 16)\r\n"
            "   if (cryo_start_time >= 0.266666)\r\n");
        if (number == 147) return append(file,"%s      cryo_start_time = 0\r\n",raw);
        if (number >= 150 && number <= 154) return true;
        return append(file,"%s",raw);
    }
    // Menu_Main's first_time_run block runs once, before the first hit test.
    // The software cursor always uses the game's 1024 x 768 coordinate space.
    if (id == Menu && number == 966)
        return append(file, "      mouse_pos_x = 512\r\n      mouse_pos_y = 384\r\n%s", raw);
    // This exit cancels Chronos_End_Fov before it can reach its 80° target.
    if (id == Chronos && number == 1191)
        return append(file, "%s  r.fov = 80\r\n", raw);
    // CalcGUIMovement saves ax here. Translate by the extra half-frustum
    // at each gauge's depth before camera rotation, including the 60° heater.
    if (id == Gauges && number == 517 && l.ui < 1) {
        double extra = 1/l.ui - 1;
        return append(file,
            "      vector.x = wp_movex\r\n"
            "      if (gui_index != PlayerCurrentWeapon)\r\n"
            "      {\r\n"
            "         ax = wp_movez * %.7f\r\n"
            "         if (r.fovweapon = 60) ax = wp_movez * %.7f\r\n"
            "         if (wp_movex < 0) vector.x += ax\r\n"
            "         if (wp_movex > 0) vector.x -= ax\r\n"
            "      }\r\n", extra*tan(3.141592653589793/8), extra*tan(3.141592653589793/6));
    }
    // From ctype_Indicator.Init onward these are HUD objects. Keep their
    // authored FOVs when the projection already corrects the aspect ratio.
    if (id == Viewmodel && (number < 1378 || l.ui == 1) && l.weaponScale != 1) {
        int base;
        if (sscanf(s, "r.fovweapon = %d", &base) == 1 && base > 0 && base < 180)
            return append(file, " r.fovweapon = %.5f\r\n", horizontal(base, l.weaponScale));
    }
    // Applying VSync alone must not destroy and recreate the DX10 device.
    if (id == Options && number == 1047 && l.liveSync) {
        if (!append(file, "   if (sys_shadermodel = 4)\r\n   {\r\n"
                          "      if (_sys_vsync != sys_vsync)\r\n      {\r\n"
                          "         push result\r\n         push sys_vsync\r\n"
                          "         sys_vsync = _sys_vsync\r\n         call CheckSysSetEqual\r\n"
                          "         pop sys_vsync\r\n         if (result = 0)\r\n         {\r\n"
                          "            pop result\r\n            ax = _sys_vsync\r\n"
                          "            set_value \"@r.vsync\"\r\n            sys_vsync = _sys_vsync\r\n"
                          "            pop ax\r\n            return\r\n         }\r\n"
                          "         pop result\r\n      }\r\n   }\r\n")) return false;
    }
    // Keep the configured ratio when opening the game's four-choice menu.
    if (id == Options && number == 290) {
        int a = l.w, b = l.h;
        while (b) { int r = a % b; a = b; b = r; }
        return append(file, "   state_text \"%d:%d\"\r\n%s", l.w/a, l.h/a, raw);
    }
    if (id == Options && number == 301)
        return append(file, "   ax = %.7f\r\n", l.aspect);

    // The original movie player uses a 640x360 texture. Fit, never crop.
    if (l.movies) {
        double ratio = l.aspect / (16.0/9);
        double w = ratio > 1 ? 1024 / ratio : 1024;
        double h = ratio < 1 ? 768 * ratio : 768;
        if ((id == Menu && number == 328) || (id == Video && number == 38)) {
            if (!append(file, "  2drect.x = %.4f\r\n  2drect.y = %.4f\r\n  2drect.w = %.4f\r\n  2drect.h = %.4f\r\n",
                        (1024-w)/2, (768-h)/2, w, h)) return false;
            return id != Menu || append(file, "%s", raw);
        }
        if (id == Video && number >= 39 && number <= 41) return true;
        if (id == Hud && number == 555 && ratio >= 1)
            return append(file, "  exit\r\n");
    }
    // Coordinates in the engine's 1024x768 canvas are relative to window.x.
    // The notebook artwork must share the controls' coordinate system.
    // Keep fades, masks and snow full bleed.
    bool ui = (id >= Menu && id <= Credits) || id == Events ||
              (id == Hud && (number == 331 || number == 636));
    if (id == Menu && (number < 410 ||
        (number >= 716 && number < 950) || number == 2176)) ui = false;
    // Menu_LoadingScreen clears the entire back buffer before the save preview.
    if (id == Saves && number == 1216) ui = false;
    if (id == Credits && strstr(s,"render_pic") && number == 327) ui = false;
    if (!ui || l.ui == 1) return append(file, "%s", raw);
    if (id == Menu && ice::enabled && (number == 980 || number == 1121 || number == 1913))
        return true;
    if (id == Menu && ice::enabled && (number == 981 || number == 1122 || number == 1914))
        return append(file,"   call RenderMenu_Ice\r\n");
    if (id == Menu && ice::enabled && number == 440) {
        double width=256.0/ice::stride/l.ui;
        if (width > .999) width=.999;
        return append(file,
            "procedure RenderMenu_Ice\r\n{\r\n   window.x = 0\r\n   window.y = 0\r\n   color_rgba _gui_color\r\n"
            "   %s\r\n   2drect 0, 0, 1024, 768\r\n"
            "   tx_mapping.x1 = %.8f\r\n   tx_mapping.x2 = %.8f\r\n"
            "   render_pic\r\n   tx_mapping.x1 = 0\r\n   tx_mapping.x2 = 1\r\n}\r\n%s",
            l.iceShader ? "current_shader \"CryoFix_Ice\"" :
                          "simpletexture \"interface\\menu\\cryofix_ice.bmp\"",
            (1-width)*.5,(1+width)*.5,raw);
    }
    if (const char* mouse = strstr(s, "= mouse_pos_x"))
        return append(file, "%.*s= (mouse_pos_x - 512)/%.7f + 512%s",
                      int(mouse-s), s, l.ui, mouse + strlen("= mouse_pos_x"));
    if (const char* size = strstr(s, "textsize ")) {
        int width, height;
        if (sscanf(size, "textsize %d, %d", &width, &height) == 2)
            return append(file, "%.*stextsize %.4f, %d\r\n", int(size-s), s, width*l.ui, height);
    }
    bool picture = !strncmp(s, "render_pic", 10);
    if (picture || strstr(s, "printtext ")) {
        if (!append(file, " push window.x\r\n push 2drect.x\r\n"
                          " window.x = (window.x - 512)*%.7f + 512\r\n 2drect.x *= %.7f\r\n",
                    l.ui, l.ui)) return false;
        if (picture && !append(file, " push 2drect.w\r\n 2drect.w *= %.7f\r\n", l.ui)) return false;
        if (!append(file, "%s%s%s pop 2drect.x\r\n pop window.x\r\n", raw,
                    strchr(raw, '\n') ? "" : "\r\n", picture ? " pop 2drect.w\r\n" : "")) return false;
        if (id == Menu && number == 447) {
            // Other menu pages keep their own artwork. Cover the filtered
            // border texel with a small overlap from the matching ice margin.
            double side = 512 * (1 - l.ui);
            double centre = ice::enabled ? 256.0/ice::stride : 1;
            double span = side*centre/(1024*l.ui);
            if (span > .4995-centre/2) span = .4995-centre/2;
            double overlap = ice::enabled ? 2*l.ui : 0;
            for (int right = 0; right <= 1; ++right) {
                double seam = .5+(right ? 1 : -1)*centre*.5;
                double edge = seam + (right ? 1 : -1)*span;
                if (!ice::enabled) {
                    seam = right ? 0.999 : 0.001;
                    edge = right ? 0.984 : 0.020;
                }
                if (!append(file, "   %s\r\n"
                                  "   2drect.x = %.6f\r\n   2drect.w = %.6f\r\n"
                                  "   tx_mapping.x1 = %.6f\r\n   tx_mapping.x2 = %.6f\r\n"
                                  "   render_pic\r\n",
                            l.iceShader ? "current_shader \"CryoFix_Ice\"" :
                            ice::enabled ? "simpletexture \"interface\\menu\\cryofix_ice.bmp\"" : "current_shader \"Background_Main\"",
                            right ? 1024-side-overlap : 0, side+overlap, right ? seam : edge, right ? edge : seam)) return false;
            }
            return append(file, "   2drect 0, 0, 1024, 768\r\n"
                                "   tx_mapping.x1 = 0\r\n   tx_mapping.x2 = 1\r\n");
        }
        return true;
    }
    return append(file, "%s", raw);
}

static bool transform(Script id, const Layout& layout) {
    Config& file = scripts[id];
    int line = 0;
    for (char* p = file.source; *p;) {
        char* next = strchr(p, '\n');
        next = next ? next+1 : p+strlen(p);
        char c = *next;
        *next = 0;
        bool ok = renderLine(file, id, ++line, p, layout);
        *next = c;
        if (!ok) return false;
        p = next;
    }
    return true;
}
