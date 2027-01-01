// DuskDial - GTA VI custom speedometer for ViceHook. Design spec: ../preview.html (same keys in config.ini).
// Draws with drawPoly/drawLine/drawText; speed from GET_ENTITY_SPEED. In-game settings panel (toggle key, default Page Up; Page Up opens AND closes; tabs switch with Tab / Shift+Tab (PgUp/PgDn only when they are not the open key)):
// Up/Down row, Left/Right change value, Enter action (color rows: Enter switches H/S/V), Tab / Shift+Tab: tab (PageUp/PageDown too when not the open key).
#include <stdarg.h>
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
#include "nightrun_sim.h"

static HMODULE g_module;
static char g_ini[MAX_PATH];
// Fixed-buffer text: NEVER sprintf_s / strcpy_s / strcat_s into a fixed array. An overflow there calls the CRT's invalid-parameter handler = fast-fail 0xc0000409 (the r5 and r7 crashes).
// dd_cpy / dd_fmt / dd_cat take an ARRAY (the size is deduced) and truncate; the pointer + capacity forms use the _TRUNCATE variants directly.
template <size_t N> static void dd_cpy(char (&d)[N], const char* s) { strncpy_s(d, N, s ? s : "", _TRUNCATE); }
template <size_t N> static void dd_cat(char (&d)[N], const char* s) { strncat_s(d, N, s ? s : "", _TRUNCATE); }
template <size_t N> static int dd_fmt(char (&d)[N], const char* f, ...) { va_list ap; va_start(ap, f); const int r = _vsnprintf_s(d, N, _TRUNCATE, f, ap); va_end(ap); return r; }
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
    {"enabled", "Show speedometer", 0, K_BOOL, 0, 1, 1, nullptr, 1, 0, "", "1"},   // off = no dial in the game; the panel still opens so it can be turned back on (the preview stays while the panel is open)
    {"skin", "Skin", 0, K_ENUM, 0, 0, 1, "dusk", 0, 0, "", "dusk"},   // row hidden until kSkins has 2+ entries; options must list the ids of kSkins in order
    {"unit", "Unit", 0, K_ENUM, 0, 1, 1, "kmh|mph", 0, 0, "", "kmh"},
    {"showMph", "Second line (mph/km/h)", 0, K_BOOL, 0, 1, 1, nullptr, 1, 0, "", "1"},
    {"showGear", "Show gear", 0, K_BOOL, 0, 1, 1, nullptr, 1, 0, "", "1"},   // Coastline only (hidden for the other skins)
    {"ringW", "Ring thickness", 0, K_NUM, 1, 10, 0.5f, nullptr, 4.7f, 0, "", "4.7"},
    {"smooth", "Needle smoothing", 0, K_NUM, 1, 40, 1, nullptr, 7, 0, "", "7"},
    {"scale", "Scale %", 0, K_NUM, 50, 200, 5, nullptr, 100, 0, "", "100"},
    {"opacity", "Opacity %", 0, K_NUM, 20, 100, 5, nullptr, 100, 0, "", "100"},
    {"anchor", "Anchor", 1, K_ENUM, 0, 8, 1, kAnchors, 8, 0, "", "bottom-right"},
    {"offX", "Offset X", 1, K_NUM, -200, 400, 5, nullptr, 20, 0, "", "20"},
    {"offY", "Offset Y", 1, K_NUM, -200, 400, 5, nullptr, 20, 0, "", "20"},
    {"panAnchor", "Panel anchor", 1, K_ENUM, 0, 9, 1, "auto|top-left|top-center|top-right|middle-left|center|middle-right|bottom-left|bottom-center|bottom-right", 0, 0, "", "auto"},
    {"panX", "Panel offset X", 1, K_NUM, 0, 800, 8, nullptr, 32, 0, "", "32"},
    {"panY", "Panel offset Y", 1, K_NUM, 0, 600, 8, nullptr, 32, 0, "", "32"},
    {"panScale", "Panel size %", 1, K_NUM, 80, 150, 10, nullptr, 100, 0, "", "100"},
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
    {"toggleKey", "Keyboard: open panel (Enter, press key)", 3, K_KEY, 0, 0, 0, nullptr, 0, 0, "PAGEUP", "PAGEUP"},
    {"padOpen", "Controller: open panel", 3, K_ENUM, 0, 5, 1, "LB+RB+VIEW|LB+RB+Y|LB+RB+LS|LB+RB+RS|LT+RT+VIEW|LS+RS", 0, 0, "", "LB+RB+VIEW"},
    {"padFast", "Controller: hold = x10 step", 3, K_ENUM, 0, 2, 1, "RT|Y|LT", 0, 0, "", "RT"},
    {"padStick", "Controller: left stick changes values", 3, K_BOOL, 0, 1, 1, nullptr, 0, 0, "", "0"},
    {"padHints", "Show button hints", 3, K_BOOL, 0, 1, 1, nullptr, 1, 0, "", "1"},
    {"updCheck", "Check on game start", 4, K_BOOL, 0, 1, 1, nullptr, 1, 0, "", "1"},
    {"updNotify", "Notify in game", 4, K_BOOL, 0, 1, 1, nullptr, 1, 0, "", "1"},
    {"updChannel", "Channel", 4, K_ENUM, 0, 1, 1, "stable|beta", 0, 0, "", "stable"},
    {"lang", "Language", 4, K_ENUM, 0, 1, 1, "pt|en", 0, 0, "", "pt"},
    {"tipSeen", "First-run tip shown", 9, K_BOOL, 0, 1, 1, nullptr, 0, 0, "", "0"},   // tab 9 = not shown in the panel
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
static void enumShow(const Item& it, int idx, char* out, size_t cap);
static void setDefaults() {
    for (auto& it : g_items) {
        if (it.kind == K_ENUM) it.num = float(enumIndex(it, it.def));
        else if (it.kind == K_NUM || it.kind == K_BOOL) it.num = float(atof(it.def));
        else if (it.kind == K_COLOR) it.rgb = unsigned(strtoul(it.def + 1, nullptr, 16));
        else dd_cpy(it.text, it.def);
    }
}
static void saveItem(const Item& it) {
    char v[40];
    if (it.kind == K_ENUM) enumName(it, int(it.num), v, sizeof v);
    else if (it.kind == K_BOOL) dd_fmt(v, "%d", int(it.num));
    else if (it.kind == K_NUM) dd_fmt(v, "%g", double(it.num));
    else if (it.kind == K_COLOR) dd_fmt(v, "#%06x", it.rgb);
    else dd_cpy(v, it.text);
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
        else dd_cpy(it.text, v);
    }
}
static void writeAll() { for (auto& it : g_items) saveItem(it); }
static float N(const char* k) { return find(k)->num; }
static unsigned C(const char* k) { return find(k)->rgb; }

// ---------------------------------------------------------------- keys
static int keyFromName(const char* s) {
    if (s[0] == 'F' && atoi(s + 1) >= 1 && atoi(s + 1) <= 12) return VK_F1 + atoi(s + 1) - 1;
    if (!_stricmp(s, "PAGEUP") || !_stricmp(s, "PAGE UP") || !_stricmp(s, "PGUP") || !_stricmp(s, "PRIOR")) return VK_PRIOR;
    if (!_stricmp(s, "PAGEDOWN") || !_stricmp(s, "PAGE DOWN") || !_stricmp(s, "PGDN") || !_stricmp(s, "NEXT")) return VK_NEXT;
    if (!_stricmp(s, "HOME")) return VK_HOME;
    if (!_stricmp(s, "END")) return VK_END;
    if (!_stricmp(s, "INSERT")) return VK_INSERT;
    if (!_stricmp(s, "DELETE")) return VK_DELETE;
    if (!_stricmp(s, "PAUSE")) return VK_PAUSE;
    if (strlen(s) == 1) return toupper(static_cast<unsigned char>(s[0]));
    return VK_PRIOR;   // unknown name: the shipped default
}
static void nameFromKey(int vk, char* out, size_t cap) {
    if (vk >= VK_F1 && vk <= VK_F12) _snprintf_s(out, cap, _TRUNCATE, "F%d", vk - VK_F1 + 1);
    else if (vk == VK_PRIOR) strncpy_s(out, cap, "PAGEUP", _TRUNCATE);
    else if (vk == VK_NEXT) strncpy_s(out, cap, "PAGEDOWN", _TRUNCATE);
    else if (vk == VK_HOME) strncpy_s(out, cap, "HOME", _TRUNCATE);
    else if (vk == VK_END) strncpy_s(out, cap, "END", _TRUNCATE);
    else if (vk == VK_INSERT) strncpy_s(out, cap, "INSERT", _TRUNCATE);
    else if (vk == VK_DELETE) strncpy_s(out, cap, "DELETE", _TRUNCATE);
    else if (vk == VK_PAUSE) strncpy_s(out, cap, "PAUSE", _TRUNCATE);
    else if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) _snprintf_s(out, cap, _TRUNCATE, "%c", char(vk));
    else out[0] = 0;
}
static std::atomic<unsigned> g_pressed[256 / 32];
static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (key < 256 && !isUp && !wasDown) g_pressed[key / 32].fetch_or(1u << (key % 32));
}
static bool take(int vk) {
    return (g_pressed[vk / 32].fetch_and(~(1u << (vk % 32))) >> (vk % 32)) & 1u;
}
// ROOT CAUSE of "first Page Up after game start shows no panel": onKey() latches EVERY key press into g_pressed, but only the panel consumes them.
// ESC / Enter / Backspace / arrows / Delete pressed in the game's own menus while the panel was closed stayed latched; the first frame after opening read them
// as "back" (closes the panel in the same frame), Enter, Delete (reset dialog), ... Second press worked because the first had consumed the stale bits.
// Fix: while the panel is closed keep only the open key latched, and wipe everything when it opens.
static void drainKeysExcept(int keep) {
    for (int w = 0; w < 256 / 32; ++w) g_pressed[w].fetch_and((keep >= 0 && keep / 32 == w) ? (1u << (keep % 32)) : 0u);
}
static int anyKey() {
    for (int k = 8; k < 255; ++k) if (take(k)) return k;
    return 0;
}

// ---------------------------------------------------------------- drawing helpers (design units: 500 canvas, origin = dial center)
static float g_cx, g_cy, g_s, g_asp = 16.f / 9.f, g_alpha = 1.f;
static bool g_thumb;     // true while drawSkinThumb renders (small preview in the skin selector): Nightrun uses a fixed demo state (40 km/h, gear 1), Dusk drops its second line; the real sim is untouched
static int g_fontBig = 0, g_fontNr = 0, g_fontNrM = 0, g_fontCs = 0, g_fontCsM = 0;   // Nightrun: Bahnschrift 700 / 500 (fallback: built-in fonts)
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
        char b[8]; dd_fmt(b, "%d", int(mx * float(i) / 4.f + .5f));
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
    char b[32]; dd_fmt(b, "%d", int((mph ? kmhNum * 0.621371f : kmhNum) + .5f));
    {
        float p[2]; pt(0, L.numBase - L.numPx * 0.92f, p);
        drawTextFont(b, p[0], p[1], L.numPx * g_s, col(C("speedText")), 1, g_fontBig);
    }
    if (N("showMph") > .5f && !g_thumb) {   // thumbnail: no second line (it collides with the unit label at that size); real dial pixels unchanged
        if (mph) dd_fmt(b, "%d km/h", int(kmhNum + .5f)); else dd_fmt(b, "%d mph", int(kmhNum * 0.621371f + .5f));
        text(b, 0, L.subBase, L.subPx, C("mphText"), 1, 0);
    }
}

// ---------------------------------------------------------------- skin "Nightrun": blue neon tachometer (design: skin2/SPEC.md + skin2/preview.html, constants copied 1:1)
// All geometry is in the SPEC's reference pixels (ref.png, centre = gauge centre, angles clockwise from +X) times nrd::kU.
// RPM needle and gear digit come from the speed-only model in nightrun_sim.h (the game exposes neither): the RPM is ESTIMATED.
static nr::Sim g_nr;     // advanced once per frame by scriptMain, never by a draw function
namespace nrd {
constexpr float kU = 1.7f;   // reference px -> design units: ring outer 134.5 -> 228.7 (Dusk body R = 234.1), same on-screen size class
constexpr float kA0 = 135.f, kSweep = 270.f;
static void P(float deg, float r, float* o) { const float t = deg * kPi / 180.f; pt(cosf(t) * r * kU, sinf(t) * r * kU, o); }
static void XY(float x, float y, float* o) { pt(x * kU, y * kU, o); }
constexpr unsigned rgb(int r, int g, int b) { return (unsigned(r) << 16) | (unsigned(g) << 8) | unsigned(b); }
static void sector(float a0, float a1, float r0, float r1, unsigned c, float al) {
    float xy[8]; P(a0, r0, xy); P(a0, r1, xy + 2); P(a1, r1, xy + 4); P(a1, r0, xy + 6);
    drawPoly(xy, 4, col(c, al));
}
static void arcBand(float a0, float a1, float r0, float r1, float step, unsigned c, float al, float ov = 0.f) {
    for (float a = a0; a < a1 - 1e-3f; a += step) sector(a, fminf(a1, a + step + ov), r0, r1, c, al);
}
// butt-ended stroke between two points (ref px), ends optionally extended (e0/e1) so right-angle joints close like a miter
static void seg(float x0, float y0, float x1, float y1, float w, unsigned c, float al, float e0 = 0.f, float e1 = 0.f) {
    float dx = x1 - x0, dy = y1 - y0; const float l = sqrtf(dx * dx + dy * dy);
    if (l < 1e-4f) return;
    dx /= l; dy /= l;
    const float nx = -dy * w * .5f, ny = dx * w * .5f;
    x0 -= dx * e0; y0 -= dy * e0; x1 += dx * e1; y1 += dy * e1;
    float xy[8]; XY(x0 + nx, y0 + ny, xy); XY(x1 + nx, y1 + ny, xy + 2); XY(x1 - nx, y1 - ny, xy + 4); XY(x0 - nx, y0 - ny, xy + 6);
    drawPoly(xy, 4, col(c, al));
}
static void radial(float deg, float r0, float r1, float w, unsigned c, float al) {
    const float t = deg * kPi / 180.f, cs = cosf(t), sn = sinf(t);
    seg(cs * r0, sn * r0, cs * r1, sn * r1, w, c, al);
}
// tapered needle piece: half widths h0 -> h1 from (x0,y0) to (x1,y1)
static void taper(float x0, float y0, float x1, float y1, float h0, float h1, unsigned c, float al) {
    float dx = x1 - x0, dy = y1 - y0; const float l = sqrtf(dx * dx + dy * dy);
    if (l < 1e-4f) return;
    const float nx = -dy / l, ny = dx / l;
    float xy[8]; XY(x0 + nx * h0, y0 + ny * h0, xy); XY(x1 + nx * h1, y1 + ny * h1, xy + 2); XY(x1 - nx * h1, y1 - ny * h1, xy + 4); XY(x0 - nx * h0, y0 - ny * h0, xy + 6);
    drawPoly(xy, 4, col(c, al));
}
static void ctext(const char* s, float x, float y, float em, unsigned c, float al, int font) {   // centred, (x,y) = visual centre of capitals
    float p[2]; XY(x, y - em * .62f, p);
    drawTextFont(s, p[0], p[1], em * kU * g_s, col(c, al), 1, font);
}
static void spaced(const char* s, float x, float y, float pitch, float em, unsigned c, float al, int font) {   // x-scale emulation: one glyph at a time, wider pitch
    const int n = int(strlen(s)); char b[2] = {0, 0};
    for (int i = 0; i < n; ++i) { b[0] = s[i]; ctext(b, x + (float(i) - float(n - 1) * .5f) * pitch, y, em, c, al, font); }
}
// squarish vector digits (preview.html GL table): polylines in a unit box
static const float kG0[] = {5, 0,0, 1,0, 1,1, 0,1, 0,0, 0};
static const float kG1[] = {3, .15f,.25f, .6f,0, .6f,1, 0};
static const float kG2[] = {6, 0,0, 1,0, 1,.5f, 0,.5f, 0,1, 1,1, 0};
static const float kG3[] = {4, 0,0, 1,0, 1,1, 0,1, 2, .3f,.5f, 1,.5f, 0};
static const float kG4[] = {3, 0,0, 0,.58f, 1,.58f, 2, .76f,0, .76f,1, 0};
static const float kG5[] = {6, 1,0, 0,0, 0,.5f, 1,.5f, 1,1, 0,1, 0};
static const float kG6[] = {6, 1,0, 0,0, 0,1, 1,1, 1,.5f, 0,.5f, 0};
static const float kG7[] = {3, 0,0, 1,0, .4f,1, 0};
static const float kG8[] = {5, 0,0, 1,0, 1,1, 0,1, 0,0, 2, 0,.5f, 1,.5f, 0};
static const float kG9[] = {6, 1,.5f, 0,.5f, 0,0, 1,0, 1,1, 0,1, 0};
static const float* const kGl[10] = {kG0, kG1, kG2, kG3, kG4, kG5, kG6, kG7, kG8, kG9};
static void vdigit(int d, float cx, float cy, float w, float h, float sw) {
    if (d < 0 || d > 9) return;
    const unsigned c = rgb(228, 228, 236);
    for (int pass = 0; pass < 2; ++pass) {   // pass 0 = soft glow (shadowBlur 3), pass 1 = stroke
        const float* q = kGl[d];
        while (*q > 0.f) {
            const int n = int(*q++);
            for (int i = 0; i + 1 < n; ++i) {
                const float x0 = cx + (q[i * 2] - .5f) * w, y0 = cy + (q[i * 2 + 1] - .5f) * h, x1 = cx + (q[i * 2 + 2] - .5f) * w, y1 = cy + (q[i * 2 + 3] - .5f) * h;
                const float e = sw * .5f;
                seg(x0, y0, x1, y1, pass ? sw : sw + 3.5f, c, pass ? 1.f : .10f, i > 0 ? e : 0.f, i + 2 < n ? e : 0.f);
            }
            q += n * 2;
        }
    }
}
static unsigned ringCol(float f) {   // radial fill of the neon ring: 0 dark navy edge ... 1 outer edge (SPEC layer 2)
    static const float st[5] = {0.f, .22f, .5f, .78f, 1.f};
    static const unsigned cs[5] = {rgb(37, 56, 133), rgb(34, 102, 226), rgb(42, 136, 250), rgb(34, 112, 236), rgb(30, 90, 215)};
    for (int i = 0; i < 4; ++i) if (f <= st[i + 1]) return mixc(cs[i], cs[i + 1], (f - st[i]) / (st[i + 1] - st[i]));
    return cs[4];
}
}  // namespace nrd

