// DuskDial - GTA VI custom speedometer for ViceHook. Design spec: ../preview.html (same keys in config.ini).
// Draws with drawPoly/drawLine/drawText; speed from GET_ENTITY_SPEED. In-game settings panel (toggle key, default F12):
// Up/Down row, Left/Right change value, Enter action (color rows: Enter switches H/S/V), PageUp/PageDown or Tab: tab.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <initializer_list>
#include "updater/dd_updater.h"
#include "updater/dd_update_config.h"
#include <time.h>

#include "natives.h"
#include "logo_data.h"

static HMODULE g_module;
static char g_ini[MAX_PATH];
static const char* kSec = "Speedometer";
static const float kPi = 3.14159265f;

// ---------------------------------------------------------------- LOOK TABLE
// Every geometry constant of the dial, in design units (500 canvas, dial radius 235, origin = dial center).
// Mirrors preview.html (draw()). Calibrated against video frames; change numbers here only.
struct Look {
    float R = 234.1f, sweepHalf = 135.f;          // body radius, half sweep (deg): 0 at -135, max at +135
    float ringCenterR = 234.1f;                  // ring centre radius (ring width is a setting)
    float trackR = 205.5f, trackW = 12.5f;       // track + fill band centre / width
    float trackFromDeg = -90.f;                  // track + fill start (9 o'clock)
    float tickMajorIn = 178.f, tickMajorMid = 191.f, tickOuter = 211.f, tickMinorIn = 190.5f;
    float majorW = 3.8f, minorW = 2.4f, outerAlpha = .62f, minorAlpha = .55f;
    int tickFrom = 3, tickTo = 16;               // ticks i/16 of max
    float labelR = 148.f, labelPx = 30.f;
    float needleLen = 190.f, needleTail = 23.f, needleW = 8.f;
    float hubR = 14.f;
    float numPx = 95.f, numBase = 110.f;         // big number size / baseline
    float unitPx = 26.f, unitBase = 142.5f;       // km/h (preview: 32px scaled .85 x 1.19; plugin cannot stretch -> 27px)
    float subPx = 28.f, subBase = 187.f;         // second line
    float housingAlpha = .93f, trackAlpha = .75f;
    float dialDiameterOfHeight = 0.26f;          // scale 100% = 26% of screen height
};
static const Look L;

// ---------------------------------------------------------------- settings table
enum Kind { K_ENUM, K_BOOL, K_NUM, K_COLOR, K_KEY };
struct Item {
    const char* key;
    const char* label;
    int tab;
    Kind kind;
    float mn, mx, step;
    const char* opts;  // K_ENUM: '|' separated
    float num;         // value for NUM/BOOL/ENUM(index)
    unsigned rgb;      // K_COLOR
    char text[16];     // K_KEY name
    const char* def;   // default as text
};
static const char* kTabs[4] = {"GENERAL", "POSITION", "COLORS", "CONTROLS"};
static const char* kAnchors = "top-left|top-center|top-right|middle-left|center|middle-right|bottom-left|bottom-center|bottom-right";
static Item g_items[] = {
    {"unit", "Unit", 0, K_ENUM, 0, 1, 1, "kmh|mph", 0, 0, "", "kmh"},
    {"showMph", "Second line (mph/km/h)", 0, K_BOOL, 0, 1, 1, nullptr, 1, 0, "", "1"},
    {"ringW", "Ring thickness", 0, K_NUM, 1, 10, 0.5f, nullptr, 4.7f, 0, "", "4.7"},
    {"smooth", "Needle smoothing", 0, K_NUM, 1, 40, 1, nullptr, 7, 0, "", "7"},
    {"scale", "Scale %", 0, K_NUM, 50, 200, 5, nullptr, 100, 0, "", "100"},
    {"opacity", "Opacity %", 0, K_NUM, 20, 100, 5, nullptr, 100, 0, "", "100"},
    {"anchor", "Anchor", 1, K_ENUM, 0, 8, 1, kAnchors, 8, 0, "", "bottom-right"},
    {"offX", "Offset X", 1, K_NUM, -200, 400, 5, nullptr, 20, 0, "", "20"},
    {"offY", "Offset Y", 1, K_NUM, -200, 400, 5, nullptr, 20, 0, "", "20"},
    {"ringLow", "Ring low", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0x8f7cf0, "", "#8f7cf0"},
    {"ringMid", "Ring mid", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0xfa53d5, "", "#fa53d5"},
    {"ringHigh", "Ring high", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0xff6a10, "", "#ff6a10"},
    {"ringBase", "Ring base", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0xff40d4, "", "#ff40d4"},
    {"fillLow", "Fill start", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0x9a94f0, "", "#9a94f0"},
    {"fillHigh", "Fill end", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0xff43da, "", "#ff43da"},
    {"housing", "Housing", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0x1a1022, "", "#1a1022"},
    {"track", "Track", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0x382b46, "", "#382b46"},
    {"tick", "Ticks", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0xffffff, "", "#ffffff"},
    {"labels", "Scale numbers", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0xb0a6c0, "", "#b0a6c0"},
    {"needle", "Needle", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0xff4376, "", "#ff4376"},
    {"hub", "Hub", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0xff7a00, "", "#ff7a00"},
    {"speedText", "Speed text", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0xffffff, "", "#ffffff"},
    {"mphText", "Second line text", 2, K_COLOR, 0, 0, 0, nullptr, 0, 0xffffff, "", "#ffffff"},
    {"toggleKey", "Keyboard: open panel (Enter, press key)", 3, K_KEY, 0, 0, 0, nullptr, 0, 0, "F12", "F12"},
    {"padOpen", "Controller: open panel", 3, K_ENUM, 0, 5, 1, "LB+RB+VIEW|LB+RB+Y|LB+RB+LS|LB+RB+RS|LT+RT+VIEW|LS+RS", 0, 0, "", "LB+RB+VIEW"},
    {"padFast", "Controller: hold = x10 step", 3, K_ENUM, 0, 2, 1, "RT|Y|LT", 0, 0, "", "RT"},
    {"padStick", "Controller: left stick changes values", 3, K_BOOL, 0, 1, 1, nullptr, 1, 0, "", "1"},
    {"padHints", "Show button hints", 3, K_BOOL, 0, 1, 1, nullptr, 1, 0, "", "1"},
    {"updCheck", "Check on game start", 4, K_BOOL, 0, 1, 1, nullptr, 1, 0, "", "1"},
    {"updNotify", "Notify in game", 4, K_BOOL, 0, 1, 1, nullptr, 1, 0, "", "1"},
    {"updChannel", "Channel", 4, K_ENUM, 0, 1, 1, "stable|beta", 0, 0, "", "stable"},
    {"lang", "Language", 4, K_ENUM, 0, 1, 1, "pt|en", 0, 0, "", "pt"},
};
static const int kN = int(sizeof(g_items) / sizeof(g_items[0]));
static Item* find(const char* k) {
    for (auto& it : g_items) if (!strcmp(it.key, k)) return &it;
    return nullptr;
}
static int enumIndex(const Item& it, const char* s) {
    int idx = 0; const char* p = it.opts;
    while (p && *p) {
        const char* e = strchr(p, '|'); size_t n = e ? size_t(e - p) : strlen(p);
        if (strlen(s) == n && !_strnicmp(s, p, n)) return idx;
        if (!e) break; p = e + 1; ++idx;
    }
    return int(it.num);
}
static void enumName(const Item& it, int idx, char* out, size_t cap) {
    const char* p = it.opts;
    for (int i = 0; i < idx && p; ++i) { p = strchr(p, '|'); if (p) ++p; }
    if (!p) { out[0] = 0; return; }
    const char* e = strchr(p, '|'); size_t n = e ? size_t(e - p) : strlen(p);
    if (n >= cap) n = cap - 1;
    memcpy(out, p, n); out[n] = 0;
}
static void setDefaults() {
    for (auto& it : g_items) {
        if (it.kind == K_ENUM) it.num = float(enumIndex(it, it.def));
        else if (it.kind == K_NUM || it.kind == K_BOOL) it.num = float(atof(it.def));
        else if (it.kind == K_COLOR) it.rgb = unsigned(strtoul(it.def + 1, nullptr, 16));
        else strcpy_s(it.text, it.def);
    }
}
static void saveItem(const Item& it) {
    char v[40];
    if (it.kind == K_ENUM) enumName(it, int(it.num), v, sizeof v);
    else if (it.kind == K_BOOL) sprintf_s(v, "%d", int(it.num));
    else if (it.kind == K_NUM) sprintf_s(v, "%g", double(it.num));
    else if (it.kind == K_COLOR) sprintf_s(v, "#%06x", it.rgb);
    else strcpy_s(v, it.text);
    configSetIn(g_ini, kSec, it.key, v);
}
static void loadAll() {
    setDefaults();
    for (auto& it : g_items) {
        char v[40];
        if (configGetStringIn(g_ini, kSec, it.key, nullptr, v, sizeof v) < 0) continue;
        if (it.kind == K_ENUM) it.num = float(enumIndex(it, v));
        else if (it.kind == K_BOOL) it.num = atoi(v) ? 1.f : 0.f;
        else if (it.kind == K_NUM) it.num = fminf(it.mx, fmaxf(it.mn, float(atof(v))));
        else if (it.kind == K_COLOR) { if (v[0] == '#') it.rgb = unsigned(strtoul(v + 1, nullptr, 16)); }
        else strcpy_s(it.text, v);
    }
}
static void writeAll() { for (auto& it : g_items) saveItem(it); }
static float N(const char* k) { return find(k)->num; }
static unsigned C(const char* k) { return find(k)->rgb; }

