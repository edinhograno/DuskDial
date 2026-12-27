// GTA VI custom speedometer for ViceHook. Design spec: ../preview.html (same keys in config.ini).
// Draws with drawPoly/drawLine/drawText; speed from GET_ENTITY_SPEED. In-game settings panel (toggle key, default F12):
// Up/Down row, Left/Right change value, Enter action (color rows: Enter switches H/S/V), PageUp/PageDown or Tab: tab.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <initializer_list>

#include "natives.h"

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
static int g_tab, g_row;
static int g_colMode;  // 0 H, 1 S, 2 V
static bool g_waitKey;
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
struct Act { bool up, down, left, right, enter, back, tabN, tabP, reset, any; int fast; float rsx, rsy; };
static VhPad g_pad; static bool g_havePad; static unsigned g_prevBtn; static bool g_usingPad;
static float g_rep[4]; static int g_owner;
static bool g_confirm;
static unsigned comboMask(const char* name) {
    struct E { const char* n; unsigned m; } t[] = {{"LB+RB+VIEW", PAD_LB | PAD_RB | PAD_BACK}, {"LB+RB+Y", PAD_LB | PAD_RB | PAD_Y},
        {"LB+RB+LS", PAD_LB | PAD_RB | PAD_LS}, {"LB+RB+RS", PAD_LB | PAD_RB | PAD_RS}, {"LT+RT+VIEW", PAD_BACK}, {"LS+RS", PAD_LS | PAD_RS}};
    for (auto& e : t) if (!_stricmp(e.n, name)) return e.m;
    return PAD_LB | PAD_RB | PAD_BACK;
}
static unsigned padButtons() {  // buttons incl. triggers mapped to virtual bits 0x10000/0x20000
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
    if (!g_havePad) { memset(&g_pad, 0, sizeof g_pad); }
}
static Act gather(float dt) {
    Act a = {};
    a.up = take(VK_UP); a.down = take(VK_DOWN); a.left = take(VK_LEFT); a.right = take(VK_RIGHT);
    a.enter = take(VK_RETURN); a.back = take(VK_BACK) || take(VK_ESCAPE); a.tabN = take(VK_NEXT) || take(VK_TAB); a.tabP = take(VK_PRIOR);
    a.reset = take(VK_DELETE);
    a.any = a.up || a.down || a.left || a.right || a.enter || a.back || a.tabN || a.tabP || a.reset;
    if (keyIsDown(VK_SHIFT)) a.fast = 1;
    if (g_havePad) {
        const unsigned b = padButtons(), pressed = b & ~g_prevBtn;
        const unsigned dir[4] = {PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT};
        bool* out[4] = {&a.up, &a.down, &a.left, &a.right};
        const float lx = float(g_pad.thumbLX) / 32767.f, ly = float(g_pad.thumbLY) / 32767.f;
        const bool stick = N("padStick") > .5f;
        const bool sd[4] = {ly > .6f, ly < -.6f, stick && lx < -.6f, stick && lx > .6f};
        for (int i = 0; i < 4; ++i) {
            const bool held = (b & dir[i]) || sd[i];
            if (held) { g_rep[i] += dt; if (pressed & dir[i] || g_rep[i] == dt || g_rep[i] > .45f) { *out[i] = true; if (g_rep[i] > .45f) g_rep[i] = .45f - .07f; } }
            else g_rep[i] = 0;
        }
        if (pressed & PAD_A) a.enter = true;
        if (pressed & PAD_B) a.back = true;
        if (pressed & PAD_LB) a.tabP = true;
        if (pressed & PAD_RB) a.tabN = true;
        if (pressed & PAD_X) a.reset = true;
        char nm[8]; Item& f = *find("padFast"); enumName(f, int(f.num), nm, sizeof nm);
        const unsigned fm = !_stricmp(nm, "Y") ? PAD_Y : !_stricmp(nm, "LT") ? VH_PADMASK_LT : VH_PADMASK_RT;
        if (b & fm) a.fast = 1;
        a.rsx = float(g_pad.thumbRX) / 32767.f; a.rsy = float(g_pad.thumbRY) / 32767.f;
        if (pressed & (PAD_A | PAD_B | PAD_X | PAD_LB | PAD_RB | PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT)) g_usingPad = true;
        if (a.any) g_usingPad = false;
        a.any = a.any || (pressed & ~PAD_Y);
        g_prevBtn = b;
    }
    return a;
}
static void resetTab() {
    for (auto& it : g_items) if (it.tab == g_tab) {
        Item tmp = it; Item* keep = &it; (void)tmp;
        if (it.kind == K_ENUM) it.num = float(enumIndex(it, it.def));
        else if (it.kind == K_NUM || it.kind == K_BOOL) it.num = float(atof(it.def));
        else if (it.kind == K_COLOR) it.rgb = unsigned(strtoul(it.def + 1, nullptr, 16));
        else strcpy_s(it.text, it.def);
        saveItem(*keep);
    }
}
static const unsigned kPresets[] = {0xff3d73, 0xff8a1a, 0xffd23f, 0x3ddc84, 0x2ad4ff, 0x8a7cf5, 0xf63cc2, 0xffffff, 0xaaa3c4, 0x150f1e, 0x403a5a, 0xe6e2f2};
static void adjust(Item& it, int dir, int fast, float rsx = 0, float rsy = 0) {
    if (it.kind == K_BOOL) it.num = it.num > .5f ? 0.f : 1.f;
    else if (it.kind == K_NUM) it.num = fminf(it.mx, fmaxf(it.mn, it.num + dir * it.step * (fast ? 10.f : 1.f)));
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
    } else return;
    saveItem(it);
}
static void panelInput(float dt) {
    int idx[32]; const int n = rowsOfTab(g_tab, idx) + 1;  // +1: Reset row
    const Act a = gather(dt);
    if (g_waitKey) {
        const int k = anyKey();
        if (k) {
            if (k != VK_RETURN) { char nm[16]; nameFromKey(k, nm, sizeof nm); if (nm[0]) { Item& it = *find("toggleKey"); strcpy_s(it.text, nm); saveItem(it); } }
            g_waitKey = false;
        } else if (a.back) g_waitKey = false;
        return;
    }
    if (g_confirm && a.any && !a.reset) g_confirm = false;
    if (a.reset) { if (g_confirm) { resetTab(); g_confirm = false; } else g_confirm = true; return; }
    if (a.back) { g_open = false; return; }
    if (a.down) g_row = (g_row + 1) % n;
    if (a.up) g_row = (g_row + n - 1) % n;
    if (a.tabN) { g_tab = (g_tab + 1) % 4; g_row = 0; }
    if (a.tabP) { g_tab = (g_tab + 3) % 4; g_row = 0; }
    if (g_row >= n) g_row = 0;
    if (g_row == n - 1) { if (a.enter) { if (g_confirm) { resetTab(); g_confirm = false; } else g_confirm = true; } return; }
    Item& it = g_items[idx[g_row]];
    const float rsx = fabsf(a.rsx) > .25f ? a.rsx : 0.f, rsy = fabsf(a.rsy) > .25f ? a.rsy : 0.f;
    if (a.left) adjust(it, -1, a.fast);
    if (a.right) adjust(it, 1, a.fast);
    if (it.kind == K_COLOR && (rsx != 0.f || rsy != 0.f)) adjust(it, 0, 0, rsx, rsy);
    if (a.enter) {
        if (it.kind == K_COLOR) {
            if (g_usingPad) { int cur = -1; for (int i = 0; i < 12; ++i) if (kPresets[i] == it.rgb) cur = i; it.rgb = kPresets[(cur + 1) % 12]; saveItem(it); }
            else g_colMode = (g_colMode + 1) % 3;
        }
        else if (it.kind == K_KEY) g_waitKey = true;
        else adjust(it, 1, 0);
    }
}
static void drawPanel() {
    const float H = 1.f, W = g_asp;
    const float u = 0.0185f;  // text size
    const float x = 0.03f, w = 0.34f / g_asp * 1.0f * 1.6f, y = 0.12f;
    int idx[32]; const int n = rowsOfTab(g_tab, idx);
    const float rowH = 0.036f, hh = 0.045f, th = 0.04f;
    const float total = hh + th + rowH * float(n + 1) + 0.02f;
    (void)H; (void)W;
    drawGradient(x, y, w, total, 0x2A1640F2, 0x1E1030F2, 0, 0.008f, 0.f);
    drawGradient(x, y, w, hh, 0x4A2A6EFF, 0x4A2A6EFF, 0, 0.008f, 0.f);
    drawText("SPEEDOMETER SETTINGS", x + 0.01f, y + 0.009f, u, 0xFFFFFFFF, 0);
    const float tw = w / 4;
    for (int t = 0; t < 4; ++t) {
        drawRect(x + tw * float(t), y + hh, tw, th, t == g_tab ? 0x6B3AA0FF : 0x3A2058FF);
        drawText(kTabs[t], x + tw * (float(t) + .5f), y + hh + 0.01f, u * .8f, t == g_tab ? 0xFFFFFFFF : 0xB9A2D6FF, 1);
    }
    for (int i = 0; i <= n; ++i) {
        const float ry = y + hh + th + 0.01f + rowH * float(i);
        if (i == g_row) drawRect(x + 0.004f, ry, w - 0.008f, rowH - 0.003f, 0xFF4F9A55);
        if (i == n) { drawText("Reset to defaults (Enter)", x + 0.012f, ry + 0.006f, u, 0xFFB0D8FF, 0); continue; }
        const Item& it = g_items[idx[i]];
        drawText(it.label, x + 0.012f, ry + 0.006f, u, 0xE6D9F5FF, 0);
        char v[48] = "";
        const float vx = x + w - 0.012f;
        if (it.kind == K_ENUM) enumName(it, int(it.num), v, sizeof v);
        else if (it.kind == K_BOOL) strcpy_s(v, it.num > .5f ? "ON" : "OFF");
        else if (it.kind == K_NUM) sprintf_s(v, "%g", double(it.num));
        else if (it.kind == K_KEY) { strcpy_s(v, g_waitKey && i == g_row ? "press a key..." : it.text); }
        else if (it.kind == K_COLOR) {
            sprintf_s(v, "#%06x %s", it.rgb, i == g_row ? (g_colMode == 0 ? "[H]" : g_colMode == 1 ? "[S]" : "[V]") : "");
            drawRect(vx - 0.095f / g_asp * 1.6f, ry + 0.004f, 0.016f, rowH - 0.011f, (it.rgb << 8) | 0xFF);
        }
        drawText(v, vx, ry + 0.006f, u, 0xFFB0D8FF, 2);
    }
    if (N("padHints") > .5f) {
        const bool ps = getPadKind() == VH_PAD_PLAYSTATION;
        const char* hk = g_confirm ? (g_usingPad ? (ps ? "Square again: reset this tab   any other: cancel" : "X again: reset this tab   any other: cancel")
                                                    : "Delete again: reset this tab   any other: cancel")
                         : g_usingPad ? (ps ? "D-pad: choose/change   Cross: select   Circle: close   L1/R1: tab   Square: reset tab   hold R2: x10   R-stick: colour"
                                            : "D-pad: choose/change   A: select   B: close   LB/RB: tab   X: reset tab   hold RT: x10   R-stick: colour")
                                      : "Up/Down: choose   Left/Right: change (Shift x10)   Enter: select   Esc: close   PgUp/PgDn: tab   Del: reset tab";
        drawGradient(x, y + total + 0.004f, w, 0.05f, 0x1E1030F0, 0x2A1640F0, 0, 0.008f, 0.f);
        drawTextStyled(hk, x + 0.008f, y + total + 0.008f, w - 0.016f, 0.042f, g_hintStyle);
    }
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
    if (g_gameWnd && GetClientRect(g_gameWnd, &r) && r.bottom > 0) g_asp = float(r.right) / float(r.bottom);
}
static void layout() {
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

static void scriptMain() {
    char dir[MAX_PATH];
    GetModuleFileNameA(g_module, dir, MAX_PATH);
    char* sl = strrchr(dir, '\\'); if (sl) *sl = 0;
    sprintf_s(g_ini, "%s\\config.ini", dir);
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
    if (g_fontBig < 0) g_fontBig = 0;
    logLine("GTA6Speedo: running");
    float shown = 0; ULONGLONG last = GetTickCount64(); int tick = 0, ver = configVersionIn(g_ini);
    for (;;) {
        const ULONGLONG now = GetTickCount64();
        const float dt = fminf(.05f, float(now - last) / 1000.f); last = now;
        if (!(tick++ % 120)) updateAspect();
        if (configVersionIn(g_ini) != ver) { ver = configVersionIn(g_ini); loadAll(); }
        readPad();
        {
            const bool combo = g_havePad && padComboDown();
            static bool comboPrev = false;
            const bool wasOpen = g_open;
            if (take(keyFromName(find("toggleKey")->text)) && !g_waitKey) g_open = !g_open;
            if (combo && !comboPrev && !g_waitKey) g_open = !g_open;
            if (combo && !g_open) holdGamePad(g_module, nullptr, kPadAll);  // keep the combo from the game
            comboPrev = combo;
            if (g_open && !wasOpen) { g_owner = inputOwnerPush(g_module, "GTA6Speedo settings", VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV); g_confirm = false; g_prevBtn = padButtons(); }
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
            if (g_open) drawPanel();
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