static void drawNightrun(float, float kmhNum) {
    using namespace nrd;
    const bool mph = N("unit") > .5f;
    nr::Sim demo; demo.rpm = 5.6f; demo.gear = 1;   // thumbnail: 40 km/h in gear 1
    const nr::Sim& S = g_thumb ? demo : g_nr;
    const float rpm = fminf(10.f, fmaxf(0.f, S.rpm)), needleA = kA0 + rpm * 27.f, aEnd = kA0 + kSweep;
    // 1. dark disc, full above y=+50, fading to 0 at y=+96, feathered edge
    {
        const float yc = 50.f, rr[3] = {126.f, 125.f, 124.f}, al[3] = {.13f, .13f, .12f};
        for (int k = 0; k < 3; ++k) {
            const float a2 = asinf(yc / rr[k]) * 180.f / kPi; float xy[40]; int n = 0;
            for (int i = 0; i <= 18; ++i, ++n) P(180.f - a2 + (180.f + 2.f * a2) * float(i) / 18.f, rr[k], xy + n * 2);
            drawPoly(xy, n, col(rgb(8, 10, 20), al[k]));
        }
        // vertical fade y=+50 -> +96: real gradient rects (drawGradient is interpolated by the GPU, so no banding; stacked low-alpha slices
        // lose to 8-bit blend rounding). 8 bands, each as wide as the circle at its bottom edge (inside the disc: the top corners of each band fall inside the circle by up to ~6 design px where the alpha is already < 0.05).
        const int NB = 8; const float R = 126.f, dyb = 46.f / float(NB);
        for (int j = 0; j < NB; ++j) {
            const float y0 = yc + dyb * float(j), y1 = y0 + dyb, hw = sqrtf(R * R - y1 * y1);
            const float f0 = 1.f - dyb * float(j) / 46.f, f1 = 1.f - dyb * float(j + 1) / 46.f;
            float tl[2]; XY(-hw, y0, tl);
            drawGradient(tl[0], tl[1], 2.f * hw * kU * g_s / g_asp, dyb * kU * g_s, col(rgb(8, 10, 20), .38f * f0), col(rgb(8, 10, 20), .38f * f1), 0, 0.f, 0.f);
        }
    }
    // 2. neon ring + halos (+ the glow the preview gets from shadowBlur 9)
    {
        const float hs = 13.5f;
        static const float inR[5] = {108.f, 113.f, 117.5f, 120.f, 122.5f}, inA[4] = {.03f, .06f, .10f, .17f};
        for (int i = 0; i < 4; ++i) arcBand(kA0, aEnd, inR[i], inR[i + 1], hs, rgb(30, 100, 240), inA[i]);
        static const float ouR[4] = {134.5f, 137.f, 140.5f, 148.f}, ouA[3] = {.20f, .09f, .04f};
        for (int i = 0; i < 3; ++i) arcBand(kA0, aEnd, ouR[i], ouR[i + 1], hs, rgb(40, 115, 240), ouA[i]);
        for (int i = 0; i < 5; ++i) {   // 5 radial bands of the 12 px ring, colour sampled at the band centre
            const float r0 = 122.5f + 2.4f * float(i);
            arcBand(kA0, aEnd, r0, r0 + 2.4f, 9.f, ringCol((float(i) + .5f) / 5.f), 1.f, .3f);
        }
        for (int i = 1; i < 10; ++i) { const float c = kA0 + 27.f * float(i); sector(c - .5f, c + .5f, 122.5f, 134.5f, rgb(12, 24, 70), .45f); }
    }
    // 3. haze under the white arc: sector r79..99, alpha grows along the angle (t^1.3) and radially
    if (needleA > kA0 + .01f) {
        const float span = needleA - kA0, hstep = 6.f; const int n = int(ceilf(span / hstep));
        for (int i = 0; i < n; ++i) {
            const float a1 = kA0 + hstep * float(i), a2 = fminf(needleA, a1 + hstep), t = ((a1 + a2) * .5f - kA0) / span, k = powf(t, 1.3f);
            sector(a1, a2, 79.f, 89.f, rgb(190, 185, 195), .075f * k);
            sector(a1, a2, 89.f, 99.f, rgb(190, 185, 195), .225f * k);
        }
    }
    // 4. red zone 8.48 -> 10 at r103: width 6.5, alpha 1 -> .65, fade-in over the first ~5 deg; wide soft under-stroke
    {
        const float ra = kA0 + 8.48f * 27.f; const float rstep = 1.5f; const int n = int(ceilf((aEnd - ra) / rstep));
        for (int i = 0; i < n; ++i) {
            const float a1 = ra + rstep * float(i), a2 = fminf(aEnd, a1 + rstep), f = 1.f - .35f * float(i) / float(n), fin = fminf(1.f, .2f + float(i) * rstep / 5.f);
            sector(a1, a2, 98.f, 108.f, rgb(230, 30, 45), .12f * f * fin);
            sector(a1, a2, 103.f - 3.25f, 103.f + 3.25f, rgb(218, 62, 66), f * fin);
        }
    }
    // 5. white progress arc r100.6, width 3.4, soft glow
    if (needleA > kA0 + .01f) {
        arcBand(kA0, needleA, 100.6f - 3.7f, 100.6f + 3.7f, 9.f, rgb(255, 255, 255), .14f);
        arcBand(kA0, needleA, 100.6f - 1.7f, 100.6f + 1.7f, 9.f, rgb(228, 230, 235), 1.f);
    }
    // 6. ticks: majors r101.5..108 (+glow), minors 4 per interval, none inside the red zone
    for (int i = 0; i <= 10; ++i) {
        if (i < 10) for (int j = 1; j < 5; ++j) {
            const float v = float(i) + float(j) / 5.f;
            if (v >= 8.48f) continue;
            const bool hot = v >= 7.f;
            radial(kA0 + v * 27.f, hot ? 103.5f : 102.5f, hot ? 107.5f : 107.f, 1.6f, hot ? rgb(170, 185, 210) : rgb(150, 172, 205), hot ? .3f : .18f);
        }
        const float a = kA0 + float(i) * 27.f;
        radial(a, 101.5f, 108.f, 4.5f, rgb(220, 235, 255), .12f);
        radial(a, 101.5f, 108.f, 1.7f, rgb(214, 222, 232), 1.f);
    }
    // 8. needle r16 -> 107: bloom, halo, mid glow, tapered body, bright core; alpha ramp .15 (hub) / .6 (45%) / 1 (tip)
    {
        const float t = needleA * kPi / 180.f, ca = cosf(t), sa = sinf(t), rin = 16.f, rout = 107.f;
        const int NP = 5;
        for (int k = 0; k < NP; ++k) {
            const float f0 = float(k) / float(NP), f1 = float(k + 1) / float(NP), fm = (f0 + f1) * .5f;
            const float ramp = fm < .45f ? .15f + .45f * fm / .45f : .6f + .4f * (fm - .45f) / .55f;
            const float r0 = rin + (rout - rin) * f0, r1 = rin + (rout - rin) * f1;
            const float x0 = ca * r0, y0 = sa * r0, x1 = ca * r1, y1 = sa * r1;
            taper(x0, y0, x1, y1, 26.f, 26.f, rgb(220, 20, 30), .08f * ramp);
            taper(x0, y0, x1, y1, 15.f, 15.f, rgb(220, 20, 30), .11f * ramp);
            taper(x0, y0, x1, y1, 9.f, 9.f, rgb(225, 20, 30), .30f * ramp);
            taper(x0, y0, x1, y1, 5.5f, 5.5f, rgb(225, 20, 30), .45f * ramp);
            taper(x0, y0, x1, y1, 3.4f, 3.4f, rgb(240, 40, 50), .70f * ramp);
            taper(x0, y0, x1, y1, .45f + .75f * f0, .45f + .75f * f1, rgb(255, 115, 95), ramp);
            taper(x0, y0, x1, y1, .25f + .55f * f0, .25f + .55f * f1, rgb(255, 215, 190), ramp);
        }
    }
    // 7. numerals 0..10 at r87.6 (drawn above the needle, as in the preview)
    {
        static const float dev[11] = {3.8f, 3.7f, 1.1f, -.6f, -1.3f, -.5f, -.1f, -.2f, -1.1f, -3.5f, -3.2f};
        for (int i = 0; i <= 10; ++i) {
            const float a = (kA0 + 27.f * float(i) + dev[i]) * kPi / 180.f; char b[4]; dd_fmt(b, "%d", i);
            ctext(b, cosf(a) * 87.6f, sinf(a) * 87.6f + 1.9f, 14.f, rgb(225, 228, 235), 1.f, g_fontNr);
        }
    }
    if (needleA > kA0 + .01f) radial(needleA, 101.f, 108.f, 2.f, rgb(245, 225, 228), 1.f);
    // 9. centre texts (static)
    {
        char b[8]; const int v = nr::displaySpeed(g_thumb ? 40.f : kmhNum, mph); dd_fmt(b, "%d", v);
        const int n = int(strlen(b));
        for (int i = 0; i < n; ++i) vdigit(b[i] - '0', 257.f - 257.2f + (float(i) - float(n - 1) * .5f) * (n == 1 ? 0.f : 29.f), 189.f - 188.1f, n == 1 ? 23.f : 19.f, 19.5f, 4.5f);
        if (mph) spaced("MPH", -.2f, 213.5f - 188.1f, 9.5f, 10.f, rgb(190, 190, 200), 1.f, g_fontNrM);
        else ctext("km/h", -.2f, 213.5f - 188.1f, 10.f, rgb(190, 190, 200), 1.f, g_fontNrM);
        if (!g_thumb) {
            spaced("RPM", .8f, 140.8f - 188.1f, 8.f, 5.8f, rgb(195, 195, 205), .9f, g_fontNr);
            spaced("X1000", .1f, 146.8f - 188.1f, 4.8f, 5.8f, rgb(120, 125, 135), 1.f, g_fontNr);
        }
        const char gc[2] = {nr::gearChar(S), 0}; const float gx = .5f, gy = 240.3f - 188.1f;
        ctext(gc, gx - .5f, gy - 1.f, 17.5f, rgb(255, 255, 255), .08f, g_fontNr); ctext(gc, gx + .5f, gy + 1.f, 17.5f, rgb(255, 255, 255), .08f, g_fontNr);
        ctext(gc, gx - .6f, gy, 17.5f, rgb(228, 229, 238), 1.f, g_fontNr); ctext(gc, gx + .6f, gy, 17.5f, rgb(228, 229, 238), 1.f, g_fontNr);   // two offset passes = wider glyph (x-scale 1.7 in the preview)
    }
}

// ---------------------------------------------------------------- skin "Coastline": minimal sunset-arc speedometer (design: skin3/SPEC-owner.md + skin3/ref.png)
// Coordinates are "units" of the arc radius = 100 (ref.png measured: number right edge +20, unit +25/+15, gear +45/+43); crs::kC maps units to design units.
// Transparent background: only the arc (inactive grey translucent, active = sunset gradient by absolute position), 7 ticks, the number, KM/H and the estimated gear (1-6 / R / N).
static char g_cgear = '1'; static bool g_cgearKnown = true; static nr::GearAnim g_gearAnim; static bool g_reduceMotion;   // estimated gear 1-6 / R / N (nr::Driver: speed model + filtered natives); g_gearAnim = digit change animation, set by scriptMain; hidden until the engine native has answered "running" once
namespace crs {
constexpr float kC = 2.f, kA0 = 205.f, kSweep = 200.f, kMaxKmh = 260.f;   // 200 deg sweep from 205 deg (spec asks 210-230, ref.png measures ~190-200; the start is kept clear of 3-digit numbers)
static void P(float deg, float r, float* o) { const float t = deg * kPi / 180.f; pt(cosf(t) * r * kC, sinf(t) * r * kC, o); }
static void XYu(float x, float y, float* o) { pt(x * kC, y * kC, o); }
static void sector(float a0, float a1, float r0, float r1, unsigned c, float al) {
    float xy[8]; P(a0, r0, xy); P(a0, r1, xy + 2); P(a1, r1, xy + 4); P(a1, r0, xy + 6);
    drawPoly(xy, 4, col(c, al));
}
static void dot(float deg, float r, float rad, unsigned c, float al) {   // round cap
    float cc[2]; P(deg, r, cc); float xy[24];
    for (int i = 0; i < 12; ++i) { const float t = 2 * kPi * float(i) / 12.f; xy[i * 2] = cc[0] + cosf(t) * rad * kC * g_s / g_asp; xy[i * 2 + 1] = cc[1] + sinf(t) * rad * kC * g_s; }
    drawPoly(xy, 12, col(c, al));
}
static unsigned sunset(float f) {   // #FFB34F 0 -> #FF6285 .35 -> #EC4CA8 .68 -> #A66CFF 1
    static const float st[4] = {0.f, .35f, .68f, 1.f};
    static const unsigned cs[4] = {0xFFB34F, 0xFF6285, 0xEC4CA8, 0xA66CFF};
    f = fminf(1.f, fmaxf(0.f, f));
    for (int i = 0; i < 3; ++i) if (f <= st[i + 1]) return mixc(cs[i], cs[i + 1], (f - st[i]) / (st[i + 1] - st[i]));
    return cs[3];
}
static void utext(const char* s, float ux, float uy, float em, unsigned c, float al, int align, int font) {   // (ux,uy) = visual centre of the capitals
    float p[2]; XYu(ux, uy - em * .62f, p);
    drawTextFont(s, p[0], p[1], em * kC * g_s, col(c, al), align, font);
}
}  // namespace crs