// ---------------------------------------------------------------- keys
static int keyFromName(const char* s) {
    if (s[0] == 'F' && atoi(s + 1) >= 1 && atoi(s + 1) <= 12) return VK_F1 + atoi(s + 1) - 1;
    if (!_stricmp(s, "HOME")) return VK_HOME;
    if (!_stricmp(s, "END")) return VK_END;
    if (!_stricmp(s, "INSERT")) return VK_INSERT;
    if (!_stricmp(s, "DELETE")) return VK_DELETE;
    if (!_stricmp(s, "PAUSE")) return VK_PAUSE;
    if (strlen(s) == 1) return toupper(static_cast<unsigned char>(s[0]));
    return VK_F12;
}
static void nameFromKey(int vk, char* out, size_t cap) {
    if (vk >= VK_F1 && vk <= VK_F12) sprintf_s(out, cap, "F%d", vk - VK_F1 + 1);
    else if (vk == VK_HOME) strcpy_s(out, cap, "HOME");
    else if (vk == VK_END) strcpy_s(out, cap, "END");
    else if (vk == VK_INSERT) strcpy_s(out, cap, "INSERT");
    else if (vk == VK_DELETE) strcpy_s(out, cap, "DELETE");
    else if (vk == VK_PAUSE) strcpy_s(out, cap, "PAUSE");
    else if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) sprintf_s(out, cap, "%c", char(vk));
    else out[0] = 0;
}
static std::atomic<unsigned> g_pressed[256 / 32];
static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (key < 256 && !isUp && !wasDown) g_pressed[key / 32].fetch_or(1u << (key % 32));
}
static bool take(int vk) {
    return (g_pressed[vk / 32].fetch_and(~(1u << (vk % 32))) >> (vk % 32)) & 1u;
}
static int anyKey() {
    for (int k = 8; k < 255; ++k) if (take(k)) return k;
    return 0;
}

// ---------------------------------------------------------------- drawing helpers (design units: 500 canvas, origin = dial center)
static float g_cx, g_cy, g_s, g_asp = 16.f / 9.f, g_alpha = 1.f;
static int g_fontBig = 0;
static uint32_t col(unsigned rgb, float a = 1.f) {
    const float al = fminf(1.f, fmaxf(0.f, a * g_alpha));
    return (rgb << 8) | uint32_t(al * 255.f + .5f);
}
static unsigned mixc(unsigned a, unsigned b, float t) {
    unsigned o = 0;
    for (int sh = 16; sh >= 0; sh -= 8) {
        const float x = float((a >> sh) & 255), y = float((b >> sh) & 255);
        o |= unsigned(x + (y - x) * t + .5f) << sh;
    }
    return o;
}
static void pt(float dx, float dy, float* o) { o[0] = g_cx + dx * g_s / g_asp; o[1] = g_cy + dy * g_s; }
static void polarPt(float deg, float r, float* o) {
    const float t = (deg - 90.f) * kPi / 180.f;
    pt(cosf(t) * r, sinf(t) * r, o);
}
static void disc(float r, uint32_t c) {
    float xy[128];
    for (int i = 0; i < 64; ++i) { const float t = 2 * kPi * float(i) / 64.f; pt(cosf(t) * r, sinf(t) * r, xy + i * 2); }
    drawPoly(xy, 64, c);
}
static void band(float a0, float a1, float r0, float r1, uint32_t c) {
    float xy[8]; polarPt(a0, r0, xy); polarPt(a0, r1, xy + 2); polarPt(a1, r1, xy + 4); polarPt(a1, r0, xy + 6);
    drawPoly(xy, 4, c);
}
static void ringSeg(float a0, float a1, float r0, float r1, unsigned rgb, float a = 1.f) {
    const float step = 2.f;
    for (float x = a0; x < a1; x += step) band(x, fminf(a1, x + step + .4f), r0, r1, col(rgb, a));
}
static void lineD(float a, float r0, float r1, float w, uint32_t c) {  // radial line at angle a
    float p[2], q[2]; polarPt(a, r0, p); polarPt(a, r1, q);
    drawLine(p[0], p[1], q[0], q[1], w * g_s, c);
}
static void text(const char* s, float baseDx, float baseDy, float px, unsigned rgb, int align, int font = 0, float a = 1.f) {
    float p[2]; pt(baseDx, baseDy - px * 0.92f, p);  // y is the top of the line; baseline ~0.92 em below
    drawTextFont(s, p[0], p[1], px * g_s, col(rgb, a), align, font);
}

// Reference colour tables (measured on video frames). User colours shift them: result = table + (user curve - default curve).
struct Stop { float deg; unsigned rgb; };
static const Stop kRing[] = {{-90, 0x8f7cf0}, {-70, 0xa07be0}, {-50, 0xd469db}, {-30, 0xfa53d5}, {-10, 0xf53fb4}, {10, 0xef41a0}, {30, 0xfa437f},
                             {50, 0xed3a71}, {70, 0xf5566d}, {90, 0xfb543b}, {110, 0xfb6025}, {130, 0xff6a10}, {135, 0xff6a10}};
static const Stop kFill[] = {{-86, 0x9a94f0}, {-80, 0xa48bec}, {-74, 0xab84ea}, {-62, 0xc174e8}, {-56, 0xca66df}, {-44, 0xe959de}, {-38, 0xf555d7}, {-32, 0xff43da}};
static unsigned lerpTable(const Stop* t, int n, float a) {
    if (a <= t[0].deg) return t[0].rgb;
    for (int i = 0; i + 1 < n; ++i) if (a <= t[i + 1].deg) return mixc(t[i].rgb, t[i + 1].rgb, (a - t[i].deg) / (t[i + 1].deg - t[i].deg));
    return t[n - 1].rgb;
}
static unsigned addDelta(unsigned base, unsigned user, unsigned def) {
    unsigned o = 0;
    for (int sh = 16; sh >= 0; sh -= 8) {
        int v = int((base >> sh) & 255) + int((user >> sh) & 255) - int((def >> sh) & 255);
        v = v < 0 ? 0 : v > 255 ? 255 : v;
        o |= unsigned(v) << sh;
    }
    return o;
}
static unsigned curve3(float a, unsigned lo, unsigned mid, unsigned hi) {
    return a <= -30.f ? mixc(lo, mid, (a + 90.f) / 60.f) : mixc(mid, hi, fminf(1.f, (a + 30.f) / 160.f));
}
static unsigned ringAt(float a) {
    const unsigned F = lerpTable(kRing, int(sizeof kRing / sizeof kRing[0]), a);
    return addDelta(F, curve3(a, C("ringLow"), C("ringMid"), C("ringHigh")), curve3(a, 0x8f7cf0, 0xfa53d5, 0xff6a10));
}
static unsigned fillAt(float a) {
    const unsigned F = lerpTable(kFill, int(sizeof kFill / sizeof kFill[0]), a);
    const float k = fminf(1.f, fmaxf(0.f, (a + 86.f) / 54.f));
    return addDelta(F, mixc(C("fillLow"), C("fillHigh"), k), mixc(0x9a94f0, 0xff43da, k));
}
static void drawDial(float kmhShown, float kmhNum) {
    const bool mph = N("unit") > .5f;
    const float mx = mph ? 200.f : 320.f, val = mph ? kmhShown * 0.621371f : kmhShown, half = L.sweepHalf;
    auto ang = [&](float v) { return -half + v / mx * 2.f * half; };
    const float R = L.R;
    disc(R, col(C("housing"), L.housingAlpha));
    const float rw = N("ringW");
    ringSeg(134.f, 270.3f, L.ringCenterR - rw / 2, L.ringCenterR + rw / 2, C("ringBase"));
    for (float a = -90.f; a < half; a += 2.f) {
        const float m = a + 1.f;
        band(a, fminf(half, a + 2.4f), L.ringCenterR - rw / 2, L.ringCenterR + rw / 2, col(ringAt(m)));
    }
    ringSeg(L.trackFromDeg, ang(mx), L.trackR - L.trackW / 2, L.trackR + L.trackW / 2, C("track"), L.trackAlpha);
    const float fa = ang(fminf(val, mx));   // progress fill: track start -> needle, colour absolute by angle
    for (float a = L.trackFromDeg; a < fa; a += 2.f)
        band(a, fminf(fa, a + 2.4f), L.trackR - L.trackW / 2, L.trackR + L.trackW / 2, col(fillAt(a + 1.f)));
    for (int i = L.tickFrom; i <= L.tickTo; ++i) {
        const bool major = i % 2 == 0;
        const float a = ang(mx * float(i) / 16.f);
        if (major) { lineD(a, L.tickMajorMid, L.tickMajorIn, L.majorW, col(C("tick"))); lineD(a, L.tickOuter, L.tickMajorMid, L.majorW, col(C("tick"), L.outerAlpha)); }
        else lineD(a, L.tickOuter, L.tickMinorIn, L.minorW, col(C("tick"), L.minorAlpha));
    }
    for (int i = 0; i <= 4; ++i) {
        char b[8]; sprintf_s(b, "%d", int(mx * float(i) / 4.f + .5f));
        float p[2]; polarPt(ang(mx * float(i) / 4.f), L.labelR, p);
        drawTextFont(b, p[0], p[1] - L.labelPx * g_s * 0.62f, L.labelPx * g_s, col(C("labels")), 1, 0);
    }
    const float na = fa;
    const unsigned nc = C("needle");
    {
        float tail[2], tip[2]; polarPt(na + 180.f, L.needleTail, tail); polarPt(na, L.needleLen, tip);
        drawLine(tail[0], tail[1], tip[0], tip[1], L.needleW * g_s, col(nc));
    }
    disc(L.hubR, col(C("hub")));
    text(mph ? "mph" : "km/h", 0, L.unitBase, L.unitPx, C("speedText"), 1, 0);
    char b[32]; sprintf_s(b, "%d", int((mph ? kmhNum * 0.621371f : kmhNum) + .5f));
    {
        float p[2]; pt(0, L.numBase - L.numPx * 0.92f, p);
        drawTextFont(b, p[0], p[1], L.numPx * g_s, col(C("speedText")), 1, g_fontBig);
    }
    if (N("showMph") > .5f) {
        if (mph) sprintf_s(b, "%d km/h", int(kmhNum + .5f)); else sprintf_s(b, "%d mph", int(kmhNum * 0.621371f + .5f));
        text(b, 0, L.subBase, L.subPx, C("mphText"), 1, 0);
    }
}

// ---------------------------------------------------------------- settings panel
static bool g_open;
static int g_hintStyle = -1;
static void rgb2hsv(unsigned c, float* h, float* s, float* v) {
    const float r = float((c >> 16) & 255) / 255, g = float((c >> 8) & 255) / 255, b = float(c & 255) / 255;
    const float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn;
    *v = mx; *s = mx > 0 ? d / mx : 0; float hh = 0;
    if (d > 0) {
        if (mx == r) hh = fmodf((g - b) / d, 6.f); else if (mx == g) hh = (b - r) / d + 2; else hh = (r - g) / d + 4;
        hh *= 60; if (hh < 0) hh += 360;
    }
    *h = hh;
}
static unsigned hsv2rgb(float h, float s, float v) {
    const float c = v * s, x = c * (1 - fabsf(fmodf(h / 60.f, 2.f) - 1)), m = v - c;
    float r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; } else if (h < 120) { r = x; g = c; } else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; } else if (h < 300) { r = x; b = c; } else { r = c; b = x; }
    return (unsigned(((r + m) * 255) + .5f) << 16) | (unsigned(((g + m) * 255) + .5f) << 8) | unsigned(((b + m) * 255) + .5f);
}
static int rowsOfTab(int t, int* idx) {
    int n = 0;
    for (int i = 0; i < kN; ++i) if (g_items[i].tab == t) idx[n++] = i;
    return n;
}
// ---- unified actions from keyboard + controller
enum { PAD_UP = 1, PAD_DOWN = 2, PAD_LEFT = 4, PAD_RIGHT = 8, PAD_START = 0x10, PAD_BACK = 0x20, PAD_LS = 0x40, PAD_RS = 0x80,
       PAD_LB = 0x100, PAD_RB = 0x200, PAD_A = 0x1000, PAD_B = 0x2000, PAD_X = 0x4000, PAD_Y = 0x8000 };
static const unsigned kPadAll = 0xF3FF | VH_PADMASK_LT | VH_PADMASK_RT | VH_PADMASK_LEFT_STICK | VH_PADMASK_RIGHT_STICK;
struct Act { bool up, down, left, right, enter, back, tabN, tabP, reset, resetAll, undo, any; int fast; int hold; float rsx, rsy; };
static VhPad g_pad; static bool g_havePad; static unsigned g_prevBtn; static bool g_usingPad;
static float g_rep[4], g_next[4]; static int g_owner;
static unsigned comboMask(const char* name) {
    struct E { const char* n; unsigned m; } t[] = {{"LB+RB+VIEW", PAD_LB | PAD_RB | PAD_BACK}, {"LB+RB+Y", PAD_LB | PAD_RB | PAD_Y},
        {"LB+RB+LS", PAD_LB | PAD_RB | PAD_LS}, {"LB+RB+RS", PAD_LB | PAD_RB | PAD_RS}, {"LT+RT+VIEW", PAD_BACK}, {"LS+RS", PAD_LS | PAD_RS}};
    for (auto& e : t) if (!_stricmp(e.n, name)) return e.m;
    return PAD_LB | PAD_RB | PAD_BACK;
}
static unsigned padButtons() {  // buttons incl. triggers mapped to virtual bits
    unsigned b = g_pad.buttons;
    if (g_pad.leftTrigger > 130) b |= VH_PADMASK_LT;
    if (g_pad.rightTrigger > 130) b |= VH_PADMASK_RT;
    return b;
}
static bool padComboDown() {
    char nm[24]; Item& it = *find("padOpen"); enumName(it, int(it.num), nm, sizeof nm);
    const unsigned b = padButtons();
    if (!_stricmp(nm, "LT+RT+VIEW")) return (b & VH_PADMASK_LT) && (b & VH_PADMASK_RT) && (b & PAD_BACK);
    const unsigned m = comboMask(nm);
    return (b & m) == m;
}
static void readPad() {
    g_havePad = getPadState(&g_pad);
    if (!g_havePad) memset(&g_pad, 0, sizeof g_pad);
}
static Act gather(float dt) {
    Act a = {}; a.hold = 1;
    const bool shift = keyIsDown(VK_SHIFT);
    a.up = take(VK_UP); a.down = take(VK_DOWN); a.left = take(VK_LEFT); a.right = take(VK_RIGHT);
    a.enter = take(VK_RETURN) || take(VK_SPACE); a.back = take(VK_BACK) || take(VK_ESCAPE);
    a.tabN = take(VK_NEXT); a.tabP = take(VK_PRIOR);
    if (take(VK_TAB)) { if (shift) a.up = true; else a.down = true; }
    a.reset = take(VK_DELETE); a.resetAll = take(VK_HOME);
    a.undo = keyIsDown(VK_CONTROL) && take('Z');
    a.any = a.up || a.down || a.left || a.right || a.enter || a.back || a.tabN || a.tabP || a.reset || a.undo || a.resetAll;
    if (shift) a.fast = 1;
    if (a.any) g_usingPad = false;
    if (g_havePad) {
        const unsigned b = padButtons(), pressed = b & ~g_prevBtn;
        const unsigned dir[4] = {PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT};
        bool* out[4] = {&a.up, &a.down, &a.left, &a.right};
        const float lx = float(g_pad.thumbLX) / 32767.f, ly = float(g_pad.thumbLY) / 32767.f;
        const bool stick = N("padStick") > .5f;
        const bool sd[4] = {ly > .6f, ly < -.6f, stick && lx < -.6f, stick && lx > .6f};
        for (int i = 0; i < 4; ++i) {
            const bool held = (b & dir[i]) || sd[i];
            if (!held) { g_rep[i] = 0; g_next[i] = 0; continue; }
            const bool first = g_rep[i] == 0;
            g_rep[i] += dt;
            if (first) { *out[i] = true; g_next[i] = .45f; }
            else if (g_rep[i] >= g_next[i]) { *out[i] = true; g_next[i] = g_rep[i] + (g_rep[i] > 1.2f ? .03f : .06f); }
            if (i >= 2 && g_rep[i] > 2.5f) a.hold = 5; else if (i >= 2 && g_rep[i] > 1.2f && a.hold < 2) a.hold = 2;
        }
        char nm[8]; Item& f = *find("padFast"); enumName(f, int(f.num), nm, sizeof nm);
        const bool yFast = !_stricmp(nm, "Y");
        const unsigned fm = yFast ? PAD_Y : !_stricmp(nm, "LT") ? VH_PADMASK_LT : VH_PADMASK_RT;
        if (b & fm) a.fast = 1;
        if (pressed & PAD_A) a.enter = true;
        if (pressed & PAD_B) a.back = true;
        if (pressed & PAD_LB) a.tabP = true;
        if (pressed & PAD_RB) a.tabN = true;
        if (pressed & PAD_X) a.reset = true;
        if ((pressed & PAD_Y) && !yFast) a.undo = true;
        a.rsx = float(g_pad.thumbRX) / 32767.f; a.rsy = float(g_pad.thumbRY) / 32767.f;
        if (pressed & (PAD_A | PAD_B | PAD_X | PAD_Y | PAD_LB | PAD_RB | PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT)) g_usingPad = true;
        if (a.any) g_usingPad = false;
        a.any = a.any || (pressed & ~PAD_Y) != 0;
        g_prevBtn = b;
    }
    return a;
}

// ---- strings (pt-BR primary, en alt) and UI tokens (mirror ui-standards.md / preview.html :root)
static bool pt() { return N("lang") < .5f; }
#define TR(p, e) (pt() ? (p) : (e))
static const char* itemLabel(const Item& it) {
    struct L { const char* k; const char* p; const char* e; } t[] = {
        {"unit", "Unidade", "Unit"}, {"showMph", "Linha secundária", "Second line"}, {"scale", "Escala", "Scale"}, {"opacity", "Opacidade", "Opacity"},
        {"smooth", "Suavização da agulha", "Needle smoothing"}, {"ringW", "Espessura do anel", "Ring thickness"}, {"anchor", "Âncora", "Anchor"},
        {"offX", "Deslocamento X", "Offset X"}, {"offY", "Deslocamento Y", "Offset Y"}, {"ringLow", "Anel baixo", "Ring low"}, {"ringMid", "Anel meio", "Ring mid"},
        {"ringHigh", "Anel alto", "Ring high"}, {"ringBase", "Anel base", "Ring base"}, {"fillLow", "Preenchimento início", "Fill start"}, {"fillHigh", "Preenchimento fim", "Fill end"},
        {"housing", "Corpo", "Housing"}, {"track", "Trilho", "Track"}, {"tick", "Marcas", "Ticks"}, {"labels", "Números da escala", "Scale numbers"},
        {"needle", "Agulha", "Needle"}, {"hub", "Hub", "Hub"}, {"speedText", "Velocidade", "Speed"}, {"mphText", "Linha secundária (texto)", "Second line text"},
        {"toggleKey", "Teclado: abrir painel", "Keyboard: open panel"}, {"padOpen", "Controle: combo para abrir", "Controller: open combo"}, {"padFast", "Controle: botão ×10", "Controller: ×10 button"},
        {"padStick", "Controle: analógico esq.", "Controller: left stick"}, {"padHints", "Mostrar dicas", "Show hints"}, {"lang", "Idioma", "Language"}, {"updCheck", "Verificar ao iniciar o jogo", "Check on game start"}, {"updNotify", "Avisar no jogo", "Notify in game"}, {"updChannel", "Canal", "Channel"}};
    for (auto& e : t) if (!strcmp(e.k, it.key)) return pt() ? e.p : e.e;
    return it.label;
}
namespace ui {  // tokens, reference pixels @1080p (scaled by S)
constexpr unsigned bg0 = 0x150f1e, s1 = 0x2a1240, s2 = 0x341a50, s3 = 0x1e0b33, s4 = 0x432165, bd1 = 0x4a2a74, bd2 = 0x6b4a99;
constexpr unsigned t1 = 0xffffff, t2 = 0xd9c6ee, t3 = 0xb79bd6, accent = 0xff3fa4, accent2 = 0xff8a1f, onacc = 0x2a1240, cream = 0xfff4e8, danger = 0xff5a6e, success = 0x3ddc97;
constexpr float panelW = 400, headerH = 64, tabTrackH = 48, tabH = 40, rowH = 44, rowGap = 8, pad = 16, hintH = 40, rad12 = 12, rad20 = 20;
constexpr float tTitle = 20, tTab = 14, tRow = 16, tVal = 16, tCap = 16;  // in-game minimum 16px @1080p
}
static float g_pxH = 1080.f, g_S = 1.f, g_pk = 1.f;
static float fy(float px) { return px * g_S / g_pxH; }
static float fx(float px) { return px * g_S / (g_pxH * g_asp); }
static uint32_t pc(unsigned rgb, float a, float k) { const float al = fminf(1.f, fmaxf(0.f, a * k)); return (rgb << 8) | uint32_t(al * 255.f + .5f); }