static void drawCoastline(float kmhShown, float kmhNum) {
    using namespace crs;
    const bool mph = N("unit") > .5f;
    const float shown = g_thumb ? 40.f : (std::isfinite(kmhShown) ? kmhShown : 0.f);
    const float prog = fminf(1.f, fmaxf(0.f, (shown >= 0.f ? shown : 0.f) / kMaxKmh));
    const float head = kA0 + kSweep * prog, aEnd = kA0 + kSweep, R = 100.f, W = 2.6f;   // arc width 5.2 design px (~3 px at 1080p/100%)
    // contrast shadow under the whole arc (abutting segments, no overlap: one layer only)
    for (float a = kA0; a < aEnd - 1e-3f; a += 7.5f) sector(a, fminf(aEnd, a + 7.5f), R - W - .6f, R + W + .6f, 0x000000, .32f);
    // inactive part: translucent white, abutting segments
    const float capA = prog > .001f ? 0.f : W * .5f / R * 180.f / kPi;   // idle: round start cap on the inactive arc (segments begin after it, no double alpha)
    if (capA > 0.f) dot(kA0, R, W * .5f, 0xFFFFFF, .22f);
    for (float a = head + capA; a < aEnd - 1e-3f; a += 6.f) sector(a, fminf(aEnd, a + 6.f), R - W * .5f, R + W * .5f, 0xFFFFFF, .22f);
    // active part: opaque thin segments, colour by absolute position along the arc, overlapping 0.3 deg to avoid seams
    if (prog > .001f) {
        for (float a = kA0; a < head - 1e-3f; a += 2.f) { const float a2 = fminf(head, a + 2.f); sector(a, fminf(head, a2 + .3f), R - W * .5f, R + W * .5f, sunset((((a + a2) * .5f) - kA0) / kSweep), 1.f); }
        dot(kA0, R, W * .5f, sunset(0.f), 1.f);
        dot(head, R, W * .5f, sunset(prog), 1.f);
    }
    // ticks: 7, every 33 deg, inside the arc
    for (int i = 0; i < 7; ++i) {
        const float a = kA0 + 33.f * float(i), t = a * kPi / 180.f, cs = cosf(t), sn = sinf(t);
        float p0[2], p1[2]; XYu(cs * 88.f, sn * 88.f, p0); XYu(cs * 95.f, sn * 95.f, p1);
        const float nx = -sn * .7f * kC * g_s / g_asp, ny = cs * .7f * kC * g_s;
        float xy[8] = {p0[0] + nx, p0[1] + ny, p1[0] + nx, p1[1] + ny, p1[0] - nx, p1[1] - ny, p0[0] - nx, p0[1] - ny};
        drawPoly(xy, 4, col(0xF8F8F8, a <= head + .01f ? .55f : .30f));
    }
    // number (right-aligned, tabular), unit, gear
    char b[8]; dd_fmt(b, "%d", nr::displaySpeed(g_thumb ? 40.f : kmhNum, mph));
    const float em = strlen(b) >= 3 ? 66.f : 84.f;   // 3 digits stay clear of the arc start even in a wider fallback font
    const float xr = strlen(b) >= 3 ? 14.f : 17.f;   // number right edge; the slanted glyphs overhang to the right, so keep >= 6 units clear of the unit label (label starts at +29)
    if (!g_thumb) utext(b, xr + 1.5f, -3.5f, em, 0x000000, .5f, 2, g_fontCs);                    // contrast shadow (owner spec: black 50%)
    utext(b, xr, -5.f, em, 0xF8F8F8, 1.f, 2, g_fontCs);
    utext(mph ? "MPH" : "KM/H", 29.f, 15.f, 22.f, 0xF8F8F8, .72f, 0, g_fontCsM);
    if (N("showGear") > .5f && (g_thumb || g_cgearKnown)) {   // estimated gear, centred where the old 'D' sat (x 56.5), same y / em / font / colour; digit changes crossfade + slide 3 units (nr::GearAnim)
        if (g_thumb) { const char gb[2] = {'1', 0}; utext(gb, 56.5f, 43.5f, 28.f, 0xF8F8F8, .72f, 1, g_fontCsM); }
        else {
            const nr::GearAnim& ga = g_gearAnim;
            const char gc[2] = {ga.cur, 0}, gp[2] = {ga.prev, 0};
            if (nr::gearPrevAlpha(ga) > .004f) utext(gp, 56.5f, 43.5f + nr::gearPrevDy(ga), 28.f, 0xF8F8F8, .72f * nr::gearPrevAlpha(ga), 1, g_fontCsM);
            utext(gc, 56.5f, 43.5f + nr::gearCurDy(ga), 28.f, 0xF8F8F8, .72f * nr::gearCurAlpha(ga), 1, g_fontCsM);
        }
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
static int g_nSkins = 1;   // set from the skin table; the selector row shows only with 2+ skins
static bool skinFallbackCheck();
static bool skinIs(const char* id);   // selected skin has this id (defined with the skin table)
// Rows a skin cannot use are HIDDEN (not disabled): the selector with fewer than 2 skins; under Nightrun (fixed palette, no ring thickness / second line) the whole Cores tab, ringW and showMph. Dusk's saved values stay untouched in the ini.
static bool skinFixedPalette() { return skinIs("nightrun") || skinIs("coastline"); }
static bool rowHidden(const Item& it) {
    if (!strcmp(it.key, "skin")) return g_nSkins < 2;
    if (!strcmp(it.key, "showGear")) return !skinIs("coastline");                 // Nightrun always shows its (estimated) gear; Dusk has none
    if (skinIs("nightrun")) return it.tab == 2 || !strcmp(it.key, "showMph") || !strcmp(it.key, "ringW") || !strcmp(it.key, "smooth");   // smooth = Dusk needle only; Nightrun's needle is the RPM model
    if (skinIs("coastline")) return it.tab == 2 || !strcmp(it.key, "showMph") || !strcmp(it.key, "ringW");   // smoothing drives the arc
    return false;
}
static float capH() { return skinFixedPalette() ? 88.f : 34.f; }   // height of the "Cores do estilo" caption block on the Cores tab
static int rowsOfTab(int t, int* idx) {
    int n = 0;
    for (int i = 0; i < kN; ++i) {
        if (g_items[i].tab != t) continue;
        if (rowHidden(g_items[i])) continue;
        idx[n++] = i;
    }
    return n;
}
// ---- unified actions from keyboard + controller
enum { PAD_UP = 1, PAD_DOWN = 2, PAD_LEFT = 4, PAD_RIGHT = 8, PAD_START = 0x10, PAD_BACK = 0x20, PAD_LS = 0x40, PAD_RS = 0x80,
       PAD_LB = 0x100, PAD_RB = 0x200, PAD_A = 0x1000, PAD_B = 0x2000, PAD_X = 0x4000, PAD_Y = 0x8000 };
static const unsigned kPadAll = 0xF3FF | VH_PADMASK_LT | VH_PADMASK_RT | VH_PADMASK_LEFT_STICK | VH_PADMASK_RIGHT_STICK;
struct Act { bool up, down, left, right, enter, back, tabN, tabP, reset, resetAll, undo, any; int fast; int hold; float rsx, rsy; };
static VhPad g_pad; static bool g_havePad; static unsigned g_prevBtn; static bool g_usingPad;
static float g_speedKmh, g_openAge; static bool g_openByPad, g_padActive;   // pad is ignored while driving (unless opened by the pad combo) and 400 ms after opening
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
    a.enter = take(VK_RETURN) || take(VK_SPACE); a.back = take(VK_BACK); take(VK_ESCAPE);   // Esc is IGNORED in the panel (closing with it opened the game's pause menu): back = Backspace / pad B / the toggle key
    {   // tabs: Tab / Shift+Tab always; PgUp/PgDn too unless the open key is PgUp or PgDn (then both are swallowed here: PgDn does nothing, never leaks)
        const int ok = keyFromName(find("toggleKey")->text); const bool pg = ok == VK_PRIOR || ok == VK_NEXT;
        const bool pn = take(VK_NEXT), pp = take(VK_PRIOR);
        if (!pg) { a.tabN = pn; a.tabP = pp; }
        if (take(VK_TAB)) { if (shift) a.tabP = true; else a.tabN = true; }
    }
    a.reset = take(VK_DELETE); a.resetAll = take(VK_HOME);
    a.undo = keyIsDown(VK_CONTROL) && take('Z');
    a.any = a.up || a.down || a.left || a.right || a.enter || a.back || a.tabN || a.tabP || a.reset || a.undo || a.resetAll;
    if (shift) a.fast = 1;
    if (a.any) g_usingPad = false;
    g_padActive = g_havePad && g_openAge > .4f && (g_openByPad || g_speedKmh <= 5.f);
    if (!g_padActive && g_havePad) g_prevBtn = padButtons();
    if (g_padActive) {
        const unsigned b = padButtons(), pressed = b & ~g_prevBtn;
        const unsigned dir[4] = {PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT};
        bool* out[4] = {&a.up, &a.down, &a.left, &a.right};
        const float lx = float(g_pad.thumbLX) / 32767.f, ly = float(g_pad.thumbLY) / 32767.f;
        const bool stick = N("padStick") > .5f;
        const bool sd[4] = {stick && ly > .6f, stick && ly < -.6f, stick && lx < -.6f, stick && lx > .6f};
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
        {"enabled", "Mostrar velocímetro", "Show speedometer"}, {"unit", "Unidade", "Unit"}, {"showMph", "Linha secundária", "Second line"}, {"showGear", "Mostrar marcha", "Show gear"}, {"scale", "Escala", "Scale"}, {"opacity", "Opacidade", "Opacity"},
        {"smooth", "Suavização da agulha", "Needle smoothing"}, {"ringW", "Espessura do anel", "Ring thickness"}, {"anchor", "Âncora", "Anchor"}, {"panAnchor", "Âncora do painel", "Panel anchor"}, {"panX", "Deslocamento X", "Offset X"}, {"panY", "Deslocamento Y", "Offset Y"},
        {"offX", "Deslocamento X", "Offset X"}, {"offY", "Deslocamento Y", "Offset Y"}, {"ringLow", "Anel baixo", "Ring low"}, {"ringMid", "Anel meio", "Ring mid"},
        {"ringHigh", "Anel alto", "Ring high"}, {"ringBase", "Anel base", "Ring base"}, {"fillLow", "Início", "Start"}, {"fillHigh", "Fim", "End"},
        {"housing", "Corpo", "Housing"}, {"track", "Trilho", "Track"}, {"tick", "Marcas", "Ticks"}, {"labels", "Números da escala", "Scale numbers"},
        {"needle", "Agulha", "Needle"}, {"hub", "Hub", "Hub"}, {"speedText", "Velocidade", "Speed"}, {"mphText", "Linha secundária (texto)", "Second line text"},
        {"toggleKey", "Abrir painel", "Open panel"}, {"padOpen", "Combo no controle", "Controller combo"}, {"padFast", "Botão ×10", "×10 button"}, {"skin", "Estilo", "Style"}, {"panScale", "Tamanho do painel", "Panel size"},
        {"padStick", "Analógico esquerdo", "Left stick"}, {"padHints", "Mostrar dicas", "Show hints"}, {"lang", "Idioma", "Language"}, {"updCheck", "Verificar ao iniciar o jogo", "Check on game start"}, {"updNotify", "Avisar no jogo", "Notify in game"}, {"updChannel", "Canal", "Channel"}};
    for (auto& e : t) if (!strcmp(e.k, it.key)) return pt() ? e.p : e.e;
    return it.label;
}
namespace ui {  // tokens, reference pixels @1080p (scaled by S)
constexpr unsigned bg0 = 0x150f1e, s1 = 0x2a1240, s2 = 0x341a50, s3 = 0x1e0b33, s4 = 0x432165, bd1 = 0x4a2a74, bd2 = 0x6b4a99;
constexpr unsigned t1 = 0xffffff, t2 = 0xd9c6ee, t3 = 0xb79bd6, accent = 0xff3fa4, accent2 = 0xff8a1f, onacc = 0x2a1240, cream = 0xfff4e8, danger = 0xff5a6e, success = 0x3ddc97;
constexpr float panelW = 420, headerH = 56, tabTrackH = 48, tabH = 40, rowH = 44, rowGap = 8, pad = 16, hintH = 40, rad12 = 12, rad20 = 20;
constexpr float tTitle = 20, tTab = 14, tRow = 16, tVal = 16, tCap = 16;  // in-game minimum 16px @1080p
}
static float g_pxH = 1080.f, g_S = 1.f, g_pk = 1.f;
static float fy(float px) { return px * g_S / g_pxH; }
static float fx(float px) { return px * g_S / (g_pxH * g_asp); }
static uint32_t pc(unsigned rgb, float a, float k) { const float al = fminf(1.f, fmaxf(0.f, a * k)); return (rgb << 8) | uint32_t(al * 255.f + .5f); }

static int g_tab, g_row, g_colMode, g_dlg, g_dlgF, g_undoGroup;  // g_dlg: 0 none, 1 reset tab, 2 reset all
static float g_openT, g_toastT, g_dirtyT, g_dlgT; static char g_toast[96]; static char g_toastKind;
static int g_logoTex = -1, g_fontTitle = 0, g_fontBold = 0;
static void toast(const char* s, char kind) { dd_cpy(g_toast, s); g_toastKind = kind; g_toastT = 1.8f; }
struct Undo { int item; float num; unsigned rgb; char text[16]; int group; };
static Undo g_undo[48]; static int g_undoN; static int g_lastUndoItem = -1; static ULONGLONG g_lastUndoMs;
static void pushUndo(int itemIdx, int group, bool coalesce) {
    const ULONGLONG now = GetTickCount64();
    if (coalesce && itemIdx == g_lastUndoItem && now - g_lastUndoMs < 600) { g_lastUndoMs = now; return; }
    g_lastUndoItem = itemIdx; g_lastUndoMs = now;
    if (g_undoN == 48) { memmove(g_undo, g_undo + 1, sizeof(Undo) * 47); --g_undoN; }
    Undo& u = g_undo[g_undoN++]; const Item& it = g_items[itemIdx];
    u.item = itemIdx; u.num = it.num; u.rgb = it.rgb; dd_cpy(u.text, it.text); u.group = group;
}
static void doUndo() {
    if (!g_undoN) return;
    const int grp = g_undo[g_undoN - 1].group; int last = -1;
    while (g_undoN && g_undo[g_undoN - 1].group == grp) {
        const Undo& u = g_undo[--g_undoN]; Item& it = g_items[u.item];
        it.num = u.num; it.rgb = u.rgb; dd_cpy(it.text, u.text); saveItem(it); last = u.item;
    }
    g_lastUndoItem = -1; g_dirtyT = .4f;
    char b[96]; dd_fmt(b, TR("Desfeito: %s", "Undone: %s"), last >= 0 ? itemLabel(g_items[last]) : ""); toast(b, 'i');
}
static void resetItem(Item& it) {
    if (it.kind == K_ENUM) it.num = float(enumIndex(it, it.def));
    else if (it.kind == K_NUM || it.kind == K_BOOL) it.num = float(atof(it.def));
    else if (it.kind == K_COLOR) it.rgb = unsigned(strtoul(it.def + 1, nullptr, 16));
    else dd_cpy(it.text, it.def);
    saveItem(it);
}
static void resetScope(int tab /* -1 = all */) {
    ++g_undoGroup;
    for (int i = 0; i < kN; ++i) {
        Item& it = g_items[i];
        if ((tab >= 0 && (it.tab != tab || rowHidden(it))) || !strcmp(it.key, "lang") || !strcmp(it.key, "tipSeen")) continue;   // a tab reset never touches rows hidden by the current skin (Dusk colours stay intact under Nightrun)
        pushUndo(i, g_undoGroup, false); resetItem(it);
    }
    g_dirtyT = .4f; toast(g_usingPad ? TR("Voltou ao padrão · Y desfaz", "Back to defaults · Y undoes") : TR("Voltou ao padrão · Ctrl+Z desfaz", "Back to defaults · Ctrl+Z undoes"), 's');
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
        const float k = fast ? 5.f : 1.f;
        if (dir) {
            if (g_colMode == 3) { int cur = -1; for (int i = 0; i < 12; ++i) if (kPresets[i] == it.rgb) cur = i; it.rgb = kPresets[(cur < 0 ? (dir > 0 ? 0 : 11) : (cur + dir + 12) % 12)]; saveItem(it); g_dirtyT = .4f; return; }
            if (g_colMode == 0) h = fmodf(h + dir * 12.f * k + 360.f, 360.f);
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
static bool g_relClosed;   // user pressed 'Fechar' on the ready card
// Single source of truth: dd::status() (DD_VERSION in dd_update_config.h). Called once per frame.
static void syncUpd() {
    const dd::UStatus u = dd::status();
    static const int map[] = {U_IDLE, U_DISABLED, U_CHECKING, U_UPTODATE, U_AVAILABLE, U_DOWNLOADING, U_VERIFYING, U_READY, U_FAILED, U_ROLLED};
    g_upd.state = map[int(u.state)];
    static int prevSt = -1; if (g_upd.state != prevSt) { prevSt = g_upd.state; g_relClosed = false; }
    if (g_upd.state == U_READY && g_relClosed) g_upd.state = U_UPTODATE;
    g_upd.progress = float(u.progress) / 100.f;
    dd_fmt(g_upd.ver, "v%s", u.current.empty() ? DD_VERSION : u.current.c_str());
    dd_fmt(g_upd.newVer, "%s%s", u.latest.empty() || u.latest[0] == 'v' ? "" : "v", u.latest.c_str());
    dd_cpy(g_upd.reason, u.error.substr(0, 60).c_str());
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
    struct G { const char* k; const char* p; const char* e; } t[] = {{"skin", "ESTILO DO VELOCÍMETRO", "DIAL STYLE"}, {"anchor", "VELOCÍMETRO", "SPEEDOMETER"}, {"panAnchor", "PAINEL", "PANEL"}, {"ringLow", "ANEL", "RING"}, {"fillLow", "PREENCHIMENTO", "FILL"}, {"housing", "CORPO", "BODY"}, {"needle", "PONTEIRO", "NEEDLE"}, {"speedText", "TEXTO", "TEXT"},
        {"toggleKey", "TECLADO", "KEYBOARD"}, {"padOpen", "CONTROLE", "CONTROLLER"}};
    for (auto& e : t) if (!strcmp(e.k, key)) return pt() ? e.p : e.e;
    return nullptr;
}
static unsigned g_waitPad;   // pad buttons seen while the key capture waits: a NEW press cancels it
static void panelInput(float dt) {
    int idx[32]; const int ni = rowsOfTab(g_tab, idx), lead = leadRows(g_tab), n = lead + ni + (ni == 0 && lead == 0 ? 0 : 1);   // no rows at all (Cores under Nightrun): no dead reset action either
    if (take(VK_F5)) { loadAll(); skinFallbackCheck(); toast(TR("Configuração recarregada", "Config reloaded"), 's'); }
    if (g_waitKey == 2) {   // armed: wait until EVERY key is up (the Enter that started the capture must not be read as the new key), dropping stale presses
        bool held = false; for (int k = 8; k < 0xC0; ++k) if (k != VK_LBUTTON && k != VK_RBUTTON && k != VK_MBUTTON && keyIsDown(k)) { held = true; break; }
        for (auto& w : g_pressed) w.store(0);
        g_waitPad = g_havePad ? padButtons() : 0u;
        if (!held) g_waitKey = 1;
        return;
    }
    if (g_waitKey) {
        if (g_havePad) { const unsigned b = padButtons(); if (b & ~g_waitPad) { g_waitKey = 0; g_prevBtn = b; g_waitPad = b; return; } g_waitPad = b; }   // any new pad button cancels (pad-only players are never stuck)
        const int k = anyKey();
        if (k == VK_ESCAPE) return;   // Esc is ignored in the panel (it stays waiting; Backspace / Enter cancel)
        if (k) {
            if (k != VK_RETURN && k != VK_BACK) { char nm[16]; nameFromKey(k, nm, sizeof nm); if (nm[0]) { Item& it = *find("toggleKey"); dd_cpy(it.text, nm); saveItem(it); g_dirtyT = .4f; } }
            g_waitKey = 0;
        }
        return;
    }
    const Act a = gather(dt);   // after the key-capture block: gather() would swallow Enter/Esc/PgUp/PgDn/Tab/Del/Home before they could be captured
    if (g_dlg) {
        if (a.left || a.right) g_dlgF ^= 1;
        if (a.enter) { const int d = g_dlg, yes = g_dlgF; g_dlg = 0; if (yes) { if (d == 3) dd::installNow(); else if (d == 4) dd::reloadPlugins(); else resetScope(d == 2 ? -1 : g_tab); } }
        else if (a.back) g_dlg = 0;
        return;
    }
    if (a.undo) { doUndo(); return; }
    if (a.reset && n > 0) { g_dlg = 1; g_dlgF = 0; return; }
    if (a.resetAll) { g_dlg = 2; g_dlgF = 0; return; }
    if (a.back) { g_open = false; return; }
    if (a.down && n > 0) g_row = (g_row + 1) % n;
    if (a.up && n > 0) g_row = (g_row + n - 1) % n;
    if (a.tabN) { g_tab = (g_tab + 1) % kNumTabs; g_row = 0; g_scroll = 0; }
    if (a.tabP) { g_tab = (g_tab + kNumTabs - 1) % kNumTabs; g_row = 0; g_scroll = 0; }
    if (g_row >= n) g_row = 0;
    if (n == 0) return;
    if (g_row < lead) {  // updates action row: [Verificar agora] [Atualizar agora]
        if (a.left) g_actCol = 0;
        if (a.right) g_actCol = (g_upd.state == U_AVAILABLE || g_upd.state == U_READY || g_upd.state == U_ROLLED) ? 1 : 0;
        if (a.enter) {
            if (g_upd.state == U_DOWNLOADING) toast(TR("Download em andamento", "Download in progress"), 'i');
            else if (g_actCol == 1 && g_upd.state == U_AVAILABLE) { if (!g_upd.canInstall) toast(TR("Atualização sem chave de assinatura: instalação bloqueada", "Update has no signing key: install blocked"), 'e'); else { g_dlg = 3; g_dlgF = 0; } }
            else if (g_actCol == 1 && (g_upd.state == U_READY || g_upd.state == U_ROLLED)) { g_dlg = 4; g_dlgF = 0; }
            else if (g_upd.state == U_FAILED && g_upd.canCheck == false) toast(TR("Aguarde antes de tentar de novo", "Wait before trying again"), 'i');
            else if (g_actCol == 0 && (g_upd.state == U_READY || g_upd.state == U_ROLLED)) g_relClosed = true;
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
            g_colMode = (g_colMode + 1) % 4;   // Matiz / Saturação / Brilho / Predefinidas: same on keyboard and pad
        } else if (it.kind == K_KEY) g_waitKey = 2;
        else { adjust(ii, 1, 0, 1); updPushItem(it); }
    }
}

// ---- drawing the panel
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
// A real vector check mark (two round-capped strokes) centred at (cxp,cyp); design-pixel geometry, never a font glyph.
static void tickMark(float cxp, float cyp, unsigned rgb, float k) {
    const float p[3][2] = {{-4.6f, .4f}, {-1.4f, 3.8f}, {4.8f, -3.6f}};
    const float hw = 1.15f;                    // half stroke width in design px (2.3 px stroke)
    for (int s = 0; s < 2; ++s) {
        const float dx = p[s + 1][0] - p[s][0], dy = p[s + 1][1] - p[s][1], l = sqrtf(dx * dx + dy * dy), nx = -dy / l * hw, ny = dx / l * hw;
        const float q[4][2] = {{p[s][0] + nx, p[s][1] + ny}, {p[s + 1][0] + nx, p[s + 1][1] + ny}, {p[s + 1][0] - nx, p[s + 1][1] - ny}, {p[s][0] - nx, p[s][1] - ny}};
        float xy[8];
        for (int i = 0; i < 4; ++i) { xy[i * 2] = cxp + fx(q[i][0]); xy[i * 2 + 1] = cyp + fy(q[i][1]); }
        drawPoly(xy, 4, pc(rgb, 1.f, k * g_pk));
    }
    for (int j = 0; j < 3; ++j) {              // round joints and caps
        float xy[16];
        for (int i = 0; i < 8; ++i) { const float t = 2 * kPi * float(i) / 8.f; xy[i * 2] = cxp + fx(p[j][0] + cosf(t) * hw); xy[i * 2 + 1] = cyp + fy(p[j][1] + sinf(t) * hw); }
        drawPoly(xy, 8, pc(rgb, 1.f, k * g_pk));
    }
}static void txt(const char* s, float x, float ypx_center, float px, unsigned rgb, int align, float k, int font = 0) {
    drawTextFont(s, x, ypx_center - fy(px) * 0.62f, fy(px), pc(rgb, 1.f, k * g_pk), align, font);
}
static void valueText(const Item& it, char* v, size_t cap, bool focused) {
    if (it.kind == K_ENUM) enumShow(it, int(it.num), v, cap);
    else if (it.kind == K_BOOL) strncpy_s(v, cap, it.num > .5f ? TR("Ligado", "On") : TR("Desligado", "Off"), _TRUNCATE);
    else if (it.kind == K_NUM) {
        const char* u = !strcmp(it.key, "scale") || !strcmp(it.key, "opacity") || !strcmp(it.key, "panScale") ? "%" : (!strcmp(it.key, "ringW") || it.key[0] == 'o' || !strcmp(it.key, "panX") || !strcmp(it.key, "panY")) ? "px" : "";
        _snprintf_s(v, cap, _TRUNCATE, "%g%s", double(it.num), u);
    } else if (it.kind == K_KEY) strncpy_s(v, cap, g_waitKey && focused ? TR("Pressione uma tecla… (Backspace cancela)", "Press a key… (Backspace cancels)") : !_stricmp(it.text, "PAGEUP") ? "Page Up" : !_stricmp(it.text, "PAGEDOWN") ? "Page Down" : it.text, _TRUNCATE);
    else _snprintf_s(v, cap, _TRUNCATE, "#%06x", it.rgb);
}
static const char* anchorName(const char* a) {
    struct A { const char* k; const char* p; const char* e; } t[] = {{"auto", "Automático", "Automatic"}, {"top-left", "Superior esquerdo", "Top left"}, {"top-center", "Superior centro", "Top center"}, {"top-right", "Superior direito", "Top right"},
        {"middle-left", "Meio esquerdo", "Middle left"}, {"center", "Centro", "Center"}, {"middle-right", "Meio direito", "Middle right"}, {"bottom-left", "Inferior esquerdo", "Bottom left"},
        {"bottom-center", "Inferior centro", "Bottom center"}, {"bottom-right", "Inferior direito", "Bottom right"}};
    for (auto& e : t) if (!strcmp(e.k, a)) return pt() ? e.p : e.e;
    return a;
}
static const char* skinName(int i);
static const char* skinCaption(int i);
static int skinIndex();
static void drawSkinThumb(int i, float cx, float cy, float diamFrac);   // renders the skin's own draw function at 40 km/h, small
static void psNames(const char* in, char* out, size_t cap) {   // Xbox token -> PlayStation name, token by token ('+' and ' / ' separators kept)
    struct M { const char* x; const char* p; } t[] = {{"LB", "L1"}, {"RB", "R1"}, {"LT", "L2"}, {"RT", "R2"}, {"VIEW", "Create"}, {"Y", "Triângulo"}, {"LS", "L3"}, {"RS", "R3"}};
    out[0] = 0; char tok[16]; size_t k = 0;
    for (const char* c = in;; ++c) {
        if (*c && *c != '+' && *c != ' ' && *c != '/') { if (k < sizeof tok - 1) tok[k++] = *c; continue; }
        tok[k] = 0; k = 0; const char* o = tok;
        for (auto& m : t) if (!strcmp(tok, m.x)) { o = m.p; break; }
        strncat_s(out, cap, o, _TRUNCATE);
        if (!*c) break;
        const char sep[2] = {*c, 0}; strncat_s(out, cap, sep, _TRUNCATE);
    }
}
static void enumShow(const Item& it, int idx, char* out, size_t cap) {
    char raw[32]; enumName(it, idx, raw, sizeof raw);
    char psb[48];
    if ((!strcmp(it.key, "padOpen") || !strcmp(it.key, "padFast")) && getPadKind() == VH_PAD_PLAYSTATION) { psNames(raw, psb, sizeof psb); strncpy_s(out, cap, psb, _TRUNCATE); return; }
    const char* d = raw;
    if (!strcmp(it.key, "anchor") || !strcmp(it.key, "panAnchor")) d = anchorName(raw);
    else if (!strcmp(it.key, "unit") && !strcmp(raw, "kmh")) d = "km/h";
    else if (!strcmp(it.key, "updChannel")) d = !strcmp(raw, "stable") ? TR("Estável", "Stable") : "Beta";
    else if (!strcmp(it.key, "lang")) { raw[0] = char(toupper(static_cast<unsigned char>(raw[0]))); raw[1] = char(toupper(static_cast<unsigned char>(raw[1]))); d = raw; }
    else if (!strcmp(it.key, "skin")) d = skinName(idx);
    strncpy_s(out, cap, d, _TRUNCATE);
}
static void drawHint(float x, float y, float w, float k) {
    const bool ps = getPadKind() == VH_PAD_PLAYSTATION;
    const bool pad = g_usingPad;
    const char* mv = pad ? "D-pad" : "\xE2\x86\x91\xE2\x86\x93", *ch = pad ? "L/R" : "\xE2\x86\x90\xE2\x86\x92";
    const char* bk = pad ? (ps ? "O" : "B") : "Bksp", *tb = pad ? (ps ? "L1/R1" : "LB/RB") : "Tab";
    const char* cm = pad ? (ps ? "X" : "A") : "Enter";
    const char* fm; { char nm[8]; Item& f = *find("padFast"); enumName(f, int(f.num), nm, sizeof nm); fm = (pad ? (!_stricmp(nm, "RT") ? (ps ? "R2" : "RT") : !_stricmp(nm, "LT") ? (ps ? "L2" : "LT") : (ps ? "Triângulo" : "Y")) : "Shift"); }
    struct H { const char* g; const char* t; bool req; } items[6];
    int n = 0;
    if (g_dlg) { items[n++] = {ch, TR("Mover", "Move"), true}; items[n++] = {cm, TR("Confirmar", "Confirm"), true}; items[n++] = {bk, TR("Cancelar", "Cancel"), true}; }
    else {
        int idx[32]; const int ni = rowsOfTab(g_tab, idx), lead = leadRows(g_tab);
        const Item* cur = (g_row >= lead && g_row - lead < ni) ? &g_items[idx[g_row - lead]] : nullptr;
        const bool colr = cur && cur->kind == K_COLOR, fastable = cur && (cur->kind == K_NUM || colr);
        items[n++] = {mv, TR("Mover", "Move"), true};   // Mover is required (R17 regression: it was optional and got dropped)
        if (!(ni == 0 && lead == 0)) items[n++] = {ch, TR("Alterar", "Change"), true};   // 'Alterar' is never dropped, except on a tab with nothing to change (Cores under Nightrun)
        if (fastable) items[n++] = {fm, "\xC3\x97" "10", true};                // Shift x10 / pad fast button
        items[n++] = colr ? H{cm, TR("Modo", "Mode"), false} : H{tb, TR("Aba", "Tab"), !pad};   // keyboard: Tab is the ONLY tab key, so Aba is required there (pad keeps it optional: LB/RB is obvious)
        items[n++] = {bk, TR("Voltar", "Back"), true};                          // 'Esc Voltar' is never dropped
    }
    // fit on ONE line, never dropping Mover / Alterar / x10 / Esc Voltar: shrink font, gaps and glyph padding level by level; Aba/Modo (optional) goes first;
    // the last level also hides the *label* of Mover (its glyph stays).
    struct Lv { float f, gap, gpad, lgap; bool moverLabel; };
    constexpr int NL = 6;   // R25: two more compact steps (11px, 10.5px) so Mover/Alterar/x10/Aba/Voltar all keep their WORDS on slider and colour rows; hiding the Mover word is the very last resort
    const Lv lvs[NL] = {{14.f, 14.f, 14.f, 6.f, true}, {13.f, 10.f, 12.f, 5.f, true}, {12.f, 8.f, 10.f, 4.f, true}, {11.f, 6.f, 8.f, 3.f, true}, {10.5f, 5.f, 6.f, 3.f, true}, {10.5f, 5.f, 6.f, 3.f, false}};
    auto lab = [&](const H& h, int lv) { return (!lvs[lv].moverLabel && h.g == mv) ? "" : h.t; };
    auto need = [&](const H* it, int cnt, int lv) { float t = fx(12); for (int i = 0; i < cnt; ++i) { const char* l = lab(it[i], lv); t += getTextWidth(it[i].g, fy(lvs[lv].f)) + fx(lvs[lv].gpad) + (l[0] ? fx(lvs[lv].lgap) + getTextWidth(l, fy(lvs[lv].f)) : 0.f) + fx(lvs[lv].gap); } return t; };
    int cnt = n, lv = 0;
    const float room = w - fx(8);
    for (; lv < NL - 1; ++lv) if (need(items, cnt, lv) <= room) break;                 // 1st: shrink through the labelled levels with EVERY item
    if (lv >= NL - 1) {
        lv = NL - 2;                                                                    // 2nd: drop optional items (Modo / pad Aba), one by one
        for (int i = cnt - 1; i >= 0 && need(items, cnt, lv) > room; --i) if (!items[i].req) { for (int j = i; j < cnt - 1; ++j) items[j] = items[j + 1]; --cnt; }
        if (need(items, cnt, lv) > room) lv = NL - 1;                                   // 3rd: hide the Mover word (glyph stays)
        if (need(items, cnt, lv) > room) { static bool warned; if (!warned) { warned = true; logLine("DuskDial: hint bar too narrow for the required items"); } }
    }
    rrect(x, y, w, fy(ui::hintH), ui::s2, 1.f, ui::rad12);
    float cx0 = x + fx(10);
    for (int i = 0; i < cnt; ++i) {
        const Lv& L2 = lvs[lv]; const char* l = lab(items[i], lv);
        const float gw = getTextWidth(items[i].g, fy(L2.f)) + fx(L2.gpad), cy0 = y + fy(ui::hintH) * .5f;
        ring(cx0, cy0 - fy(11), gw, fy(22), ui::cream, 11, 1.5f, k);
        txt(items[i].g, cx0 + gw * .5f, cy0, L2.f, ui::cream, 1, k);
        if (l[0]) { txt(l, cx0 + gw + fx(L2.lgap), cy0, L2.f, ui::t2, 0, k); cx0 += gw + fx(L2.lgap) + getTextWidth(l, fy(L2.f)) + fx(L2.gap); }
        else cx0 += gw + fx(L2.gap);
    }
}
static float updCardH() {
    const bool nv = g_upd.state == U_AVAILABLE || g_upd.state == U_DOWNLOADING || g_upd.state == U_VERIFYING || g_upd.state == U_READY;
    return 184.f + (nv ? 40.f + 24.f * float(g_upd.noteN > 0 ? g_upd.noteN : 1) + 20.f : 0.f) + (g_upd.state == U_DOWNLOADING || g_upd.state == U_VERIFYING ? 20.f : 0.f);
}
static void updStatus(char* out, size_t cap, unsigned* rgb) {
    *rgb = ui::t2;
    switch (g_upd.state) {
    case U_CHECKING: strncpy_s(out, cap, TR("Verificando…", "Checking…"), _TRUNCATE); break;
    case U_UPTODATE: strncpy_s(out, cap, TR("Você está na versão mais recente", "You're up to date"), _TRUNCATE); *rgb = ui::success; break;
    case U_AVAILABLE: _snprintf_s(out, cap, _TRUNCATE, TR("Nova versão %s disponível", "New version %s available"), g_upd.newVer); *rgb = ui::accent2; break;
    case U_DOWNLOADING: _snprintf_s(out, cap, _TRUNCATE, TR("Baixando… %d%%", "Downloading… %d%%"), int(g_upd.progress * 100)); *rgb = ui::accent; break;
    case U_VERIFYING: strncpy_s(out, cap, TR("Verificando integridade…", "Verifying integrity…"), _TRUNCATE); *rgb = ui::accent; break;
    case U_READY: _snprintf_s(out, cap, _TRUNCATE, TR("%s instalada. Reinicie o jogo ou recarregue agora.", "%s installed. Restart the game or reload now."), g_upd.newVer[0] ? g_upd.newVer : "Update"); *rgb = ui::success; break;
    case U_FAILED: _snprintf_s(out, cap, _TRUNCATE, TR("Falha: %s. Nada foi alterado.", "Failed: %s. Nothing was changed."), g_upd.reason); *rgb = ui::danger; break;
    case U_ROLLED: _snprintf_s(out, cap, _TRUNCATE, TR("Revertido para %s", "Rolled back to %s"), g_upd.ver); *rgb = ui::accent2; break;
    case U_DISABLED: strncpy_s(out, cap, TR("Verificação automática desligada", "Automatic check is off"), _TRUNCATE); *rgb = ui::t3; break;
    default: strncpy_s(out, cap, g_upd.last[0] ? TR("Não verificado nesta sessão", "Not checked this session") : TR("Ainda não verificado", "Not checked yet"), _TRUNCATE); break;
    }
}
// Row geometry for one tab (reference px). Group label box = 28 + 8 gap, laid out BEFORE the row; the same helper gives the fixed panel height.
struct Geo { float rowY[40], rowHt[40], hdrY[40]; const char* hdr[40]; float total; int n, lead, ni, idx[32]; };
constexpr float kChipExtra = 96.f, kPickerH = 130.f, kAboutH = 142.f, kGroupH = 36.f, kPadTestH = 84.f;
static void tabGeo(int tab, int focusRow, Geo& g) {
    g.ni = rowsOfTab(tab, g.idx); g.lead = leadRows(tab); g.n = g.lead + g.ni + (g.ni == 0 && g.lead == 0 ? 0 : 1);
    float yy0 = 6.f + (tab == 2 ? capH() : 0.f);   // top padding so the focus ring of the first row is never clipped
    for (int i = 0; i < g.n; ++i) {
        const Item* it = (i >= g.lead && i < g.lead + g.ni) ? &g_items[g.idx[i - g.lead]] : nullptr;
        g.hdr[i] = it ? groupOf(it->key) : nullptr;
        if (g.hdr[i]) { g.hdrY[i] = yy0; yy0 += kGroupH; }
        if (i == g.n - 1 && tab == 4) yy0 += kAboutH;
        if (i == g.n - 1 && tab == 3) yy0 += kPadTestH;
        g.rowY[i] = yy0;
        float h;
        if (i < g.lead) h = updCardH();
        else if (i == g.n - 1) h = ui::rowH;
        else { h = !strcmp(it->key, "skin") ? 88.f : ui::rowH; if (it->kind == K_COLOR && i == focusRow) h += kChipExtra; if (!strcmp(it->key, "anchor")) h += kPickerH; }
        g.rowHt[i] = h;
        yy0 += h + ui::rowGap;
    }
    g.total = yy0;
}
static char g_lastBtn[16]; static unsigned g_testPrev;
static void padTestUpdate() {   // not gated by the driving/open-age rules: it only reads
    const unsigned b = padButtons(), pr = b & ~g_testPrev; g_testPrev = b;
    const bool ps = getPadKind() == VH_PAD_PLAYSTATION;
    struct N2 { unsigned m; const char* x; const char* p; } t[] = {{PAD_A, "A", "X"}, {PAD_B, "B", "O"}, {PAD_X, "X", "Quadrado"}, {PAD_Y, "Y", "Triângulo"}, {PAD_LB, "LB", "L1"}, {PAD_RB, "RB", "R1"},
        {PAD_BACK, "View", "Share"}, {PAD_START, "Menu", "Options"}, {PAD_LS, "LS", "L3"}, {PAD_RS, "RS", "R3"}, {PAD_UP, "D-pad ↑", "D-pad ↑"}, {PAD_DOWN, "D-pad ↓", "D-pad ↓"},
        {PAD_LEFT, "D-pad ←", "D-pad ←"}, {PAD_RIGHT, "D-pad →", "D-pad →"}, {VH_PADMASK_LT, "LT", "L2"}, {VH_PADMASK_RT, "RT", "R2"}};
    for (auto& e : t) if (pr & e.m) dd_cpy(g_lastBtn, ps ? e.p : e.x);
}
static void dashedRect(float x, float y, float w, float h, unsigned rgb) {   // 2px dashed outline; dashes start AND end exactly at the corners (symmetric)
    const float t = 2.f, gp = 3.f; const uint32_t c = pc(rgb, 1, g_pk);
    const float wp = w / fx(1), hp = h / fy(1);
    int nx = int((wp + gp) / (4.f + gp) + .5f); if (nx < 2) nx = 2;
    int ny = int((hp + gp) / (4.f + gp) + .5f); if (ny < 2) ny = 2;
    const float dx = (wp - float(nx - 1) * gp) / float(nx), dy = (hp - float(ny - 1) * gp) / float(ny);
    for (int i = 0; i < nx; ++i) { const float u = float(i) * (dx + gp); drawRect(x + fx(u), y, fx(dx), fy(t), c); drawRect(x + fx(u), y + h - fy(t), fx(dx), fy(t), c); }
    drawRect(x, y, fx(t), fy(t), c); drawRect(x + w - fx(t), y, fx(t), fy(t), c); drawRect(x, y + h - fy(t), fx(t), fy(t), c); drawRect(x + w - fx(t), y + h - fy(t), fx(t), fy(t), c);   // corner pixels always filled
    for (int j = 0; j < ny; ++j) { const float v = float(j) * (dy + gp); drawRect(x, y + fy(v), fx(t), fy(dy), c); drawRect(x + w - fx(t), y + fy(v), fx(t), fy(dy), c); }
}
static bool g_covers;   // panel rectangle intersects the dial rectangle
static void drawPanel(float dt) {
    struct SGuard { float s0; SGuard() : s0(g_S) { g_S = s0 * fminf(1.5f, fmaxf(.8f, N("panScale") / 100.f)); } ~SGuard() { g_S = s0; } } sguard;
    g_openT = fminf(1.f, g_openT + dt / .16f);
    if (g_havePad) padTestUpdate();
    const float k = g_openT; g_pk = k;
    if (g_dirtyT > 0) g_dirtyT -= dt;
    if (g_toastT > 0) g_toastT -= dt;
    const float PW = fx(ui::panelW);
    Geo G; tabGeo(g_tab, g_row, G);
    const int lead = G.lead, n = G.n; const int* idx = G.idx;
    const float* rowY = G.rowY; const float* rowHt = G.rowHt; const float* hdrY = G.hdrY; const char* const* hdr = G.hdr;
    // panel height = content of the CURRENT tab (min 520, max 88% H, then the body scrolls). Header + tab bar stay put; only the body grows downward.
    float tall = 0;
    for (int t = 0; t < kNumTabs; ++t) { Geo T; tabGeo(t, -1, T); tall = fmaxf(tall, T.total + (t == 2 ? kChipExtra : 0.f)); }
    const float fixedPx = ui::headerH + 12 + ui::tabTrackH + 8 + ui::hintH + 16 + 8;   // body ends 8px above the hint bar (no dark seam band)
    const float maxPx = 0.88f * (g_pxH / g_S);
    const float contentPx = G.total;
    Geo G0; tabGeo(g_tab, -1, G0);   // focus-independent: the panel does not resize when focus enters a colour row
    (void)G0; (void)tall;
    // DECISION R19-H: ONE height for every tab, H = clamp(800*S, 520*S, 88% of the screen). Header + tabs on top, hint bar + F5 pinned to the bottom, the body scrolls only if its content is taller.
    const float wantPx = fminf(maxPx, fmaxf(520.f, 800.f));
    const float boxPx = wantPx;
    const float Hwant = fy(wantPx), Hbox = fy(boxPx), W = PW;
    const float mgx = fx(24), mgy = fy(24);
    float y0 = (1.f - Hbox) / 2.f;
    // side: use the dial rectangle; prefer left, flip to right when it overlaps, dim when both overlap
    const float dialW = fx(L.dialDiameterOfHeight * N("scale") / 100.f * g_pxH / g_S), dialH = fy(L.dialDiameterOfHeight * N("scale") / 100.f * g_pxH / g_S);
    const float dl = g_cx - dialW / 2, dr = g_cx + dialW / 2, dtp = g_cy - dialH / 2, db = g_cy + dialH / 2;
    const float xl = fx(32), xr = 1.f - PW - fx(32);
    auto overlaps = [&](float px) { return !(px + PW < dl || px > dr || y0 + Hwant < dtp || y0 > db); };
    float x0 = xl; float dim = 1.f;
    {
        Item* pa = find("panAnchor");
        if (int(pa->num) == 0) { if (overlaps(xl)) { if (!overlaps(xr)) x0 = xr; else dim = .85f; } }   // auto: side opposite the dial
        else {
            char an[24]; enumName(*pa, int(pa->num), an, sizeof an);
            const float ox = fx(N("panX")), oy = fy(N("panY"));
            const bool Lh = strstr(an, "left") != nullptr, Rh = strstr(an, "right") != nullptr, Tv = !strncmp(an, "top", 3), Bv = !strncmp(an, "bottom", 6);
            x0 = Lh ? ox : Rh ? 1.f - PW - ox : (1.f - PW) / 2.f;
            y0 = Tv ? oy : Bv ? 1.f - Hwant - oy : (1.f - Hwant) / 2.f;   // explicit anchors dock to the current tab height so top/middle/bottom differ
        }
        x0 = fmaxf(mgx, fminf(1.f - PW - mgx, x0));                       // 24px screen margin on every edge
        y0 = fmaxf(mgy, y0);
        {   // the VODKA FPS box is NOT scaled with the panel: use raw screen px (box 32..452 x 0..220) + 12px margin
            const float kx = 452.f / (g_pxH * g_asp), ky = 232.f / g_pxH;
            if (x0 < kx && y0 < ky) y0 = ky;
        }   // keep-out: only when the panel actually overlaps the VODKA FPS box (top-left 420x220)
    }
    const float Hh = fminf(Hwant, 1.f - y0 - mgy);
    g_covers = !(x0 + PW < dl || x0 > dr || y0 + Hh < dtp || y0 > db);
    const float totalPx = Hh * g_pxH / g_S, bodyPx = fmaxf(120.f, totalPx - fixedPx - (g_toastT > 0 ? 52.f : 0.f));   // a toast reserves its own strip under the body
    // keep focused row in view
    if (g_row < n) {
        const float top = rowY[g_row] - (hdr[g_row] ? kGroupH : 0.f), bot = rowY[g_row] + rowHt[g_row];
        if (top - g_scroll < 6.f) g_scroll = top - 6.f;
        if (bot - g_scroll > bodyPx - 6.f) g_scroll = bot - bodyPx + 6.f;
    }
    if (g_scroll > contentPx - bodyPx) g_scroll = fmaxf(0.f, contentPx - bodyPx);
    if (g_scroll < 0 || contentPx <= bodyPx) g_scroll = 0;
    const float slide = (1.f - k) * fx(16); x0 += (x0 < .5f ? slide : -slide);
    g_pk = k * dim;
    rrect(x0, y0, W, Hh, ui::s1, .98f, ui::rad20);
    ring(x0, y0, W, Hh, ui::bd1, ui::rad20, 1.f, 1.f);
    ring(x0 - fx(1), y0 - fy(1), W + fx(2), Hh + fy(2), ui::bd1, ui::rad20 + 1, 1.f, .35f);   // 1px alpha feather: softens the corner arc
    // header v2 (ui-standards sec.11): flat 56px plum gradient, 3px violet->pink top edge, lockup directly on the surface, chips right
    clipBegin(x0, y0, W, fy(ui::headerH));   // both shapes are taller than the clip, so only the top (with the 20px corner arc) shows
    drawGradient(x0, y0, W, fy(ui::headerH + 40), pc(0xa23fe0, 1, g_pk), pc(0xff3fa4, 1, g_pk), 1, fy(ui::rad20), 0.f);          // accent = the rounded outline top
    drawGradient(x0, y0 + fy(3), W, fy(ui::headerH + 40), pc(0x341654, 1, g_pk), pc(0x2a1240, 1, g_pk), 0, fy(ui::rad20 - 2), 0.f);   // plum body, concentric inner arc
    clipEnd();
    drawRect(x0 + fx(16), y0 + fy(ui::headerH - 1), W - fx(32), fy(1), pc(ui::bd1, 1, g_pk));   // hairline inset to the row x
    if (g_logoTex >= 0) drawImage(g_logoTex, x0 + fx(20), y0 + fy(14), fx(124), fy(32), g_pk);   // 2x texture drawn at an exact 124x32 / integer offset
    {
        const float cyp = y0 + fy(3 + (ui::headerH - 3) / 2);
        const bool dirty = g_dirtyT > 0; const char* sv = dirty ? TR("Não salvo", "Unsaved") : TR("Salvo", "Saved");
        const float cw = getTextWidth(sv, fy(12.f)) + fx(34), cxp = x0 + W - cw - fx(20);
        ring(cxp, cyp - fy(12), cw, fy(24), ui::bd1, 12, 1.f, 1.f);
        circle(cxp + fx(12), cyp, 3, pc(dirty ? 0xff8a1f : ui::success, 1, g_pk));
        txt(sv, cxp + fx(22), cyp, 12.f, ui::t2, 0, 1.f);
        if (g_upd.state == U_AVAILABLE) {
            char vb[32]; dd_fmt(vb, "%s \xE2\x86\x91", g_upd.newVer[0] ? g_upd.newVer : "v?");
            const float cw2 = getTextWidth(vb, fy(12.f)) + fx(34), cx2 = cxp - fx(8) - cw2;
            rrect(cx2, cyp - fy(12), cw2, fy(24), 0x432165, 1.f, 12); ring(cx2, cyp - fy(12), cw2, fy(24), ui::bd2, 12, 1.f, 1.f);
            circle(cx2 + fx(12), cyp, 3, pc(0xff8a1f, 1, g_pk)); txt(vb, cx2 + fx(22), cyp, 12.f, 0xfff4e8, 0, 1.f);
        }
    }
    const char* tabs[kNumTabs] = {TR("Geral", "General"), TR("Posição", "Position"), TR("Cores", "Colors"), TR("Controles", "Controls"), TR("Sistema", "System")};
    float yy = y0 + fy(ui::headerH + 12);
    const float tx = x0 + fx(16), tw = W - fx(32);
    rrect(tx, yy, tw, fy(ui::tabTrackH), ui::s3, 1.f, 999);
    const float cw = (tw - fx(8)) / float(kNumTabs);
    for (int t = 0; t < kNumTabs; ++t) {
        const float cxp = tx + fx(4) + cw * float(t);
        if (t == g_tab) rrect(cxp, yy + fy(4), cw, fy(ui::tabH), ui::cream, 1.f, 999);
        txt(tabs[t], cxp + cw * .5f, yy + fy(ui::tabTrackH * .5f), 12.5f, t == g_tab ? ui::onacc : ui::t2, 1, 1.f);
        const bool dot = t == 4 && (g_upd.state == U_AVAILABLE || g_upd.state == U_READY);
        if (dot) circle(cxp + cw * .5f + getTextWidth(tabs[t], fy(12.5f)) * .5f + fx(10), yy + fy(ui::tabTrackH * .5f), 3, pc(ui::accent2, 1, g_pk));
    }
    yy += fy(ui::tabTrackH + 8);
    const float bodyTop = yy, bodyH = fy(bodyPx);
    clipBegin(x0, bodyTop, W, bodyH);
    if (g_tab == 2) {   // which skin's colours this tab edits (ui-standards sec.12)
        char cb[64]; dd_fmt(cb, "%s%s", TR("Cores do estilo: ", "Colors for: "), skinName(skinIndex()));
        txt(cb, x0 + fx(20), bodyTop + fy(6 - g_scroll + 16), ui::tRow, ui::t1, 0, 1.f, g_fontTitle);
        if (skinFixedPalette()) {
            txt(TR("Paleta fixa neste estilo.", "Fixed palette in this style."), x0 + fx(20), bodyTop + fy(6 - g_scroll + 44), 14.f, ui::t2, 0, 1.f);
            if (skinIs("nightrun")) txt(TR("RPM e marcha são estimados pela velocidade.", "RPM and gear are estimated from speed."), x0 + fx(20), bodyTop + fy(6 - g_scroll + 66), 14.f, ui::t3, 0, 1.f);
            else txt(TR("Marcha estimada pela velocidade.", "Gear estimated from speed."), x0 + fx(20), bodyTop + fy(6 - g_scroll + 66), 14.f, ui::t3, 0, 1.f);
        }
    }
    for (int i = 0; i < n; ++i) {
        const bool cur = i == g_row, isAct = i == n - 1, isLead = i < lead;
        const Item* it = (!isAct && !isLead) ? &g_items[idx[i - lead]] : nullptr;
        const float rh = rowHt[i];
        const float rx = x0 + fx(16), rw = W - fx(32), rY = bodyTop + fy(rowY[i] - g_scroll), hh = fy(ui::rowH);
        if (hdr[i]) {
            txt(hdr[i], rx + fx(4), bodyTop + fy(hdrY[i] - g_scroll + 14), 14.f, ui::t3, 0, 1.f);
            if (it && !strcmp(it->key, "padOpen")) {
                const char* ps = g_havePad ? (getPadKind() == VH_PAD_PLAYSTATION ? TR("Controle: PlayStation", "Controller: PlayStation") : TR("Controle: Xbox", "Controller: Xbox")) : TR("Controle: não detectado", "Controller: not detected");
                txt(ps, rx + rw - fx(4), bodyTop + fy(hdrY[i] - g_scroll + 14), 14.f, ui::t3, 2, 1.f);
                circle(rx + rw - fx(4) - getTextWidth(ps, fy(14.f)) - fx(10), bodyTop + fy(hdrY[i] - g_scroll + 14), 3, pc(g_havePad ? ui::t2 : ui::bd2, 1, g_pk));
            }
            if (it && !strcmp(it->key, "panAnchor") && g_covers) {
                const char* wtxt = TR("Cobre o velocímetro", "Covers the speedometer");
                const float ww = getTextWidth(wtxt, fy(12.f)) + fx(26), wx = rx + rw - ww, wy = bodyTop + fy(hdrY[i] - g_scroll + 14);
                rrect(wx, wy - fy(11), ww, fy(22), ui::accent2, .22f, 11); ring(wx, wy - fy(11), ww, fy(22), ui::accent2, 11, 1.f, 1.f);
                circle(wx + fx(11), wy, 3, pc(ui::accent2, 1, g_pk)); txt(wtxt, wx + fx(19), wy, 12.f, ui::t1, 0, 1.f);
            }
        }
        if (isLead) {   // updates: version card + status + new-version card + progress + action buttons
            rrect(rx, rY, rw, fy(rh), ui::s2, 1.f, ui::rad12); ring(rx, rY, rw, fy(rh), ui::bd1, ui::rad12, 1.f, 1.f);
            float ly = 18.f;
            txt(TR("Versão instalada", "Installed version"), rx + fx(16), rY + fy(ly), 16.f, ui::t3, 0, 1.f);
            txt(g_upd.ver, rx + fx(16), rY + fy(ly + 28), 22.f, ui::t1, 0, 1.f, g_fontTitle); ly += 62;
            char sb[96]; unsigned sc; updStatus(sb, sizeof sb, &sc);
            circle(rx + fx(26), rY + fy(ly), 10, pc(sc, 1, g_pk));
            if (g_upd.state == U_UPTODATE || g_upd.state == U_READY) tickMark(rx + fx(26), rY + fy(ly), ui::onacc, 1.f);   // status glyph: drawn check, not a letter
            else txt(g_upd.state == U_FAILED ? "!" : g_upd.state == U_AVAILABLE ? "^" : g_upd.state == U_CHECKING ? "." : "·", rx + fx(26), rY + fy(ly), 16.f, ui::onacc, 1, 1.f);
            txt(sb, rx + fx(44), rY + fy(ly), 16.f, (g_upd.state == U_UPTODATE || g_upd.state == U_READY) ? ui::t2 : sc == ui::t2 ? ui::t1 : sc, 0, 1.f); ly += 26;   // success status text stays lilac; only the check glyph is green (brand rule D6)
            const bool nv = g_upd.state == U_AVAILABLE || g_upd.state == U_DOWNLOADING || g_upd.state == U_VERIFYING || g_upd.state == U_READY;
            if (nv) {
                const float nh = 40.f + 24.f * float(g_upd.noteN > 0 ? g_upd.noteN : 1) + 20.f;
                rrect(rx + fx(12), rY + fy(ly), rw - fx(24), fy(nh), ui::s3, 1.f, 12);
                char t[64]; dd_fmt(t, "%s \xE2\x86\x92 %s", g_upd.ver, g_upd.newVer[0] ? g_upd.newVer : "v?");
                txt(t, rx + fx(24), rY + fy(ly + 18), 16.f, ui::t1, 0, 1.f, g_fontTitle);
                char m[64]; dd_fmt(m, "%s  %s", g_upd.date, g_upd.size); txt(m, rx + fx(24), rY + fy(ly + 40), 14.f, ui::t3, 0, 1.f);
                for (int q = 0; q < (g_upd.noteN > 0 ? g_upd.noteN : 0); ++q) { char nb[80]; dd_fmt(nb, "\xE2\x80\xA2 %s", g_upd.notes[q]); txt(nb, rx + fx(24), rY + fy(ly + 64 + 24 * float(q)), 14.f, ui::t2, 0, 1.f); }
                ly += nh + 8;
            }
            if (g_upd.state == U_DOWNLOADING || g_upd.state == U_VERIFYING) {
                rrect(rx + fx(16), rY + fy(ly), rw - fx(32), fy(8), ui::s3, 1.f, 999);
                if (g_upd.state == U_DOWNLOADING) rrect(rx + fx(16), rY + fy(ly), (rw - fx(32)) * g_upd.progress, fy(8), ui::accent, 1.f, 999);
                else { const float ph = fmodf(float(GetTickCount64() % 1200) / 1200.f, 1.f), bw = (rw - fx(32)) * .35f; rrect(rx + fx(16) + ((rw - fx(32)) - bw) * ph, rY + fy(ly), bw, fy(8), ui::accent, 1.f, 999); }
                ly += 20;
            }
            const bool rel = g_upd.state == U_READY || g_upd.state == U_ROLLED;
            const char* b0 = g_upd.state == U_DOWNLOADING ? TR("Cancelar", "Cancel") : rel ? TR("Fechar", "Close") : TR("Verificar agora", "Check now"), *b1 = rel ? TR("Recarregar agora", "Reload now") : TR("Atualizar agora", "Update now");
            const float by = rY + fy(ly), bw0 = getTextWidth(b0, fy(14.f)) + fx(40), bw1 = getTextWidth(b1, fy(14.f)) + fx(40);
            const bool avail = g_upd.state == U_AVAILABLE || g_upd.state == U_FAILED || rel;
            rrect(rx + fx(16), by, bw0, fy(40), avail ? ui::s3 : ui::cream, 1.f, 999);
            if (avail) ring(rx + fx(16), by, bw0, fy(40), ui::bd2, 999, 1.f, 1.f);
            txt(b0, rx + fx(16) + bw0 * .5f, by + fy(20), 14.f, avail ? ui::t1 : ui::onacc, 1, 1.f);
            if (g_upd.state == U_AVAILABLE || rel) { rrect(rx + fx(24) + bw0, by, bw1, fy(40), ui::cream, 1.f, 999); txt(b1, rx + fx(24) + bw0 + bw1 * .5f, by + fy(20), 14.f, ui::onacc, 1, 1.f); }
            if (g_upd.last[0]) { char lc[64]; dd_fmt(lc, "%s%s", TR("Última verificação: ", "Last check: "), g_upd.last); txt(lc, rx + fx(16), rY + fy(rh - 18), 14.f, ui::t3, 0, 1.f); }
            if (cur) { const float fxp = g_actCol == 0 ? rx + fx(16) : rx + fx(24) + bw0, fw = g_actCol == 0 ? bw0 : bw1;
                ring(fxp - fx(2), by - fy(2), fw + fx(4), fy(44), 0xffffff, 22, 2.f, 1.f); ring(fxp - fx(4), by - fy(4), fw + fx(8), fy(48), ui::accent, 24, 2.f, 1.f); }
        } else if (isAct) {
            const bool all = g_tab == 4;
            const float ah = fy(rh);
            if (g_tab == 3) {   // controller test: echoes the last pressed button
                const float ay = rY - fy(kPadTestH);
                txt(TR("TESTAR BOTÕES", "BUTTON TEST"), rx + fx(4), ay + fy(14), 14.f, ui::t3, 0, 1.f);
                rrect(rx, ay + fy(28), rw, fy(44), ui::s2, 1.f, ui::rad12); ring(rx, ay + fy(28), rw, fy(44), ui::bd1, ui::rad12, 1.f, 1.f);
                char tb[64]; if (!g_havePad) dd_cpy(tb, TR("Controle não detectado", "Controller not detected")); else if (!g_lastBtn[0]) dd_cpy(tb, TR("Pressione um botão do controle", "Press a controller button")); else dd_fmt(tb, "%s %s", TR("Último botão:", "Last button:"), g_lastBtn);
                txt(tb, rx + fx(12), ay + fy(50), ui::tRow, g_havePad && g_lastBtn[0] ? ui::t1 : ui::t3, 0, 1.f);
            }
            if (all) {   // SOBRE block (version / config file / credits), same copy as the preview
                const float ay = rY - fy(kAboutH);
                txt(TR("SOBRE", "ABOUT"), rx + fx(4), ay + fy(14), 14.f, ui::t3, 0, 1.f);
                char l[96];
                txt(TR("DuskDial — velocímetro para GTA VI via ViceHook.", "DuskDial — GTA VI speedometer via ViceHook."), rx + fx(4), ay + fy(48), 14.f, ui::t2, 0, 1.f);
                dd_fmt(l, "%s: %s", TR("Versão", "Version"), g_upd.ver); txt(l, rx + fx(4), ay + fy(72), 14.f, ui::t2, 0, 1.f);
                txt(TR("Arquivo de config: DuskDial.ini", "Config file: DuskDial.ini"), rx + fx(4), ay + fy(96), 14.f, ui::t2, 0, 1.f);
                txt(TR("Mudanças valem na hora e são salvas no DuskDial.ini.", "Changes apply instantly and are saved to DuskDial.ini."), rx + fx(4), ay + fy(120), 14.f, ui::t2, 0, 1.f);
            }
            rrect(rx, rY, rw, ah, ui::s2, cur ? .6f : 0.f, 999);
            ring(rx, rY, rw, ah, ui::bd2, 999, 1.f, 1.f);
            txt(all ? TR("Resetar tudo", "Reset all") : TR("Restaurar padrões da aba", "Restore tab defaults"), rx + rw * .5f, rY + ah * .5f, all ? ui::tRow : 15.f, all ? ui::danger : ui::t2, 1, 1.f);
        } else {
            rrect(rx, rY, rw, fy(rh), cur ? ui::s4 : ui::s2, 1.f, ui::rad12);
            ring(rx, rY, rw, fy(rh), ui::bd1, ui::rad12, 1.f, 1.f);
            txt(itemLabel(*it), rx + fx(12), rY + hh * .5f, ui::tRow, ui::t1, 0, 1.f);
            char v[48]; valueText(*it, v, sizeof v, cur);
            const float vx = rx + rw - fx(12), cyp = rY + hh * .5f;
            if (!strcmp(it->key, "skin")) {   // skin carousel (ui-standards sec.12): chevrons, live thumbnail, name + caption, dots
                const float tcx = rx + rw * .5f - fx(80), tcy = rY + fy(40);
                txt("\xE2\x80\xB9", rx + fx(22), tcy, 24.f, ui::t2, 1, 1.f);
                txt("\xE2\x80\xBA", rx + rw - fx(22), tcy, 24.f, ui::t2, 1, 1.f);
                rrect(tcx - fx(48), tcy - fy(28), fx(96), fy(56), ui::bg0, 1.f, 8);
                if (tcy + fy(28) > bodyTop && tcy - fy(28) < bodyTop + bodyH) drawSkinThumb(int(it->num), tcx, tcy, fy(46.f));   // skipped when the row is scrolled out of the body; 46 px leaves room for the 2 px border
                ring(tcx - fx(48), tcy - fy(28), fx(96), fy(56), ui::accent, 8, 2.f, 1.f);
                { const float kx = tcx + fx(48) - fx(11), ky = tcy - fy(28) + fy(11); circle(kx, ky, 7, pc(ui::success, 1, g_pk)); tickMark(kx, ky, ui::onacc, 1.f); }   // current-skin check (ui-standards sec.12): 14 px badge, vector tick
                txt(skinName(int(it->num)), tcx + fx(60), tcy - fy(12), 16.f, ui::t1, 0, 1.f, g_fontTitle);
                txt(skinCaption(int(it->num)), tcx + fx(60), tcy + fy(10), 12.f, ui::t3, 0, 1.f);
                for (int d = 0; d < g_nSkins; ++d) circle(rx + rw * .5f + fx(12.f * (float(d) - float(g_nSkins - 1) / 2.f)), rY + fy(80), 3, pc(d == int(it->num) ? ui::accent : ui::bd2, 1, g_pk));
            } else if (it->kind == K_NUM) {
                const float frac = (it->num - it->mn) / (it->mx - it->mn), trw = fx(110), trx = vx - fx(60 + 12) - trw;
                const float thx = trx + fx(11) + (trw - fx(22)) * frac;   // thumb center inset 11px so it never overhangs the track
                const float scy = cyp + fy(.5f);   // optical center of the row
                rrect(trx, scy - fy(3), trw, fy(6), ui::s3, 1.f, 999);
                rrect(trx, scy - fy(3), thx - trx, fy(6), ui::accent, 1.f, 999);
                circle(thx, scy, 9, pc(ui::cream, 1, g_pk));
                circle(thx, scy, 5, pc(ui::accent, 1, g_pk));
                txt(v, vx, cyp, ui::tVal, ui::t1, 2, 1.f);
            } else if (it->kind == K_BOOL) {
                const bool on = it->num > .5f; const float tw2 = fx(48), tx2 = vx - tw2;
                rrect(tx2, cyp - fy(14), tw2, fy(28), on ? ui::accent : ui::s3, 1.f, 999);
                if (!on) ring(tx2, cyp - fy(14), tw2, fy(28), ui::bd2, 999, 1.f, 1.f);
                circle(on ? tx2 + tw2 - fx(14) : tx2 + fx(14), cyp, 10, pc(on ? 0xffffff : ui::t3, 1, g_pk));
                txt(v, tx2 - fx(10), cyp, ui::tCap, ui::t2, 2, 1.f);
            } else if (it->kind == K_ENUM && it->mx <= 2.f) {
                const int cnt = int(it->mx) + 1; float widths[3]; float tot = fx(8);
                for (int o = 0; o < cnt; ++o) { char nm[24]; enumShow(*it, o, nm, sizeof nm); widths[o] = fmaxf(fx(56), getTextWidth(nm, fy(ui::tVal)) + fx(24)); tot += widths[o]; }
                const float xx = vx - tot; rrect(xx, cyp - fy(20), tot, fy(40), ui::s3, 1.f, 999);
                float sx = xx + fx(4);
                for (int o = 0; o < cnt; ++o) {
                    char nm[24]; enumShow(*it, o, nm, sizeof nm);
                    const bool act = o == int(it->num);
                    if (act) rrect(sx, cyp - fy(16), widths[o], fy(32), ui::cream, 1.f, 999);
                    txt(nm, sx + widths[o] * .5f, cyp, ui::tVal, act ? ui::onacc : ui::t2, 1, 1.f);
                    sx += widths[o];
                }
            } else if (it->kind == K_COLOR) {
                const float hexX = vx - fx(84), swX = hexX - fx(26);   // fixed columns: same x on every row
                txt(v, hexX, cyp + fy(1), ui::tVal, ui::t1, 0, 1.f);
                circle(swX, cyp, 14, pc(ui::cream, 1, g_pk));
                circle(swX, cyp, 12, (it->rgb << 8) | uint32_t(g_pk * 255));
                if (cur) {
                    const char* md[3] = {TR("Matiz", "Hue"), TR("Saturação", "Sat"), TR("Brilho", "Val")};
                    float cxp = rx + fx(12); const float cy2 = rY + fy(ui::rowH + 8 + 12);
                    for (int m = 0; m < 3; ++m) {
                        const bool on = m == g_colMode;
                        const float w2 = getTextWidth(md[m], fy(14.f)) + fx(20);
                        rrect(cxp, cy2 - fy(12), w2, fy(24), on ? ui::cream : ui::s3, 1.f, 999);
                        txt(md[m], cxp + w2 * .5f, cy2, 14.f, on ? ui::onacc : ui::t2, 1, 1.f);
                        cxp += w2 + fx(6);
                    }
                    txt(TR("PREDEFINIDAS", "PRESETS"), rx + fx(12), rY + fy(ui::rowH + 8 + 24 + 8 + 8), 12.f, g_colMode == 3 ? ui::cream : ui::t3, 0, 1.f);   // group caption (Left/Right picks while this mode is active)
                    for (int pi = 0; pi < 12; ++pi) {   // one row of 12, 28px swatches, gap 4
                        const float px0 = rx + fx(14) + fx(30) * float(pi) + fx(13), py0 = rY + fy(ui::rowH + 8 + 24 + 8 + 16 + 4 + 14);
                        circle(px0, py0, 13, (kPresets[pi] << 8) | 0xFF);
                        if (kPresets[pi] == it->rgb) ring(px0 - fx(15), py0 - fy(15), fx(30), fy(30), 0xffffff, 15, 2.f, 1.f);
                    }
                }
            } else txt(v, vx, cyp, ui::tVal, ui::t1, 2, 1.f);
            if (!strcmp(it->key, "anchor")) {   // 3x3 picker: screen proxy (160x90 ref px) with the dial and the panel
                const float BW = 160.f, BH = 90.f;
                const float px0 = rx + (rw - fx(BW)) / 2, py0 = rY + fy(ui::rowH + 8);
                rrect(px0, py0, fx(BW), fy(BH), ui::s3, 1.f, 8); ring(px0, py0, fx(BW), fy(BH), ui::bd2, 8, 1.f, 1.f);
                auto place = [&](int ai, float w, float h, float oxp, float oyp, float* ox, float* oy) {   // anchor index -> top-left in proxy px
                    *ox = (ai % 3 == 0) ? oxp : (ai % 3 == 2) ? BW - w - oxp : (BW - w) / 2;
                    *oy = (ai / 3 == 0) ? oyp : (ai / 3 == 2) ? BH - h - oyp : (BH - h) / 2;
                    *ox = fmaxf(0.f, fminf(BW - w, *ox)); *oy = fmaxf(0.f, fminf(BH - h, *oy));
                };
                {   // panel proxy
                    Item* pa = find("panAnchor"); const float qw = 420.f * BW / 1920.f, qh = 640.f * BH / 1080.f; float qx, qy;
                    if (int(pa->num) == 0) { qx = 32.f * BW / 1920.f; qy = (BH - qh) / 2; }
                    else place(int(pa->num) - 1, qw, qh, N("panX") * BW / 1920.f, N("panY") * BH / 1080.f, &qx, &qy);
                    dashedRect(px0 + fx(qx), py0 + fy(qy), fx(qw), fy(qh), ui::cream);   // panel proxy: 2px dashed cream
                }
                float mkx = px0, mky = py0;
                {   // dial proxy
                    const float dia = .26f * N("scale") / 100.f * BH; float dx, dy;
                    place(int(it->num), dia, dia, N("offX") / 500.f * BH, N("offY") / 500.f * BH, &dx, &dy);
                    circle(px0 + fx(dx + dia / 2), py0 + fy(dy + dia / 2), dia / 2, pc(0x1e0b33, 1, g_pk));
                    ring(px0 + fx(dx), py0 + fy(dy), fx(dia), fy(dia), ui::accent, dia / 2, 2.f, 1.f);   // dial proxy: 2px pink outline
                    mkx = px0 + fx(dx + dia / 2); mky = py0 + fy(dy + dia / 2);
                }
                for (int ci = 0; ci < 9; ++ci) {
                    const float dx = px0 + fx(BW * (.08f + .42f * float(ci % 3))), dy = py0 + fy(BH * (.12f + .38f * float(ci / 3)));
                    if (ci != int(it->num)) circle(dx, dy, 4, pc(ui::bd2, 1, g_pk));
                }
                circle(mkx, mky, 4, pc(0xffffff, 1, g_pk)); ring(mkx - fx(7), mky - fy(7), fx(14), fy(14), 0xffffff, 7, 2.f, 1.f);   // selected anchor: white dot + ring sit at the dial proxy centre (one object)
                {   // legend: dial = pink circle, panel = dashed rectangle
                    const float ly = py0 + fy(BH + 14), lx = px0;
                    ring(lx, ly - fy(6), fx(12), fy(12), ui::accent, 6, 2.f, 1.f); txt(TR("Velocímetro", "Speedometer"), lx + fx(18), ly, 12.f, ui::t3, 0, 1.f);
                    const float l2 = lx + fx(18) + getTextWidth(TR("Velocímetro", "Speedometer"), fy(12.f)) + fx(18);
                    dashedRect(l2, ly - fy(6), fx(14), fy(12), ui::cream); txt(TR("Painel", "Panel"), l2 + fx(20), ly, 12.f, ui::t3, 0, 1.f);
                }
            }
        }
        if (cur && !isLead) {
            const float h2 = fy(rh);
            ring(rx, rY, rw, h2, 0xffffff, ui::rad12, 2.f, 1.f);                       // inner: white, row radius
            ring(rx - fx(2), rY - fy(2), rw + fx(4), h2 + fy(4), ui::accent, ui::rad12 + 2, 2.f, 1.f);   // outer: radius = inner + ring width
        }
    }
    clipEnd();
    if (contentPx > bodyPx) {   // scrollbar thumb 8px
        const float th = bodyH * bodyPx / contentPx, ty = bodyTop + (bodyH - th) * (g_scroll / (contentPx - bodyPx));
        rrect(x0 + W - fx(10), ty, fx(6), th, ui::bd2, 1.f, 999);
    }
    const float rbw = fx(48);   // compact: "F5" only, so all four hints fit
    if (N("padHints") > .5f) drawHint(x0 + fx(16), y0 + Hh - fy(ui::hintH + 16), W - fx(32) - rbw - fx(8), 1.f);
    {   // labelled reload button at the right end of the hint row (F5 / Start)
        const float bx = x0 + W - fx(16) - rbw, by = y0 + Hh - fy(ui::hintH + 16);
        rrect(bx, by, rbw, fy(40), ui::s2, 1.f, ui::rad12); ring(bx, by, rbw, fy(40), ui::bd1, ui::rad12, 1.f, 1.f);
        ring(bx + fx(6), by + fy(9), fx(36), fy(22), ui::cream, 11, 1.5f, 1.f);
        txt("F5", bx + rbw * .5f, by + fy(20), 13.f, ui::cream, 1, 1.f);   // full name 'Recarregar config (F5)' lives in the Sistema tab and the preview tooltip
    }
    if (g_toastT > 0) {
        const float tw3 = getTextWidth(g_toast, fy(14.f)) + fx(56), th = fy(44);
        const float tx3 = x0 + (W - tw3) / 2, ty3 = bodyTop + bodyH + fy(4);   // strip reserved below the (shortened) body: never over rows, tabs or the hint bar
        rrect(tx3, ty3, tw3, th, ui::s4, 1.f, 16); ring(tx3, ty3, tw3, th, ui::bd2, 16, 1.f, 1.f);
        circle(tx3 + fx(20), ty3 + th * .5f, 6, pc(g_toastKind == 's' ? ui::success : g_toastKind == 'e' ? ui::danger : ui::t3, 1, 1.f));
        txt(g_toast, tx3 + fx(34), ty3 + th * .5f, 14.f, ui::t1, 0, 1.f);
    }
    if (g_dlg) {
        rrect(x0, y0, W, Hh, ui::bg0, .7f, ui::rad20);
        const float dw = fx(320), dh = fy(150), dx = x0 + (W - dw) / 2, dy = y0 + (Hh - dh) / 2;
        rrect(dx, dy, dw, dh, ui::s4, 1.f, 16); ring(dx, dy, dw, dh, ui::bd2, 16, 1.f, 1.f);
        char t[96]; const bool upd = g_dlg >= 3; if (g_dlg == 3) dd_fmt(t, TR("Atualizar para %s?", "Update to %s?"), g_upd.newVer); else if (g_dlg == 4) dd_cpy(t, TR("Recarregar o DuskDial?", "Reload DuskDial?")); else if (g_dlg == 2) dd_cpy(t, TR("Resetar tudo?", "Reset everything?")); else dd_fmt(t, TR("Resetar aba “%s”?", "Reset tab “%s”?"), tabs[g_tab]);
        txt(t, dx + fx(20), dy + fy(30), 18.f, ui::t1, 0, 1.f, g_fontTitle);
        txt(g_dlg == 3 ? TR("Baixa, verifica e troca o plugin.", "Downloads, verifies and swaps the plugin.") : g_dlg == 4 ? TR("Recarrega todos os plugins agora.", "Reloads every plugin now.") : TR("Volta ao padrão. Dá para desfazer.", "Back to defaults. Can be undone."), dx + fx(20), dy + fy(62), 14.f, ui::t2, 0, 1.f);
        const char* b0 = TR("Cancelar", "Cancel"), *b1 = g_dlg == 3 ? TR("Atualizar", "Update") : g_dlg == 4 ? TR("Recarregar", "Reload") : TR("Resetar", "Reset");
        const float bw1 = getTextWidth(b1, fy(14.f)) + fx(40), bw0 = getTextWidth(b0, fy(14.f)) + fx(40), by = dy + dh - fy(60);
        const float bx1 = dx + dw - fx(20) - bw1, bx0 = bx1 - fx(8) - bw0;
        rrect(bx0, by, bw0, fy(40), ui::s4, 1.f, 999); ring(bx0, by, bw0, fy(40), ui::bd2, 999, 1.f, 1.f);
        if (upd) rrect(bx1, by, bw1, fy(40), ui::cream, 1.f, 999); else ring(bx1, by, bw1, fy(40), ui::danger, 999, 1.5f, 1.f);
        txt(b0, bx0 + bw0 * .5f, by + fy(20), 14.f, ui::t1, 1, 1.f); txt(b1, bx1 + bw1 * .5f, by + fy(20), 14.f, upd ? ui::onacc : ui::danger, 1, 1.f);
        const float fxp = g_dlgF == 0 ? bx0 : bx1, fw = g_dlgF == 0 ? bw0 : bw1;
        ring(fxp - fx(2), by - fy(2), fw + fx(4), fy(44), 0xffffff, 22, 2.f, 1.f); ring(fxp - fx(4), by - fy(4), fw + fx(8), fy(48), ui::accent, 24, 2.f, 1.f);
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
    if (g_gameWnd && GetClientRect(g_gameWnd, &r) && r.bottom > 0) { g_asp = float(r.right) / float(r.bottom); g_pxH = float(r.bottom); }
}
// ---- dial skins: the dial is drawn through this table. Add a skin = add one entry here (+ its id to the "skin" item's option list); the menu adapts by itself.
struct Skin { const char* id; const char* namePt; const char* nameEn; const char* capPt; const char* capEn; void (*draw)(float kmhShown, float kmhNum); float extent; /* design radius the thumbnail fits into the box */ };
static const Skin kSkins[] = {
    {"dusk", "Dusk", "Dusk", "Clássico · rosa e laranja", "Classic · pink & orange", drawDial, 234.1f},
    {"nightrun", "Nightrun", "Nightrun", "Conta-giros · azul neon", "Tachometer · neon blue", drawNightrun, 243.f},
    {"coastline", "Coastline", "Coastline", "Minimalista · arco de pôr do sol", "Minimal · sunset arc", drawCoastline, 220.f},
};
static const int kSkinN = int(sizeof(kSkins) / sizeof(kSkins[0]));
static const char* skinName(int i) { i = i < 0 ? 0 : i >= kSkinN ? kSkinN - 1 : i; return pt() ? kSkins[i].namePt : kSkins[i].nameEn; }
static const char* skinCaption(int i) { i = i < 0 ? 0 : i >= kSkinN ? kSkinN - 1 : i; return pt() ? kSkins[i].capPt : kSkins[i].capEn; }
static char g_skinOpts[256];   // "id|id|..." of kSkins; skinInit asserts it fits
static void skinInit() {   // option list + range of the 'skin' item come from the table
    g_skinOpts[0] = 0;
    for (int i = 0; i < kSkinN; ++i) { if (i) dd_cat(g_skinOpts, "|"); dd_cat(g_skinOpts, kSkins[i].id); }   // strcat_s aborts (never overflows) if the table outgrows the buffer
    Item* it = find("skin"); it->opts = g_skinOpts; it->mx = float(kSkinN - 1); g_nSkins = kSkinN;
}
static int skinIndex() { const int i = int(N("skin")); return i < 0 ? 0 : i >= kSkinN ? 0 : i; }
static bool skinIs(const char* id) { return !strcmp(kSkins[skinIndex()].id, id); }
static void layout();
static void drawSkinThumb(int i, float cx, float cy, float diamFrac) {
    const float scx = g_cx, scy = g_cy, ss = g_s, sa = g_alpha; const bool st = g_thumb;   // borrow the dial globals, restore after
    const Skin& k = kSkins[i < 0 || i >= kSkinN ? 0 : i];
    g_cx = cx; g_cy = cy; g_s = diamFrac / (2.f * k.extent); g_alpha = 1.f; g_thumb = true;
    k.draw(40.f, 40.f);
    g_cx = scx; g_cy = scy; g_s = ss; g_alpha = sa; g_thumb = st;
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
// saved skin id that no skin has (older/newer ini, typo): fall back to Dusk, tell the player once, write skin=dusk back (ui-standards sec.12)
static bool skinFallbackCheck() {
    char v[40];
    if (configGetStringIn(g_ini, kSec, "skin", nullptr, v, sizeof v) < 0 || !v[0]) return false;
    for (int i = 0; i < kSkinN; ++i) if (!_stricmp(v, kSkins[i].id)) return false;
    Item& it = *find("skin"); it.num = 0.f; saveItem(it);
    dd_cpy(g_gameToast, TR("Estilo indisponível, usando Dusk", "Style unavailable, using Dusk")); toastGame = 4.f;
    return true;
}
// One frame of the open/close state machine + panel input (called every frame by scriptMain; the render harness calls it to replay the first open).
// Esc leak: a close triggered by a key keeps the input owner (keyboard / pad nav block) until the keys and pad buttons that were down at the close are physically up for 120 ms (capped at 1.5 s),
// otherwise the game sees the release / repeat of Esc in the frame after the pop and opens its pause menu. g_keyDown is replaceable so the harness can script key states.
// Physical key state. ViceHook's layer FILTERS GetAsyncKeyState for the game process: a key kept from the game (an input owner on top, blockGameKey) reads UP there, while keyIsDown() says
// "still held" (main.h: "A key kept from the game still reads as held, where GetAsyncKeyState says it is up"). With the panel open our own owner blocks the keyboard, so GetAsyncKeyState alone
// never saw Esc (no 'esc' log lines in r7) and the release-hold below saw every key as already up. keyIsDown first, GetAsyncKeyState as the extra source.
static bool keyDownReal(int vk) { return keyIsDown(vk) != FALSE || (GetAsyncKeyState(vk) & 0x8000) != 0; }
static bool (*g_keyDown)(int) = keyDownReal;
static bool g_holdOn; static int g_holdKeys[24], g_holdN; static unsigned g_holdPad; static gate::ReleaseHold g_rel;
static void ownerHoldStep(float dt) {
    if (g_open || !g_owner) { g_holdOn = false; return; }
    if (!g_holdOn) {   // first frame closed with the owner still up: remember what is down right now
        g_holdOn = true; g_rel = gate::ReleaseHold(); g_holdN = 0;
        static const int kv[] = {VK_ESCAPE, VK_BACK, VK_RETURN, VK_SPACE, VK_TAB, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_PRIOR, VK_NEXT, VK_HOME, VK_END, VK_DELETE};
        for (int vk : kv) if (g_holdN < 22 && g_keyDown(vk)) g_holdKeys[g_holdN++] = vk;
        const int ok = keyFromName(find("toggleKey")->text); if (ok > 0 && g_holdN < 23 && g_keyDown(ok)) g_holdKeys[g_holdN++] = ok;
        g_holdPad = g_havePad ? (padButtons() & ~(VH_PADMASK_LT | VH_PADMASK_RT)) : 0u;
    }
    bool down = false;
    for (int i = 0; i < g_holdN; ++i) if (g_keyDown(g_holdKeys[i])) down = true;
    if (g_holdPad && g_havePad && (padButtons() & g_holdPad)) down = true;
    if (gate::releaseReady(g_rel, down, dt)) { inputOwnerPop(g_owner); g_owner = 0; g_holdOn = false; }
}
static void inputStep(float dt) {
    {
        const bool combo = g_havePad && padComboDown();
        static bool comboPrev = false;
        const bool wasOpen = g_open;
        const int ok = keyFromName(find("toggleKey")->text);
        if ((ok == VK_PRIOR || ok == VK_NEXT) && !g_open) blockGameKey(ok);   // closed: the paging opener never reaches the game (open: the input owner blocks the keyboard)
        if (!g_waitKey && take(ok)) { g_open = !g_open; g_openByPad = false; }
        if (combo && !comboPrev && !g_waitKey) { g_open = !g_open; g_openByPad = true; }
        if (combo && !g_open) holdGamePad(g_module, nullptr, kPadAll);  // keep the combo from the game
        comboPrev = combo;
        if (!g_open) drainKeysExcept(g_waitKey ? -1 : ok);   // stale game-menu presses must never reach the panel
        if (g_open && !wasOpen) { drainKeysExcept(-1); if (g_owner) { inputOwnerPop(g_owner); g_owner = 0; } g_holdOn = false; g_owner = inputOwnerPush(g_module, "DuskDial settings", VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV); g_openT = 0; g_dlg = 0; g_waitKey = 0; g_prevBtn = padButtons(); g_openAge = 0; g_usingPad = g_openByPad; g_tab = 0; g_row = 0; g_scroll = 0; g_colMode = 0; g_actCol = 0;
            if (N("tipSeen") < .5f) { { char tp[48]; valueText(*find("toggleKey"), tp, sizeof tp, false); char tb2[96]; dd_fmt(tb2, TR("%s abre e fecha o painel", "%s opens and closes the panel"), tp); toast(tb2, 'i'); } g_toastT = 4.f; Item& ts = *find("tipSeen"); ts.num = 1.f; saveItem(ts); } }
    }
    g_openAge += dt;
    if (g_open) { panelInput(dt); if (g_open && (g_padActive || g_openAge <= .4f)) holdGamePad(g_module, nullptr, kPadAll); }
    ownerHoldStep(dt);   // closed (any way: Esc, B, toggle key, combo): drop the input owner after the closing key is physically released + 120 ms; never leaked (cap 1.5 s)
}
// ---- menu gate: ViceHook >= 0.32.0 has gameState() (VH_STATE_* bits: loading, black screen, map, pause menu, paused, character switch, shop menu, phone, a mod's menu on the input stack).
// Resolved with GetProcAddress so an older ViceHook still loads (then only the input-owner check below applies). MAP/PAUSE_MENU/PAUSED/SWITCHING/SHOP_MENU are read from the game's code
// by ViceHook ("no test run has seen them on yet"); PHONE is told only after phoneScreenOpen() was called once. Other mods' menus (Kerosene, VODKA) are seen through MENU / inputOwnerTop.
static_assert(gate::kMap == VH_STATE_MAP && gate::kPauseMenu == VH_STATE_PAUSE_MENU && gate::kPaused == VH_STATE_PAUSED && gate::kMenu == VH_STATE_MENU && gate::kPhone == VH_STATE_PHONE && gate::kShop == VH_STATE_SHOP_MENU && gate::kLoading == VH_STATE_LOADING && gate::kFadedOut == VH_STATE_FADED_OUT && gate::kSwitching == VH_STATE_SWITCHING, "VH_STATE_* bits");
// Log lines: ALWAYS through logf (truncating). A fixed buffer + sprintf_s that overflows hits the CRT's invalid-parameter handler = fast-fail 0xc0000409, which killed r5
// (96-byte buffer, 109-character 'silent for' line). A too-long line is cut, never fatal.
static void ddLog(const char* fmt, ...) {
    char b[512]; va_list ap; va_start(ap, fmt); _vsnprintf_s(b, sizeof b, _TRUNCATE, fmt, ap); va_end(ap);
    logLine(b);
}
typedef uint32_t (*GameStateFn)(uint32_t*);
static GameStateFn g_gameStateFn;
static gate::Fade g_menuFade;
// Independent fallback signals (each only counts once its normal value was seen for 1 s while driving, see gate::Learn):
//  fg      the game's window is not the foreground window (alt-tab / launcher / another app in front)
//  pend    Esc / pad Start went down while driving (the game's pause menu follows and freezes the overlay's last frame): hard, instant
//  clock   GET_GAME_TIMER stopped while frames keep coming (the game is paused)
//  ready   gameState() says NOT_READY (no frame for 250 ms / player not in the world) after it was ready once
static gate::Learn g_learnReady; static gate::ClockWatch g_clock;
static constexpr bool kLogDefault = false;   // [Debug] log default (release: off; ini [Debug] log=1 turns it on; the key is never written to a user's ini)
static bool g_sigFg, g_sigClock, g_sigReady, g_sigExtra, g_dbgLog = kLogDefault;
typedef BOOL (*VhGetFn)(Vehicle, uint32_t, float*);
static VhGetFn g_vhGetFn;   // resolved with GetProcAddress (older ViceHook: none -> default tune)
typedef BOOL (*InViewFn)();
static InViewFn g_gameInViewFn;   // ViceHook >= 0.10.0; else the foreground-window check below
static gate::LogState g_logSt;
static const char* kDbgSec = "Debug";
static bool gameInFront() {
    const HWND fg = GetForegroundWindow(); if (!fg) return true;   // none (a transition): do not hide on that
    DWORD pid = 0; GetWindowThreadProcessId(fg, &pid); return pid == GetCurrentProcessId();
}
static bool gameVisible() { return g_gameInViewFn ? g_gameInViewFn() != FALSE : gameInFront(); }
static void gateDebugRead() {
    char v[8]; g_dbgLog = configGetStringIn(g_ini, kDbgSec, "log", nullptr, v, sizeof v) < 0 ? kLogDefault : atoi(v) != 0;   // absent: the default, nothing is written
}
static void menuGateInit() {
    const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    g_gameStateFn = vh ? reinterpret_cast<GameStateFn>(GetProcAddress(vh, "gameState")) : nullptr;
    typedef BOOL (*PhoneOpenFn)();
    PhoneOpenFn po = vh ? reinterpret_cast<PhoneOpenFn>(GetProcAddress(vh, "phoneScreenOpen")) : nullptr;
    if (po) po();   // starts the phone detection (PHONE bit is told from the first opening after this)
    g_vhGetFn = vh ? reinterpret_cast<VhGetFn>(GetProcAddress(vh, "vehicleHandlingGet")) : nullptr;
    g_gameInViewFn = vh ? reinterpret_cast<InViewFn>(GetProcAddress(vh, "gameInView")) : nullptr;
    gateDebugRead();
    if (g_dbgLog) ddLog("DuskDial gate: ViceHook version=%u (0x%08x) gameState=%s phoneScreenOpen=%s front-check=%s", getHookVersion(), getHookVersion(), g_gameStateFn ? "resolved" : "MISSING", po ? "resolved" : "MISSING", g_gameInViewFn ? "gameInView" : "GetForegroundWindow (fallback)");
}
static bool ownerTopName(char* nm, int cap) { const int top = inputOwnerTop(nm, cap); if (cap > 0) nm[cap - 1] = 0; return top != 0; }   // diagnostic only: mod menus (input owners) never hide the dial
// HARD = the game's pause menu / map / phone / shop (+ 'pause pending'): the dial goes to alpha 0 on the very first tick. SOFT = loading / black screen / character switch + fg / clock / ready: hold + fade.
static gate::PausePending g_pend; static bool g_sigPend;
static bool menuHardNow() { uint32_t kn = 0, st = g_gameStateFn ? g_gameStateFn(&kn) : 0u; return gate::hardHidden(st, g_open, g_sigPend); }
static bool menuSoftNow() { uint32_t kn = 0, st = g_gameStateFn ? g_gameStateFn(&kn) : 0u; return gate::softHidden(st, g_open, g_sigFg || g_sigClock || g_sigReady); }

// One frame of the fallback signals + the diagnostic lines (called by scriptMain before the fade step).
static void gateSignals(float dt, bool driving, float wallT) {
    uint32_t known = 0, st = g_gameStateFn ? g_gameStateFn(&known) : 0u;
    const bool learning = driving && !g_open;
    g_sigFg = !gameVisible();
    g_sigClock = gate::clockStep(g_clock, MISC::GET_GAME_TIMER(), learning, dt);
    g_sigReady = g_gameStateFn && gate::learnStep(g_learnReady, (st & gate::kNotReady) == 0, learning, dt);
    const bool escDown = g_keyDown(VK_ESCAPE), startDown = g_havePad && (padButtons() & 0x0010u) != 0;   // Esc / pad Start: the game's pause menu follows
    char onm[64] = {}; const bool foreign = ownerTopName(onm, sizeof onm) && strcmp(onm, "DuskDial settings") != 0;   // a mod menu closed with Esc must not hide the dial
    g_sigPend = gate::pendingStep(g_pend, escDown || startDown, driving && !g_open && !g_owner && !foreign && !g_sigFg, dt);
    g_sigExtra = g_sigFg || g_sigClock || g_sigReady || g_sigPend;
    if (!g_dbgLog) return;
    {   // Esc leak evidence: every Esc edge while the panel is open / its owner is held / within 600 ms of the last edge
        static bool escPrev; static float escT = -10.f; static int escLogs;
        const bool edge = escDown != escPrev; escPrev = escDown;
        if (edge && (g_open || g_owner || wallT - escT < .6f) && escLogs < 100) { ++escLogs; ddLog("DuskDial esc: %s panel=%d owner=%d pend=%d st=0x%08x t=%.2f", escDown ? "down" : "up", g_open ? 1 : 0, g_owner ? 1 : 0, g_sigPend ? 1 : 0, st, wallT); }
        if (edge) escT = wallT;
    }
    char nm[64] = {}; ownerTopName(nm, sizeof nm);
    const bool hide = gate::hardHidden(st, g_open, g_sigPend) || gate::softHidden(st, g_open, g_sigFg || g_sigClock || g_sigReady);
    const unsigned flags = (hide ? 1u : 0u) | (g_sigFg ? 2u : 0u) | (g_sigPend ? 4u : 0u) | (g_sigClock ? 8u : 0u) | (g_sigReady ? 16u : 0u) | (g_open ? 32u : 0u);
    if (gate::logDue(g_logSt, st, nm, flags, wallT))
        ddLog("DuskDial gate: st=0x%08x known=0x%08x owner=\"%s\" hide=%d fg=%d pend=%d clock=%d ready=%d panel=%d t=%.2f", st, known, nm, hide ? 1 : 0, g_sigFg ? 1 : 0, g_sigPend ? 1 : 0, g_sigClock ? 1 : 0, g_sigReady ? 1 : 0, g_open ? 1 : 0, wallT);
}
// Heartbeat watchdog (own thread): the script loop stamps g_hb every frame. While the stamp is stale the thread only samples gameState() (documented any-thread) into atomics;
// it never logs (logLine belongs to the script thread). The script thread reports on resume (gap >= 400 ms), see scriptMain. Started once, stopped by the unload handler.
static volatile LONG64 g_hb;
static volatile LONG g_wdSt, g_wdKnown, g_wdSampled;
static HANDLE g_wd, g_wdEvt;
static DWORD WINAPI watchdogMain(LPVOID) {
    while (WaitForSingleObject(g_wdEvt, 50) == WAIT_TIMEOUT) {   // wakes at once when the stop event is set
        const LONG64 hb = g_hb;
        if (!hb || !g_gameStateFn) continue;
        if (LONG64(GetTickCount64()) - hb >= 300) { uint32_t kn = 0; const uint32_t st = g_gameStateFn(&kn); g_wdSt = LONG(st); g_wdKnown = LONG(kn); g_wdSampled = 1; }
    }
    return 0;
}
static void watchdogStart() {
    if (g_wd) return;   // never two threads
    g_wdEvt = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_wdEvt) return;
    g_wd = CreateThread(nullptr, 0, watchdogMain, nullptr, 0, nullptr);
    if (!g_wd) { CloseHandle(g_wdEvt); g_wdEvt = nullptr; }
}
static void watchdogStop() {   // unload handler (never DllMain): signal the event; the thread leaves its wait at once. Returns in about a millisecond.
    if (!g_wd) return;
    SetEvent(g_wdEvt);
    // A thread still running DLL code when the DLL goes away would crash the game, so a short bounded wait (50 ms cap, normally < 1 ms). If it did NOT exit, handles are left open on purpose (leak beats crash on a closed handle reuse).
    if (WaitForSingleObject(g_wd, 50) == WAIT_OBJECT_0) { CloseHandle(g_wd); CloseHandle(g_wdEvt); g_wd = nullptr; g_wdEvt = nullptr; g_hb = 0; }
    else { g_hb = 0; }
}
static int g_gapLogs;   // 'silent' reports this session (cap 100)
static void reportGap(ULONGLONG gapMs) {   // script thread, on resume after a gap >= 400 ms
    if (!g_dbgLog || g_gapLogs >= 100) { g_wdSampled = 0; return; }
    ++g_gapLogs;
    if (g_wdSampled) ddLog("DuskDial gate: script thread silent for %llu ms (game paused / pause menu?); gameState while silent: st=0x%08x known=0x%08x", gapMs, unsigned(g_wdSt), unsigned(g_wdKnown));
    else ddLog("DuskDial gate: script thread silent for %llu ms (game paused / pause menu?); gameState not sampled", gapMs);
    logLine("DuskDial gate: script thread running again");
    g_wdSampled = 0;
}
// ---- the car's own gearbox. ViceHook has NO read for the current gear or rpm (checked: main.h, natives.h). What it does expose per vehicle is the gearbox DATA through vehicleHandlingGet
// (since 0.22 / 0.29.2): VH_HANDLING_GEAR_COUNT (reverse included), VH_HANDLING_GEAR_RATIO(n), VH_HANDLING_UPSHIFT (the share of the rev limit the box shifts up at) and VH_HANDLING_TOP_SPEED (m/s).
// nr::buildTune turns them into per-car shift speeds; the gear stays an ESTIMATE from speed, but with this car's ratios. Any read that fails or is implausible keeps the fitted default.
static int g_tuneLogs;
static bool readCarTune(Vehicle car, nr::Tune& out) {
    if (!g_vhGetFn) return false;
    float cnt = 0.f, up = 0.f, top = 0.f, ratio[nr::kMaxGears + 1] = {};
    if (!g_vhGetFn(car, VH_HANDLING_GEAR_COUNT, &cnt) || !g_vhGetFn(car, VH_HANDLING_UPSHIFT, &up) || !g_vhGetFn(car, VH_HANDLING_TOP_SPEED, &top)) return false;
    const int count = int(cnt + .5f);
    if (count < 4 || count > nr::kMaxGears + 1) return false;
    for (int g = 0; g < count; ++g) if (!g_vhGetFn(car, VH_HANDLING_GEAR_RATIO(g), &ratio[g])) return false;
    return nr::buildTune(out, count, ratio, up, top);
}
static void tuneForCar(Vehicle car, nr::Driver& drv) {   // new vehicle: this car's gearbox, or the default
    nr::Tune t; const bool ok = readCarTune(car, t);
    drv.tune = ok ? t : nr::Tune();
    if (g_dbgLog && g_tuneLogs < 40) {
        ++g_tuneLogs; char sh[120] = ""; for (int g = 0; ok && g < t.n && g < 9; ++g) { char b[16]; dd_fmt(b, "%s%.0f", g ? " " : "", double(t.shiftKmh[g])); dd_cat(sh, b); }
        ddLog("DuskDial gear: %s gears=%d shift-up km/h=[%s]", ok ? "car gearbox from handling" : "default tune (handling unavailable)", drv.tune.n, sh);
    }
}
// The dial + panel of one frame. While the menu fade is at 0 NOTHING of the dial is emitted: a pause menu freezes the overlay on the last frame built, and that must be an empty one.
static void drawDialFrame(bool driving, float shown, float target, float dt) {
    if (toastGame > 0 && !g_open && g_menuFade.f > .004f) drawGameToast();   // the toast hides with the dial (a game menu freezes the last frame)
    if (!gate::dialVisible(driving && N("enabled") > .5f, g_open)) return;   // driving (with "Show speedometer" on), or the preview while the panel is open
    layout(); g_alpha *= g_menuFade.f;
    if (g_menuFade.f > .004f) kSkins[skinIndex()].draw(shown, target);
    if (g_open) drawPanel(dt);
}
static void scriptMain() {
    char dir[MAX_PATH];
    GetModuleFileNameA(g_module, dir, MAX_PATH);
    char* sl = strrchr(dir, '\\'); if (sl) *sl = 0;
    dd_fmt(g_ini, "%s\\DuskDial.ini", dir);
    skinInit();
    menuGateInit();
    loadAll(); skinFallbackCheck();
    watchdogStart();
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
    g_logoTex = createTextureFromPixels(kLockup2x, 248, 64);
    g_fontNr = createFont("Bahnschrift", 700, 0); if (g_fontNr < 0) g_fontNr = 3;     // Nightrun numerals/gear; 3 = built-in Bahnschrift SemiBold SemiCondensed
    g_fontNrM = createFont("Bahnschrift", 500, 0); if (g_fontNrM < 0) g_fontNrM = 3;
    g_fontCs = createFont("Bahnschrift Condensed", 700, 1); if (g_fontCs < 0) g_fontCs = 2;     // Coastline: Bahnschrift Condensed, requested italic (fallback: built-in Bahnschrift Bold Condensed, upright)
    g_fontCsM = createFont("Bahnschrift Condensed", 500, 1); if (g_fontCsM < 0) g_fontCsM = 3;
    if (g_fontBig < 0) g_fontBig = 0;
    dd::init(dd::defaultConfig(g_module, dir));
    logLine("DuskDial: running");
    float shown = 0; ULONGLONG last = GetTickCount64(); const ULONGLONG t0 = last; int tick = 0, ver = configVersionIn(g_ini);
    for (;;) {
        const ULONGLONG now = GetTickCount64(); g_hb = LONG64(now);
        if (now - last >= 400) reportGap(now - last);
        const float dt = fminf(.05f, float(now - last) / 1000.f); last = now;
        if (!(tick++ % 120)) { updateAspect(); BOOL anim = TRUE; g_reduceMotion = SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &anim, 0) && !anim; }   // every 120 frames (~2 s at 60 fps)
        if (configVersionIn(g_ini) != ver) { ver = configVersionIn(g_ini); loadAll(); skinFallbackCheck(); gateDebugRead(); }
        readPad();
        dd::tick(); syncUpd();
        if (g_upd.toast && N("updNotify") > .5f && !g_open) { char b[80]; _snprintf_s(b, sizeof b, _TRUNCATE, TR("DuskDial %s disponível", "DuskDial %s available"), g_upd.newVer); logLine(b); dd::dismissToast(); toastGame = 4.f; dd_cpy(g_gameToast, b); }
        if (toastGame > 0 && !g_open) toastGame -= dt;   // drawn by drawDialFrame, after the menu fade is known
        inputStep(dt);
        const Ped me = PLAYER::PLAYER_PED_ID();
        const Vehicle car = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
        float target = 0; bool driving = false;
        // Only the driver sees the dial, and never during a cutscene (hidden while a cutscene is active
        // or the gameplay camera is not the rendering camera).
        const bool inCutscene = AUDIO::VI_IS_CUTSCENE_ACTIVE() || !CAM::IS_GAMEPLAY_CAM_RENDERING();
        if (car.valid() && !inCutscene && VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1) == me) { target = ENTITY::GET_ENTITY_SPEED(car) * 3.6f; driving = true; }
        g_speedKmh = target;
        {   // Nightrun RPM/gear model (speed-only estimate, nightrun_sim.h): stepped here, once per frame, only while that skin is selected and the player drives
            static Vehicle simCar; static nr::Driver drv;   // drv: sim + native filter, per vehicle, stepped for BOTH gear skins (see nr::drive)
            const bool want = driving && (skinIs("nightrun") || skinIs("coastline"));
            const bool changed = car != simCar;
            bool en = false, rv = false;
            if (want) { en = _UNNAMED::GET_IS_VEHICLE_ENGINE_RUNNING(car) != 0; rv = VEHICLE::VI_IS_VEHICLE_REVERSING(car) != 0; }   // engine native is "inferred-high" in natives.h, both unverified in game
            if (want && changed) tuneForCar(car, drv);   // before drive(): its reset picks the first gear with this car's gearbox
            const bool fresh = !want || changed || !drv.on;   // skin switch / car entry / on foot: the glyph snaps, no animation
            g_cgear = nr::drive(drv, want, changed, en, rv, target, dt);
            g_nr = drv.sim; g_cgearKnown = drv.gearKnown;
            nr::gearAnimStep(g_gearAnim, g_cgear, dt, g_reduceMotion, fresh);
            if (want) simCar = car;
        }
        gateSignals(dt, driving, float(now - t0) / 1000.f);
        gate::fadeStep2(g_menuFade, menuHardNow(), menuSoftNow(), dt);   // game menus: pause / map / phone / shop hide INSTANTLY (the overlay freezes its last frame), loading / black screen fade; the DuskDial panel and other mods' menus never hide the dial
        shown += (target - shown) * fminf(1.f, N("smooth") * dt);
        drawDialFrame(driving, shown, target, dt);
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        keyboardHandlerRegister(onKey);
        unloadHandlerRegister(module, +[] { watchdogStop(); dd::shutdown(); });  // UPDATER:
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