static int g_tab, g_row, g_colMode, g_dlg, g_dlgF, g_undoGroup;  // g_dlg: 0 none, 1 reset tab, 2 reset all
static float g_openT, g_toastT, g_dirtyT, g_dlgT; static char g_toast[96]; static char g_toastKind;
static int g_logoTex = -1, g_fontTitle = 0, g_fontBold = 0;
static void toast(const char* s, char kind) { strcpy_s(g_toast, s); g_toastKind = kind; g_toastT = 1.8f; }
struct Undo { int item; float num; unsigned rgb; char text[16]; int group; };
static Undo g_undo[48]; static int g_undoN; static int g_lastUndoItem = -1; static ULONGLONG g_lastUndoMs;
static void pushUndo(int itemIdx, int group, bool coalesce) {
    const ULONGLONG now = GetTickCount64();
    if (coalesce && itemIdx == g_lastUndoItem && now - g_lastUndoMs < 600) { g_lastUndoMs = now; return; }
    g_lastUndoItem = itemIdx; g_lastUndoMs = now;
    if (g_undoN == 48) { memmove(g_undo, g_undo + 1, sizeof(Undo) * 47); --g_undoN; }
    Undo& u = g_undo[g_undoN++]; const Item& it = g_items[itemIdx];
    u.item = itemIdx; u.num = it.num; u.rgb = it.rgb; strcpy_s(u.text, it.text); u.group = group;
}
static void doUndo() {
    if (!g_undoN) return;
    const int grp = g_undo[g_undoN - 1].group; int last = -1;
    while (g_undoN && g_undo[g_undoN - 1].group == grp) {
        const Undo& u = g_undo[--g_undoN]; Item& it = g_items[u.item];
        it.num = u.num; it.rgb = u.rgb; strcpy_s(it.text, u.text); saveItem(it); last = u.item;
    }
    g_lastUndoItem = -1; g_dirtyT = .4f;
    char b[96]; sprintf_s(b, TR("Desfeito: %s", "Undone: %s"), last >= 0 ? itemLabel(g_items[last]) : ""); toast(b, 'i');
}
static bool isMod(const Item& it) {
    if (it.kind == K_COLOR) return it.rgb != unsigned(strtoul(it.def + 1, nullptr, 16));
    if (it.kind == K_KEY) return strcmp(it.text, it.def) != 0;
    if (it.kind == K_ENUM) return int(it.num) != enumIndex(it, it.def);
    return fabsf(it.num - float(atof(it.def))) > 1e-4f;
}
static bool tabMod(int t) { for (auto& it : g_items) if (it.tab == t && strcmp(it.key, "lang") && isMod(it)) return true; return false; }
static void resetItem(Item& it) {
    if (it.kind == K_ENUM) it.num = float(enumIndex(it, it.def));
    else if (it.kind == K_NUM || it.kind == K_BOOL) it.num = float(atof(it.def));
    else if (it.kind == K_COLOR) it.rgb = unsigned(strtoul(it.def + 1, nullptr, 16));
    else strcpy_s(it.text, it.def);
    saveItem(it);
}
static void resetScope(int tab /* -1 = all */) {
    ++g_undoGroup;
    for (int i = 0; i < kN; ++i) {
        Item& it = g_items[i];
        if ((tab >= 0 && it.tab != tab) || !strcmp(it.key, "lang")) continue;
        pushUndo(i, g_undoGroup, false); resetItem(it);
    }
    g_dirtyT = .4f; toast(TR("Voltou ao padrão (Y desfaz)", "Back to defaults (undo available)"), 's');
}
static const unsigned kPresets[] = {0xff4376, 0xff7a00, 0xffd23f, 0x3ddc97, 0x2ad4ff, 0x8f7cf0, 0xfa53d5, 0xffffff, 0xb0a6c0, 0x170e1f, 0x382b46, 0xfff4e8};
static void adjust(int idx, int dir, int fast, int hold, float rsx = 0, float rsy = 0) {
    Item& it = g_items[idx];
    if (it.kind == K_KEY) return;
    ++g_undoGroup; pushUndo(idx, g_undoGroup, it.kind == K_COLOR || it.kind == K_NUM);
    if (it.kind == K_BOOL) it.num = it.num > .5f ? 0.f : 1.f;
    else if (it.kind == K_NUM) it.num = fminf(it.mx, fmaxf(it.mn, it.num + dir * it.step * (fast ? 10.f : 1.f) * float(hold)));
    else if (it.kind == K_ENUM) { int n = int(it.mx) + 1; it.num = float((int(it.num) + dir + n) % n); }
    else if (it.kind == K_COLOR) {
        float h, s, v; rgb2hsv(it.rgb, &h, &s, &v);
        const float k = fast ? 4.f : 1.f;
        if (dir) {
            if (g_colMode == 0) h = fmodf(h + dir * 6.f * k + 360.f, 360.f);
            else if (g_colMode == 1) s = fminf(1.f, fmaxf(0.f, s + dir * .04f * k));
            else v = fminf(1.f, fmaxf(0.f, v + dir * .04f * k));
        }
        h = fmodf(h + rsx * 4.f + 360.f, 360.f); v = fminf(1.f, fmaxf(0.f, v + rsy * .02f));
        it.rgb = hsv2rgb(h, s, v);
    }
    saveItem(it); g_dirtyT = .4f;
}
static int g_waitKey;
// ---- updates page model (UI shell; the updater engine sets g_upd)
enum UpdState { U_IDLE, U_CHECKING, U_UPTODATE, U_AVAILABLE, U_DOWNLOADING, U_VERIFYING, U_READY, U_FAILED, U_ROLLED, U_DISABLED };
struct Upd { int state = U_IDLE; float progress = 0; char ver[16] = "v0.1.0", newVer[16] = "", reason[64] = "", last[24] = "", date[24] = "", size[16] = ""; char notes[6][72] = {}; int noteN = 0; bool canInstall = false, canRollback = false, canCheck = true, toast = false; } g_upd;
static int g_actCol;           // focused button in the updates action row
static float g_scroll;         // body scroll in reference px
static const int kNumTabs = 5;    // Geral, Posicao, Cores, Controles, Sistema (atualizacoes + idioma + sobre)
static int leadRows(int tab) { return tab == 4 ? 1 : 0; }
// Single source of truth: dd::status() (DD_VERSION in dd_update_config.h). Called once per frame.
static void syncUpd() {
    const dd::UStatus u = dd::status();
    static const int map[] = {U_IDLE, U_DISABLED, U_CHECKING, U_UPTODATE, U_AVAILABLE, U_DOWNLOADING, U_VERIFYING, U_READY, U_FAILED, U_ROLLED};
    g_upd.state = map[int(u.state)];
    g_upd.progress = float(u.progress) / 100.f;
    sprintf_s(g_upd.ver, "v%s", u.current.empty() ? DD_VERSION : u.current.c_str());
    sprintf_s(g_upd.newVer, "%s%s", u.latest.empty() || u.latest[0] == 'v' ? "" : "v", u.latest.c_str());
    strcpy_s(g_upd.reason, u.error.substr(0, 60).c_str());
    g_upd.date[0] = g_upd.size[0] = 0;
    g_upd.noteN = 0;
    {   // release notes: one bullet per non-empty line, max 5
        size_t pos = 0; const std::string& n = u.notes;
        while (pos < n.size() && g_upd.noteN < 5) {
            size_t e = n.find('\n', pos); if (e == std::string::npos) e = n.size();
            std::string ln = n.substr(pos, e - pos); pos = e + 1;
            while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back();
            size_t st = ln.find_first_not_of("-*# "); if (st == std::string::npos) continue;
            strncpy_s(g_upd.notes[g_upd.noteN++], ln.c_str() + st, 70);
        }
    }
    g_upd.last[0] = 0;
    if (u.lastCheck > 0) { tm t = {}; const time_t tt = time_t(u.lastCheck); localtime_s(&t, &tt); strftime(g_upd.last, sizeof g_upd.last, "%d/%m %H:%M", &t); }
    g_upd.canInstall = u.canInstall; g_upd.canRollback = u.canRollback; g_upd.canCheck = u.canCheckNow; g_upd.toast = u.toast;
    Item* c = find("updCheck"); if (c && int(c->num) != int(u.checkEnabled)) c->num = u.checkEnabled ? 1.f : 0.f;
    Item* h = find("updChannel"); if (h && int(h->num) != int(u.beta)) h->num = u.beta ? 1.f : 0.f;
}
static void updPushItem(const Item& it) {   // item changed in the panel -> engine owns [Update] in the ini
    if (!strcmp(it.key, "updCheck")) dd::setCheckEnabled(it.num > .5f);
    else if (!strcmp(it.key, "updChannel")) dd::setBeta(it.num > .5f);
}
static void updCheck() { if (!dd::checkNow()) toast(TR("Aguarde antes de verificar de novo", "Wait before checking again"), 'i'); }
static const char* groupOf(const char* key) {
    struct G { const char* k; const char* p; const char* e; } t[] = {{"ringLow", "ANEL", "RING"}, {"fillLow", "PREENCHIMENTO", "FILL"}, {"housing", "CORPO", "BODY"}, {"needle", "PONTEIRO", "NEEDLE"}, {"speedText", "TEXTO", "TEXT"},
        {"toggleKey", "TECLADO", "KEYBOARD"}, {"padOpen", "CONTROLE", "CONTROLLER"}};
    for (auto& e : t) if (!strcmp(e.k, key)) return pt() ? e.p : e.e;
    return nullptr;
}
static void panelInput(float dt) {
    int idx[32]; const int ni = rowsOfTab(g_tab, idx), lead = leadRows(g_tab), n = lead + ni + 1;
    const Act a = gather(dt);
    if (take(VK_F5)) { loadAll(); toast(TR("Configuração recarregada", "Config reloaded"), 's'); }
    if (g_waitKey) {
        const int k = anyKey();
        if (k) {
            if (k != VK_RETURN && k != VK_ESCAPE) { char nm[16]; nameFromKey(k, nm, sizeof nm); if (nm[0]) { Item& it = *find("toggleKey"); strcpy_s(it.text, nm); saveItem(it); g_dirtyT = .4f; } }
            g_waitKey = 0;
        }
        return;
    }
    if (g_dlg) {
        if (a.left || a.right) g_dlgF ^= 1;
        if (a.enter) { const int d = g_dlg, yes = g_dlgF; g_dlg = 0; if (yes) resetScope(d == 2 ? -1 : g_tab); }
        else if (a.back) g_dlg = 0;
        return;
    }
    if (a.undo) { doUndo(); return; }
    if (a.reset) { g_dlg = 1; g_dlgF = 0; return; }
    if (a.resetAll) { g_dlg = 2; g_dlgF = 0; return; }
    if (a.back) { g_open = false; return; }
    if (a.down) g_row = (g_row + 1) % n;
    if (a.up) g_row = (g_row + n - 1) % n;
    if (a.tabN) { g_tab = (g_tab + 1) % kNumTabs; g_row = 0; g_scroll = 0; }
    if (a.tabP) { g_tab = (g_tab + kNumTabs - 1) % kNumTabs; g_row = 0; g_scroll = 0; }
    if (g_row >= n) g_row = 0;
    if (g_row < lead) {  // updates action row: [Verificar agora] [Atualizar agora]
        if (a.left) g_actCol = 0;
        if (a.right) g_actCol = g_upd.state == U_AVAILABLE ? 1 : 0;
        if (a.enter) {
            if (g_upd.state == U_DOWNLOADING) toast(TR("Download em andamento", "Download in progress"), 'i');
            else if (g_actCol == 1 && g_upd.state == U_AVAILABLE) { if (!g_upd.canInstall) toast(TR("Atualização sem chave de assinatura: instalação bloqueada", "Update has no signing key: install blocked"), 'e'); else dd::installNow(); }
            else if (g_upd.state == U_FAILED && g_upd.canCheck == false) toast(TR("Aguarde antes de tentar de novo", "Wait before trying again"), 'i');
            else updCheck();
        }
        return;
    }
    if (g_row == n - 1) { if (a.enter) { g_dlg = g_tab == 4 ? 2 : 1; g_dlgF = 0; } return; }
    const int ii = idx[g_row - lead]; Item& it = g_items[ii];
    const float rsx = fabsf(a.rsx) > .25f ? a.rsx : 0.f, rsy = fabsf(a.rsy) > .25f ? a.rsy : 0.f;
    if (a.left) adjust(ii, -1, a.fast, a.hold);
    if (a.right) adjust(ii, 1, a.fast, a.hold);
    if (a.left || a.right) updPushItem(it);
    if (it.kind == K_COLOR && (rsx != 0.f || rsy != 0.f)) adjust(ii, 0, 0, 1, rsx, rsy);
    if (a.enter) {
        if (it.kind == K_COLOR) {
            if (g_usingPad) { int cur = -1; for (int i = 0; i < 12; ++i) if (kPresets[i] == it.rgb) cur = i; ++g_undoGroup; pushUndo(ii, g_undoGroup, false); it.rgb = kPresets[(cur + 1) % 12]; saveItem(it); g_dirtyT = .4f; }
            else g_colMode = (g_colMode + 1) % 3;
        } else if (it.kind == K_KEY) g_waitKey = 1;
        else { adjust(ii, 1, 0, 1); updPushItem(it); }
    }
}

// ---- drawing the panel
static float rowHeight(bool focusedColor) { return ui::rowH + (focusedColor ? 44.f : 0.f); }
static void rrect(float x, float y, float w, float h, unsigned rgb, float a, float rpx) {
    drawGradient(x, y, w, h, pc(rgb, a, g_pk), pc(rgb, a, g_pk), 0, fminf(fy(rpx), h * .5f), 0.f);
}
static void ring(float x, float y, float w, float h, unsigned rgb, float rpx, float wpx, float k) {
    drawGradient(x, y, w, h, pc(rgb, 1.f, k * g_pk), pc(rgb, 1.f, k * g_pk), 0, fy(rpx), fy(wpx));
}
static void circle(float cxp, float cyp, float rpx, uint32_t c) {
    float xy[48];
    for (int i = 0; i < 24; ++i) { const float t = 2 * kPi * float(i) / 24.f; xy[i * 2] = cxp + cosf(t) * fx(rpx); xy[i * 2 + 1] = cyp + sinf(t) * fy(rpx); }
    drawPoly(xy, 24, c);
}
static void txt(const char* s, float x, float ypx_center, float px, unsigned rgb, int align, float k, int font = 0) {
    drawTextFont(s, x, ypx_center - fy(px) * 0.62f, fy(px), pc(rgb, 1.f, k * g_pk), align, font);
}
static void valueText(const Item& it, char* v, size_t cap, bool focused) {
    if (it.kind == K_ENUM) enumName(it, int(it.num), v, cap);
    else if (it.kind == K_BOOL) strcpy_s(v, cap, it.num > .5f ? TR("Ligado", "On") : TR("Desligado", "Off"));
    else if (it.kind == K_NUM) {
        const char* u = !strcmp(it.key, "scale") || !strcmp(it.key, "opacity") ? "%" : (!strcmp(it.key, "ringW") || it.key[0] == 'o') ? "px" : "";
        sprintf_s(v, cap, "%g%s", double(it.num), u);
    } else if (it.kind == K_KEY) strcpy_s(v, cap, g_waitKey && focused ? TR("pressione uma tecla…", "press a key…") : it.text);
    else sprintf_s(v, cap, "#%06x", it.rgb);
}
static void drawHint(float x, float y, float w, float k) {
    const bool ps = getPadKind() == VH_PAD_PLAYSTATION;
    const bool pad = g_usingPad;
    const char* mv = pad ? "D-pad" : "\xE2\x86\x91\xE2\x86\x93", *ch = pad ? "L/R" : "\xE2\x86\x90\xE2\x86\x92";
    const char* bk = pad ? (ps ? "O" : "B") : "Esc", *tb = pad ? (ps ? "L1/R1" : "LB/RB") : "PgUp/Dn";
    const char* cm = pad ? (ps ? "X" : "A") : "Enter", *ok = cm;
    struct H { const char* g; const char* t; } items[4];
    int n = 0;
    if (g_dlg) { items[n++] = {ch, TR("Mover", "Move")}; items[n++] = {ok, TR("Confirmar", "Confirm")}; items[n++] = {bk, TR("Cancelar", "Cancel")}; }
    else {
        items[n++] = {mv, TR("Mover", "Move")}; items[n++] = {ch, TR("Alterar", "Change")}; items[n++] = {bk, TR("Voltar", "Back")};
        int idx[32]; const int ni = rowsOfTab(g_tab, idx), lead = leadRows(g_tab);
        const bool colr = g_row >= lead && g_row - lead < ni && g_items[idx[g_row - lead]].kind == K_COLOR;
        items[n++] = colr ? H{cm, TR("Modo cor", "Color mode")} : H{tb, TR("Aba", "Tab")};
    }
    rrect(x, y, w, fy(ui::hintH), ui::s2, 1.f, ui::rad12);
    float cx0 = x + fx(12);
    for (int i = 0; i < n; ++i) {
        const float gw = getTextWidth(items[i].g, fy(14.f)) + fx(14), cy0 = y + fy(ui::hintH) * .5f;
        if (cx0 + gw + fx(6) + getTextWidth(items[i].t, fy(14.f)) > x + w - fx(8)) break;  // keep the bar to one line
        ring(cx0, cy0 - fy(11), gw, fy(22), ui::cream, 11, 1.5f, k);
        txt(items[i].g, cx0 + gw * .5f, cy0, 14.f, ui::cream, 1, k);
        const float tw = getTextWidth(items[i].t, fy(14.f));
        txt(items[i].t, cx0 + gw + fx(6), cy0, 14.f, ui::t2, 0, k);
        cx0 += gw + fx(6) + tw + fx(14);
    }
}
static float updCardH() {
    const bool nv = g_upd.state == U_AVAILABLE || g_upd.state == U_DOWNLOADING || g_upd.state == U_VERIFYING || g_upd.state == U_READY;
    return 170.f + (nv ? 40.f + 24.f * float(g_upd.noteN > 0 ? g_upd.noteN : 1) + 20.f : 0.f) + (g_upd.state == U_DOWNLOADING || g_upd.state == U_VERIFYING ? 20.f : 0.f);
}
static void updStatus(char* out, size_t cap, unsigned* rgb) {
    *rgb = ui::t2;
    switch (g_upd.state) {
    case U_CHECKING: strcpy_s(out, cap, TR("Verificando…", "Checking…")); break;
    case U_UPTODATE: strcpy_s(out, cap, TR("Você está na versão mais recente", "You're up to date")); *rgb = ui::success; break;
    case U_AVAILABLE: sprintf_s(out, cap, TR("Nova versão %s disponível", "New version %s available"), g_upd.newVer); *rgb = ui::accent2; break;
    case U_DOWNLOADING: sprintf_s(out, cap, TR("Baixando… %d%%", "Downloading… %d%%"), int(g_upd.progress * 100)); *rgb = ui::accent; break;
    case U_VERIFYING: strcpy_s(out, cap, TR("Verificando integridade…", "Verifying integrity…")); *rgb = ui::accent; break;
    case U_READY: strcpy_s(out, cap, TR("Pronto. Reinicie o jogo para aplicar", "Ready. Restart the game to apply")); *rgb = ui::success; break;
    case U_FAILED: sprintf_s(out, cap, TR("Falha: %s. Nada foi alterado.", "Failed: %s. Nothing was changed."), g_upd.reason); *rgb = ui::danger; break;
    case U_ROLLED: sprintf_s(out, cap, TR("Revertido para %s", "Rolled back to %s"), g_upd.ver); *rgb = ui::accent2; break;
    case U_DISABLED: strcpy_s(out, cap, TR("Verificação automática desligada", "Automatic check is off")); *rgb = ui::t3; break;
    default: strcpy_s(out, cap, TR("Última verificação: nunca", "Last check: never")); break;
    }
}
static void drawPanel(float dt) {
    g_openT = fminf(1.f, g_openT + dt / .16f);
    const float k = g_openT; g_pk = k;
    if (g_dirtyT > 0) g_dirtyT -= dt;
    if (g_toastT > 0) g_toastT -= dt;
    const float PW = fx(ui::panelW);
    int idx[32]; const int ni = rowsOfTab(g_tab, idx), lead = leadRows(g_tab), n = lead + ni + 1;
    // row geometry (reference px), with group headers
    float rowY[40], rowHt[40], hdrY[40]; const char* hdr[40]; float yy0 = 0;
    for (int i = 0; i < n; ++i) {
        const Item* it = (i >= lead && i < lead + ni) ? &g_items[idx[i - lead]] : nullptr;
        hdr[i] = it ? groupOf(it->key) : nullptr;
        if (hdr[i]) { hdrY[i] = yy0; yy0 += 28.f; }
        rowY[i] = yy0;
        rowHt[i] = i < lead ? updCardH() : rowHeight(it && it->kind == K_COLOR && i == g_row);
        yy0 += rowHt[i] + ui::rowGap;
    }
    const float fixedPx = ui::headerH + 16 + ui::tabTrackH + 8 + 8 + ui::hintH + 32;
    const float maxPx = 0.92f * (g_pxH / g_S);
    const float contentPx = yy0;
    const float bodyPx = fminf(contentPx, maxPx - fixedPx);
    const float totalPx = fixedPx + bodyPx;
    // keep focused row in view
    if (g_row < n) {
        const float top = rowY[g_row] - (hdr[g_row] ? 28.f : 0.f), bot = rowY[g_row] + rowHt[g_row];
        if (top - g_scroll < 0) g_scroll = top;
        if (bot - g_scroll > bodyPx) g_scroll = bot - bodyPx;
    }
    if (g_scroll > contentPx - bodyPx) g_scroll = fmaxf(0.f, contentPx - bodyPx);
    if (g_scroll < 0 || contentPx <= bodyPx) g_scroll = 0;
    const float Hh = fy(totalPx), W = PW;
    float y0 = (1.f - Hh) / 2.f; if (y0 < fy(12)) y0 = fy(12);
    // side: use the dial rectangle; prefer left, flip to right when it overlaps, dim when both overlap
    const float dialW = fx(L.dialDiameterOfHeight * N("scale") / 100.f * g_pxH / g_S), dialH = fy(L.dialDiameterOfHeight * N("scale") / 100.f * g_pxH / g_S);
    const float dl = g_cx - dialW / 2, dr = g_cx + dialW / 2, dtp = g_cy - dialH / 2, db = g_cy + dialH / 2;
    const float xl = fx(32), xr = 1.f - PW - fx(32);
    auto overlaps = [&](float px) { return !(px + PW < dl || px > dr || y0 + Hh < dtp || y0 > db); };
    float x0 = xl; float dim = 1.f;
    if (overlaps(xl)) { if (!overlaps(xr)) x0 = xr; else dim = .85f; }
    const float slide = (1.f - k) * fx(16); x0 += (x0 < .5f ? slide : -slide);
    g_pk = k * dim;
    rrect(x0, y0, W, Hh, ui::s1, .94f, ui::rad20);
    ring(x0, y0, W, Hh, ui::bd1, ui::rad20, 1.f, 1.f);
    // header: gradient + brand lockup (mark + wordmark, one 2x texture on the brand dark pill)
    drawGradient(x0, y0, W, fy(ui::headerH), pc(0x7a2f9e, 1, g_pk), pc(0xe0507a, 1, g_pk), 1, fy(ui::rad20), 0.f);
    drawRect(x0, y0 + fy(ui::headerH - 2), W, fy(2), pc(ui::accent2, 1, g_pk));
    if (g_logoTex >= 0) drawImage(g_logoTex, x0 + fx(16), y0 + fy(14), fx(139), fy(36), g_pk);
    if (g_upd.state == U_AVAILABLE) {
        char vb[32]; sprintf_s(vb, "%s \xE2\x86\x91", g_upd.newVer[0] ? g_upd.newVer : "v?");
        const float cw2 = getTextWidth(vb, fy(14.f)) + fx(28);
        const float scw = getTextWidth(TR("Não salvo", "Unsaved"), fy(14.f)) + fx(32);
        const float cxp2 = x0 + W - scw - fx(16) - cw2 - fx(8), cyp2 = y0 + fy(32);
        rrect(cxp2, cyp2 - fy(12), cw2, fy(24), ui::accent2, .35f, 12);
        circle(cxp2 + fx(12), cyp2, 4, pc(ui::accent2, 1, g_pk)); txt(vb, cxp2 + fx(22), cyp2, 14.f, ui::t1, 0, 1.f);
    }
    {
        const bool dirty = g_dirtyT > 0; const char* s = dirty ? TR("Não salvo", "Unsaved") : TR("Salvo ✓", "Saved ✓");
        const float cw = getTextWidth(s, fy(14.f)) + fx(32), cxp = x0 + W - cw - fx(16), cyp = y0 + fy(32);
        rrect(cxp, cyp - fy(12), cw, fy(24), ui::bg0, .55f, 12);
        circle(cxp + fx(12), cyp, 4, pc(dirty ? ui::accent2 : ui::success, 1, g_pk));
        txt(s, cxp + fx(22), cyp, 14.f, ui::t1, 0, 1.f);
    }
    const char* tabs[kNumTabs] = {TR("Geral", "General"), TR("Posição", "Position"), TR("Cores", "Colors"), TR("Controles", "Controls"), TR("Sistema", "System")};
    float yy = y0 + fy(ui::headerH + 16);
    const float tx = x0 + fx(16), tw = W - fx(32);
    rrect(tx, yy, tw, fy(ui::tabTrackH), ui::s3, 1.f, 999);
    const float cw = (tw - fx(8)) / float(kNumTabs);
    for (int t = 0; t < kNumTabs; ++t) {
        const float cxp = tx + fx(4) + cw * float(t);
        if (t == g_tab) rrect(cxp, yy + fy(4), cw, fy(ui::tabH), ui::cream, 1.f, 999);
        txt(tabs[t], cxp + cw * .5f, yy + fy(ui::tabTrackH * .5f), 12.5f, t == g_tab ? ui::onacc : ui::t2, 1, 1.f);
        const bool dot = (t == 4 && (g_upd.state == U_AVAILABLE || g_upd.state == U_READY)) || (t != 4 && tabMod(t));
        if (dot) circle(cxp + cw - fx(10), yy + fy(11), 4, pc(ui::accent2, 1, g_pk));
    }
    yy += fy(ui::tabTrackH + 8);
    const float bodyTop = yy, bodyH = fy(bodyPx);
    clipBegin(x0, bodyTop, W, bodyH);
    for (int i = 0; i < n; ++i) {
        const bool cur = i == g_row, isAct = i == n - 1, isLead = i < lead;
        const Item* it = (!isAct && !isLead) ? &g_items[idx[i - lead]] : nullptr;
        const float rh = rowHt[i];
        const float rx = x0 + fx(16), rw = W - fx(32), rY = bodyTop + fy(rowY[i] - g_scroll), hh = fy(ui::rowH);
        if (hdr[i]) txt(hdr[i], rx + fx(4), bodyTop + fy(hdrY[i] - g_scroll + 20), 12.f * 1.34f, ui::t3, 0, 1.f);
        if (isLead) {   // updates: version card + status + new-version card + progress + action buttons
            rrect(rx, rY, rw, fy(rh), ui::s2, 1.f, ui::rad12); ring(rx, rY, rw, fy(rh), ui::bd1, ui::rad12, 1.f, 1.f);
            float ly = 18.f;
            txt(TR("Versão instalada", "Installed version"), rx + fx(16), rY + fy(ly), 16.f, ui::t3, 0, 1.f);
            txt(g_upd.ver, rx + fx(16), rY + fy(ly + 28), 22.f, ui::t1, 0, 1.f, g_fontTitle); ly += 62;
            char sb[96]; unsigned sc; updStatus(sb, sizeof sb, &sc);
            circle(rx + fx(26), rY + fy(ly), 10, pc(sc, 1, g_pk));
            txt(g_upd.state == U_UPTODATE || g_upd.state == U_READY ? "v" : g_upd.state == U_FAILED ? "!" : g_upd.state == U_AVAILABLE ? "^" : g_upd.state == U_CHECKING ? "." : "·", rx + fx(26), rY + fy(ly), 16.f, ui::onacc, 1, 1.f);
            txt(sb, rx + fx(44), rY + fy(ly), 16.f, sc == ui::t2 ? ui::t1 : sc, 0, 1.f); ly += 26;
            const bool nv = g_upd.state == U_AVAILABLE || g_upd.state == U_DOWNLOADING || g_upd.state == U_VERIFYING || g_upd.state == U_READY;
            if (nv) {
                const float nh = 40.f + 24.f * float(g_upd.noteN > 0 ? g_upd.noteN : 1) + 20.f;
                rrect(rx + fx(12), rY + fy(ly), rw - fx(24), fy(nh), ui::s3, 1.f, 12);
                char t[64]; sprintf_s(t, "%s \xE2\x86\x92 %s", g_upd.ver, g_upd.newVer[0] ? g_upd.newVer : "v?");
                txt(t, rx + fx(24), rY + fy(ly + 18), 16.f, ui::t1, 0, 1.f, g_fontTitle);
                char m[64]; sprintf_s(m, "%s  %s", g_upd.date, g_upd.size); txt(m, rx + fx(24), rY + fy(ly + 40), 14.f, ui::t3, 0, 1.f);
                for (int q = 0; q < (g_upd.noteN > 0 ? g_upd.noteN : 0); ++q) { char nb[80]; sprintf_s(nb, "\xE2\x80\xA2 %s", g_upd.notes[q]); txt(nb, rx + fx(24), rY + fy(ly + 64 + 24 * float(q)), 14.f, ui::t2, 0, 1.f); }
                ly += nh + 8;
            }
            if (g_upd.state == U_DOWNLOADING || g_upd.state == U_VERIFYING) {
                rrect(rx + fx(16), rY + fy(ly), rw - fx(32), fy(8), ui::s3, 1.f, 999);
                if (g_upd.state == U_DOWNLOADING) rrect(rx + fx(16), rY + fy(ly), (rw - fx(32)) * g_upd.progress, fy(8), ui::accent, 1.f, 999);
                else { const float ph = fmodf(float(GetTickCount64() % 1200) / 1200.f, 1.f), bw = (rw - fx(32)) * .35f; rrect(rx + fx(16) + ((rw - fx(32)) - bw) * ph, rY + fy(ly), bw, fy(8), ui::accent, 1.f, 999); }
                ly += 20;
            }
            const char* b0 = g_upd.state == U_DOWNLOADING ? TR("Cancelar", "Cancel") : TR("Verificar agora", "Check now"), *b1 = TR("Atualizar agora", "Update now");
            const float by = rY + fy(ly), bw0 = getTextWidth(b0, fy(14.f)) + fx(40), bw1 = getTextWidth(b1, fy(14.f)) + fx(40);
            const bool avail = g_upd.state == U_AVAILABLE;
            rrect(rx + fx(16), by, bw0, fy(40), avail ? ui::s3 : ui::cream, 1.f, 999);
            if (avail) ring(rx + fx(16), by, bw0, fy(40), ui::bd2, 999, 1.f, 1.f);
            txt(b0, rx + fx(16) + bw0 * .5f, by + fy(20), 14.f, avail ? ui::t1 : ui::onacc, 1, 1.f);
            if (avail) { rrect(rx + fx(24) + bw0, by, bw1, fy(40), ui::cream, 1.f, 999); txt(b1, rx + fx(24) + bw0 + bw1 * .5f, by + fy(20), 14.f, ui::onacc, 1, 1.f); }
            { char lc[64]; sprintf_s(lc, "%s%s", TR("Última verificação: ", "Last check: "), g_upd.last[0] ? g_upd.last : TR("nunca", "never")); txt(lc, rx + fx(16), rY + fy(rh - 20), 14.f, ui::t3, 0, 1.f); }
            if (cur) { const float fxp = g_actCol == 0 ? rx + fx(16) : rx + fx(24) + bw0, fw = g_actCol == 0 ? bw0 : bw1;
                ring(fxp - fx(2), by - fy(2), fw + fx(4), fy(44), 0xffffff, 22, 2.f, 1.f); ring(fxp - fx(4), by - fy(4), fw + fx(8), fy(48), ui::accent, 24, 2.f, 1.f); }
        } else if (isAct) {
            rrect(rx, rY, rw, hh, 0x5a1530, cur ? 1.f : .35f, 999);
            ring(rx, rY, rw, hh, ui::danger, 999, 1.5f, 1.f);
            txt(g_tab == 4 ? TR("Resetar tudo", "Reset all") : TR("Resetar esta aba", "Reset this tab"), rx + rw * .5f, rY + hh * .5f, ui::tRow, ui::danger, 1, 1.f);
        } else {
            rrect(rx, rY, rw, fy(rh), cur ? ui::s4 : ui::s2, 1.f, ui::rad12);
            ring(rx, rY, rw, fy(rh), ui::bd1, ui::rad12, 1.f, 1.f);
            txt(itemLabel(*it), rx + fx(12), rY + hh * .5f, ui::tRow, ui::t1, 0, 1.f);
            char v[48]; valueText(*it, v, sizeof v, cur);
            const float vx = rx + rw - fx(12), cyp = rY + hh * .5f;
            if (it->kind == K_NUM) {
                const float frac = (it->num - it->mn) / (it->mx - it->mn), trw = fx(110), trx = vx - fx(60 + 12) - trw;
                rrect(trx, cyp - fy(3), trw, fy(6), ui::s3, 1.f, 999);
                rrect(trx, cyp - fy(3), trw * frac, fy(6), ui::accent, 1.f, 999);
                circle(trx + trw * frac, cyp, 9, pc(ui::cream, 1, g_pk));
                circle(trx + trw * frac, cyp, 5, pc(ui::accent, 1, g_pk));
                txt(v, vx, cyp, ui::tVal, ui::t1, 2, 1.f);
            } else if (it->kind == K_BOOL) {
                const bool on = it->num > .5f; const float tw2 = fx(48), tx2 = vx - tw2;
                rrect(tx2, cyp - fy(14), tw2, fy(28), on ? ui::accent : ui::s3, 1.f, 999);
                if (!on) ring(tx2, cyp - fy(14), tw2, fy(28), ui::bd2, 999, 1.f, 1.f);
                circle(on ? tx2 + tw2 - fx(14) : tx2 + fx(14), cyp, 10, pc(on ? 0xffffff : ui::t3, 1, g_pk));
                txt(v, tx2 - fx(10), cyp, ui::tCap, ui::t2, 2, 1.f);
            } else if (it->kind == K_ENUM && it->mx <= 2.f) {
                const int cnt = int(it->mx) + 1; float widths[3]; float tot = fx(8);
                for (int o = 0; o < cnt; ++o) { char nm[24]; enumName(*it, o, nm, sizeof nm); widths[o] = fmaxf(fx(56), getTextWidth(nm, fy(ui::tVal)) + fx(24)); tot += widths[o]; }
                const float xx = vx - tot; rrect(xx, cyp - fy(20), tot, fy(40), ui::s3, 1.f, 999);
                float sx = xx + fx(4);
                for (int o = 0; o < cnt; ++o) {
                    char nm[24]; enumName(*it, o, nm, sizeof nm);
                    const bool act = o == int(it->num);
                    if (act) rrect(sx, cyp - fy(16), widths[o], fy(32), ui::cream, 1.f, 999);
                    txt(nm, sx + widths[o] * .5f, cyp, ui::tVal, act ? ui::onacc : ui::t2, 1, 1.f);
                    sx += widths[o];
                }
            } else if (it->kind == K_COLOR) {
                const float hw = getTextWidth(v, fy(ui::tVal));
                txt(v, vx, cyp, ui::tVal, ui::t1, 2, 1.f);
                circle(vx - hw - fx(22), cyp, 16, pc(ui::cream, 1, g_pk));
                circle(vx - hw - fx(22), cyp, 14, (it->rgb << 8) | uint32_t(g_pk * 255));
                if (cur) {
                    const char* md[3] = {TR("Matiz", "Hue"), TR("Saturação", "Sat"), TR("Brilho", "Val")};
                    float cxp = rx + fx(12); const float cy2 = rY + fy(ui::rowH + 22);
                    for (int m = 0; m < 3; ++m) {
                        const float w2 = getTextWidth(md[m], fy(14.f)) + fx(20);
                        rrect(cxp, cy2 - fy(12), w2, fy(24), m == g_colMode ? ui::cream : ui::s3, 1.f, 999);
                        txt(md[m], cxp + w2 * .5f, cy2, 14.f, m == g_colMode ? ui::onacc : ui::t2, 1, 1.f);
                        cxp += w2 + fx(6);
                    }
                    cxp += fx(6);
                    for (int p = 0; p < 12; ++p) { circle(cxp + fx(8), cy2, 8, (kPresets[p] << 8) | 0xFF); if (kPresets[p] == it->rgb) ring(cxp - fx(1), cy2 - fy(9), fx(18), fy(18), 0xffffff, 9, 1.5f, 1.f); cxp += fx(18); }
                }
            } else txt(v, vx, cyp, ui::tVal, ui::t1, 2, 1.f);
        }
        if (cur && !isLead) {
            const float h2 = isAct ? hh : fy(rh);
            ring(rx - fx(2), rY - fy(2), rw + fx(4), h2 + fy(4), 0xffffff, ui::rad12 + 2, 2.f, 1.f);
            ring(rx - fx(4), rY - fy(4), rw + fx(8), h2 + fy(8), ui::accent, ui::rad12 + 4, 2.f, 1.f);
        }
    }
    clipEnd();
    if (contentPx > bodyPx) {   // scrollbar thumb 8px
        const float th = bodyH * bodyPx / contentPx, ty = bodyTop + (bodyH - th) * (g_scroll / (contentPx - bodyPx));
        rrect(x0 + W - fx(12), ty, fx(6), th, ui::bd2, 1.f, 999);
    }
    if (N("padHints") > .5f) drawHint(x0 + fx(16), y0 + Hh - fy(ui::hintH + 16), W - fx(32), 1.f);
    if (g_toastT > 0) {
        const float tw3 = getTextWidth(g_toast, fy(14.f)) + fx(56), th = fy(44);
        const float tx3 = x0 + (W - tw3) / 2, ty3 = y0 + Hh - fy(ui::hintH + 16 + 56);
        rrect(tx3, ty3, tw3, th, ui::s4, 1.f, 16); ring(tx3, ty3, tw3, th, ui::bd2, 16, 1.f, 1.f);
        circle(tx3 + fx(20), ty3 + th * .5f, 6, pc(g_toastKind == 's' ? ui::success : g_toastKind == 'e' ? ui::danger : ui::t3, 1, 1.f));
        txt(g_toast, tx3 + fx(34), ty3 + th * .5f, 14.f, ui::t1, 0, 1.f);
    }
    if (g_dlg) {
        rrect(x0, y0, W, Hh, ui::bg0, .7f, ui::rad20);
        const float dw = fx(320), dh = fy(150), dx = x0 + (W - dw) / 2, dy = y0 + (Hh - dh) / 2;
        rrect(dx, dy, dw, dh, ui::s4, 1.f, 16); ring(dx, dy, dw, dh, ui::bd2, 16, 1.f, 1.f);
        char t[96]; if (g_dlg == 2) strcpy_s(t, TR("Resetar tudo?", "Reset everything?")); else sprintf_s(t, TR("Resetar aba “%s”?", "Reset tab “%s”?"), tabs[g_tab]);
        txt(t, dx + fx(20), dy + fy(30), 18.f, ui::t1, 0, 1.f, g_fontTitle);
        txt(TR("Volta ao padrão. Dá para desfazer.", "Back to defaults. Can be undone."), dx + fx(20), dy + fy(62), 14.f, ui::t2, 0, 1.f);
        const char* b0 = TR("Cancelar", "Cancel"), *b1 = TR("Resetar", "Reset");
        const float bw1 = getTextWidth(b1, fy(14.f)) + fx(40), bw0 = getTextWidth(b0, fy(14.f)) + fx(40), by = dy + dh - fy(60);
        const float bx1 = dx + dw - fx(20) - bw1, bx0 = bx1 - fx(8) - bw0;
        rrect(bx0, by, bw0, fy(40), ui::s4, 1.f, 999); ring(bx0, by, bw0, fy(40), ui::bd2, 999, 1.f, 1.f);
        ring(bx1, by, bw1, fy(40), ui::danger, 999, 1.5f, 1.f);
        txt(b0, bx0 + bw0 * .5f, by + fy(20), 14.f, ui::t1, 1, 1.f); txt(b1, bx1 + bw1 * .5f, by + fy(20), 14.f, ui::danger, 1, 1.f);
        const float fxp = g_dlgF == 0 ? bx0 : bx1, fw = g_dlgF == 0 ? bw0 : bw1;
        ring(fxp - fx(2), by - fy(2), fw + fx(4), fy(44), 0xffffff, 22, 2.f, 1.f); ring(fxp - fx(4), by - fy(4), fw + fx(8), fy(48), ui::accent, 24, 2.f, 1.f);
    }
    if (!g_havePad && g_tab == 3) txt(TR("Controle não detectado", "Controller not detected"), x0 + fx(16), y0 + Hh - fy(ui::hintH + 16 + 14), 14.f, ui::t3, 0, 1.f);
}

// ---------------------------------------------------------------- main loop
static HWND g_gameWnd;
static BOOL CALLBACK enumWnd(HWND h, LPARAM) {
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)) {
        RECT r; GetClientRect(h, &r);
        if (r.right > 320 && r.bottom > 200) { g_gameWnd = h; return FALSE; }
    }
    return TRUE;
}
static void updateAspect() {
    if (!g_gameWnd || !IsWindow(g_gameWnd)) { g_gameWnd = nullptr; EnumWindows(enumWnd, 0); }
    RECT r;
    if (g_gameWnd && GetClientRect(g_gameWnd, &r) && r.bottom > 0) { g_asp = float(r.right) / float(r.bottom); g_pxH = float(r.bottom); }
}
static void layout() {
    g_S = fminf(1.5f, fmaxf(.67f, g_pxH / 1080.f));
    const float sc = N("scale") / 100.f;
    const float diam = L.dialDiameterOfHeight * sc;        // dial diameter as a fraction of screen height (500 design units = 0.5*diam... see below)
    g_s = diam / (2.f * L.R);                    // 1 design unit in screen-height fractions (R=235 -> diam/2)
    const float szH = diam, szW = diam / g_asp;
    const float mH = N("offY") / 500.f, mW = N("offX") / 500.f / g_asp;
    Item* a = find("anchor"); char an[24]; enumName(*a, int(a->num), an, sizeof an);
    const bool isLeft = strstr(an, "left") != nullptr, Rr = strstr(an, "right") != nullptr;
    const bool T = !strncmp(an, "top", 3), B = !strncmp(an, "bottom", 6);
    const float x = isLeft ? mW : Rr ? 1.f - szW - mW : (1.f - szW) / 2.f;
    const float y = T ? mH : B ? 1.f - szH - mH : (1.f - szH) / 2.f;
    g_cx = x + szW / 2; g_cy = y + szH / 2;
    g_alpha = N("opacity") / 100.f;
}

static float toastGame = 0; static char g_gameToast[80];
static void drawGameToast() {
    const float w = fx(360), h = fy(52), x = .5f - w / 2, y = fy(24);
    drawGradient(x, y, w, h, 0x1c1226F0, 0x1c1226F0, 0, fy(14), 0.f);
    drawGradient(x, y, w, h, 0xd0509eFF, 0xd0509eFF, 0, fy(14), fy(1.5f));
    drawTextFont(g_gameToast, x + fx(18), y + h * .5f - fy(16) * .62f, fy(16), 0xFFFFFFFF, 0, g_fontBig);
}
static void scriptMain() {
    char dir[MAX_PATH];
    GetModuleFileNameA(g_module, dir, MAX_PATH);
    char* sl = strrchr(dir, '\\'); if (sl) *sl = 0;
    sprintf_s(g_ini, "%s\\DuskDial.ini", dir);
    loadAll();
    {   // first run: write the file so the user can edit it
        char v[8];
        if (configGetStringIn(g_ini, kSec, "unit", nullptr, v, sizeof v) < 0) writeAll();
    }
    {
        VhTextStyle st = {}; st.size = sizeof(st); st.font = 0; st.textSize = 0.0145f; st.rgba = 0xFFFFFFCC; st.align = 0; st.fit = VH_TEXT_SHRINK;
        g_hintStyle = textStyleCreate(&st);
    }
    g_fontBig = createFont("Segoe UI", 700, 0);
    g_fontTitle = createFont("Segoe UI", 800, 0); if (g_fontTitle < 0) g_fontTitle = g_fontBig;
    g_logoTex = createTextureFromPixels(kLockup2x, 278, 72);
    if (g_fontBig < 0) g_fontBig = 0;
    dd::init(dd::defaultConfig(g_module, dir));
    logLine("DuskDial: running");
    float shown = 0; ULONGLONG last = GetTickCount64(); int tick = 0, ver = configVersionIn(g_ini);
    for (;;) {
        const ULONGLONG now = GetTickCount64();
        const float dt = fminf(.05f, float(now - last) / 1000.f); last = now;
        if (!(tick++ % 120)) updateAspect();
        if (configVersionIn(g_ini) != ver) { ver = configVersionIn(g_ini); loadAll(); }
        readPad();
        dd::tick(); syncUpd();
        if (g_upd.toast && N("updNotify") > .5f && !g_open) { char b[80]; sprintf_s(b, TR("DuskDial %s disponível", "DuskDial %s available"), g_upd.newVer); logLine(b); dd::dismissToast(); toastGame = 4.f; strcpy_s(g_gameToast, b); }
        if (toastGame > 0 && !g_open) { toastGame -= dt; drawGameToast(); }
        {
            const bool combo = g_havePad && padComboDown();
            static bool comboPrev = false;
            const bool wasOpen = g_open;
            if (take(keyFromName(find("toggleKey")->text)) && !g_waitKey) g_open = !g_open;
            if (combo && !comboPrev && !g_waitKey) g_open = !g_open;
            if (combo && !g_open) holdGamePad(g_module, nullptr, kPadAll);  // keep the combo from the game
            comboPrev = combo;
            if (g_open && !wasOpen) { g_owner = inputOwnerPush(g_module, "DuskDial settings", VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV); g_openT = 0; g_dlg = 0; g_waitKey = 0; g_prevBtn = padButtons(); }
            if (!g_open && wasOpen && g_owner) { inputOwnerPop(g_owner); g_owner = 0; }
        }
        if (g_open) { panelInput(dt); holdGamePad(g_module, nullptr, kPadAll); }
        const Ped me = PLAYER::PLAYER_PED_ID();
        const Vehicle car = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
        float target = 0; bool show = false;
        if (car.valid()) { target = ENTITY::GET_ENTITY_SPEED(car) * 3.6f; show = true; }
        if (g_open) show = true;  // preview while editing
        shown += (target - shown) * fminf(1.f, N("smooth") * dt);
        if (show) {
            layout();
            drawDial(shown, target);
            if (g_open) drawPanel(dt);
        }
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        keyboardHandlerRegister(onKey);
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
