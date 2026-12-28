// DuskDial skin "Nightrun": estimated RPM + gear, derived ONLY from vehicle speed.
// ViceHook cannot read engine RPM or the engaged gear (see skin2/PLUGIN-NOTES.md), so the needle and the gear digit are a MODEL
// (SKIN2 SPEC "Sim model", constants fitted to the reference video), not game data. The settings caption says "RPM is estimated".
// Pure header: no ViceHook / Windows dependency, so the unit tests (test/dd_test_sim.cpp) call it directly.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace nr {
constexpr float kIdle = 1.33f, kCap = 8.9f, kShiftUp = 8.85f, kPostUp = 6.85f, kTauUp = 0.07f, kTauDown = 0.3f, kFallRate = 3.5f, kShiftTime = 0.2f;
constexpr int kGears = 6;
constexpr float kK[kGears] = {0.14f, 0.077f, 0.0497f, 0.0368f, 0.0288f, 0.0225f};      // rpm (0..10 scale) per km/h, per gear
constexpr float kDown[kGears] = {0.f, 2.8f, 5.0f, 6.1f, 6.1f, 6.1f};                    // downshift when k[g]*kmh drops under this
constexpr float kMaxKmh = 1000.f;
constexpr float kKmhToMph = 0.621371f;

struct Sim {
    float rpm = kIdle;    // needle value on the 0..10 scale
    int gear = 1;         // 1..6 forward, 0 = N, -1 = R
    float shiftT = 0.f;   // seconds left of the current shift
    float floor = 0.f;    // after an upshift the target stays >= this until k*kmh exceeds it
    bool up = false;      // current shift is an upshift
};

inline float cleanKmh(float v) { return (v >= 0.f && v <= kMaxKmh) ? v : (v > kMaxKmh ? kMaxKmh : 0.f); }   // NaN, negative -> 0
inline float rpmFor(float kmh, int gear) { const float r = kK[gear < 1 ? 0 : gear > kGears ? kGears - 1 : gear - 1] * kmh; return r > kIdle ? r : kIdle; }

// first forward gear whose rpm is below the upshift point (used when entering a moving car / leaving R or N)
inline int pickGear(float kmh) {
    kmh = cleanKmh(kmh);
    for (int g = 1; g < kGears; ++g) if (kK[g - 1] * kmh < kShiftUp) return g;
    return kGears;
}
inline void reset(Sim& s, float kmh, bool engineOn) {
    s = Sim();
    if (!engineOn) { s.gear = 0; s.rpm = 0.f; return; }
    s.gear = pickGear(kmh);
    s.rpm = rpmFor(cleanKmh(kmh), s.gear);
    if (s.rpm > kCap) s.rpm = kCap;
}
// One time step. kmh is ALWAYS km/h (the unit setting only changes what is shown). dt in seconds.
inline void step(Sim& s, float dt, float kmh, bool reverse, bool engineOn) {
    dt = (dt >= 0.f && dt <= 0.1f) ? dt : (dt > 0.1f ? 0.1f : 0.f);
    kmh = cleanKmh(kmh);
    float target;
    if (!engineOn) {   // N, needle falls to 0
        s.gear = 0; s.shiftT = 0.f; s.floor = 0.f; s.up = false; target = 0.f;
    } else if (reverse) {   // R: gear-1 ratio, no shifting
        s.gear = -1; s.shiftT = 0.f; s.floor = 0.f; s.up = false; target = rpmFor(kmh, 1);
    } else {
        if (s.gear < 1) { s.gear = pickGear(kmh); s.shiftT = 0.f; s.floor = 0.f; s.up = false; }   // from N / R
        if (s.shiftT > 0.f) s.shiftT -= dt;
        else {
            const float r = rpmFor(kmh, s.gear);
            if (r >= kShiftUp && s.gear < kGears) { ++s.gear; s.shiftT = kShiftTime; s.up = true; s.floor = kPostUp; }
            else if (s.gear > 1 && kK[s.gear - 1] * kmh < kDown[s.gear - 1]) { --s.gear; s.shiftT = kShiftTime; s.up = false; s.floor = 0.f; }
        }
        if (s.floor > 0.f && kK[s.gear - 1] * kmh >= s.floor) s.floor = 0.f;
        target = rpmFor(kmh, s.gear);
        if (target < s.floor) target = s.floor;
        if (target > kCap) target = kCap;
    }
    const float d = target - s.rpm;
    if (d >= 0.f || (s.shiftT > 0.f && s.up)) s.rpm += d * (1.f - expf(-dt / kTauUp));      // rise (and upshift drop): first order
    else {                                                                                      // decel: rate limited, never undershoots
        const float t = -d, a = kFallRate * dt, b = t * (dt / kTauDown);
        s.rpm -= fminf(t, fminf(a, b));
    }
    const float lo = engineOn ? 0.6f : 0.f;
    if (s.rpm < lo && engineOn) s.rpm = lo;
    if (s.rpm < 0.f) s.rpm = 0.f;
    if (s.rpm > kCap + 0.1f) s.rpm = kCap + 0.1f;
}
// the number under the needle: whole km/h or mph, 0..999
inline int displaySpeed(float kmh, bool mph) {
    kmh = cleanKmh(kmh);
    const int v = int((mph ? kmh * kKmhToMph : kmh) + 0.5f);
    return v > 999 ? 999 : v;
}
inline char gearChar(const Sim& s) { return s.gear < 0 ? 'R' : s.gear == 0 ? 'N' : char('0' + (s.gear > 9 ? 9 : s.gear)); }

// The two vehicle natives (engine running, reversing) are unverified in game, so they are filtered before they reach the sim / the gear slot:
// engine "off" counts only once the native has EVER said "running" (so a broken native cannot pin the dial to N); reverse needs the flag for
// 0.15 s AND a speed of 3..40 km/h to ENTER; once shown it is held on the flag alone (any speed, also standing still) and drops only after the
// flag has been absent for 0.4 s (a car creeping at 0-2 km/h makes the game's flag flip R/1 every few frames). State is per vehicle: pass fresh=true on the first frame / vehicle change.
struct Probe { bool engSeen = false; float revT = 0.f; bool revOn = false; float revHold = 0.f; };
inline void probe(Probe& p, bool fresh, bool engNative, bool revNative, float kmh, float dt, bool& eng, bool& rev) {
    if (fresh) p = Probe();
    if (engNative) p.engSeen = true;
    kmh = cleanKmh(kmh); dt = (dt >= 0.f && dt <= 0.1f) ? dt : (dt > 0.1f ? 0.1f : 0.f);
    eng = p.engSeen ? (engNative || kmh > 1.f) : true;
    const bool cand = revNative && kmh >= 3.f && kmh < 40.f;   // may ENTER R
    if (p.revOn) {   // R holds until the candidate has been absent for 0.4 s (covers the flag toggling every few frames)
        p.revHold = revNative ? 0.f : p.revHold + dt;   // HOLD on the flag alone
        if (p.revHold >= 0.4f) { p.revOn = false; p.revT = 0.f; }
    } else {
        p.revT = cand ? p.revT + dt : 0.f;
        if (p.revT >= .15f) { p.revOn = true; p.revHold = 0.f; }
    }
    rev = p.revOn;
}

// Per-frame driver used by scriptMain for the skins that show a gear (Nightrun and Coastline: estimated gear 1-6 / R / N).
// The sim is stepped whenever EITHER skin is active, so switching skins while driving never shows a stale model.
struct Driver { Probe probe; Sim sim; bool on = false; bool gearKnown = true; };
// want = player drives a land vehicle and one of the two skins is selected; carChanged = vehicle handle differs from last frame.
// engNative / revNative are only read when want is true. Returns the estimated gear char: '1'..'6' forward, 'R' reverse, 'N' engine off (both skins show it; same sim).
inline char drive(Driver& d, bool want, bool carChanged, bool engNative, bool revNative, float kmh, float dt) {
    if (!want) { d.on = false; d.probe = Probe(); reset(d.sim, 0.f, true); d.gearKnown = true; return '1'; }
    const bool fresh = !d.on || carChanged;
    bool eng = true, rev = false;
    probe(d.probe, fresh, engNative, revNative, kmh, dt, eng, rev);
    if (fresh) reset(d.sim, kmh, eng);
    d.on = true;
    step(d.sim, dt, kmh, rev, eng);
    d.gearKnown = d.probe.engSeen;   // no engine native answer yet: show no gear glyph rather than an invented one
    return !eng ? 'N' : rev ? 'R' : (d.sim.gear >= 1 ? gearChar(d.sim) : '1');   // engine on + forward: never '0'
}

// Coastline's gear glyph change animation (state machine, stepped once per frame with the frame's dt; pure so the tests can drive it).
// Digit -> digit: the new glyph fades in over kGearAnimTime while sliding kGearSlide design units (an upshift enters from below, a downshift from above),
// the old one fades out over the same time. 'reduced' (the system's reduced-motion setting): crossfade only, no slide. Any change involving N or R is instant.
constexpr float kGearAnimTime = 0.12f, kGearSlide = 3.f;
struct GearAnim { char cur = '1', prev = '1'; float t = 1.f; int dir = 0; bool reduced = false; };
inline bool gearIsDigit(char c) { return c >= '1' && c <= '9'; }
// snap = skin switch / car entry / not driving (nr::Driver restarted): jump to the glyph, no animation.
inline void gearAnimStep(GearAnim& a, char ch, float dt, bool reduced, bool snap = false) {
    dt = (dt >= 0.f && dt <= 0.1f) ? dt : (dt > 0.1f ? 0.1f : 0.f);
    a.reduced = reduced;
    if (snap) { a.cur = a.prev = ch; a.t = 1.f; a.dir = 0; return; }
    if (ch != a.cur) {
        if (gearIsDigit(ch) && gearIsDigit(a.cur)) { a.prev = a.cur; a.t = 0.f; a.dir = ch > a.cur ? 1 : -1; }
        else { a.prev = ch; a.t = 1.f; a.dir = 0; }   // N / R involved: instant
        a.cur = ch;
    }
    if (a.t < 1.f) { a.t += dt / kGearAnimTime; if (a.t > 1.f) a.t = 1.f; }
}
// opacity factor (0..1) and vertical offset (design units, +down) of the current / the leaving glyph
inline float gearCurAlpha(const GearAnim& a) { return a.t; }
inline float gearPrevAlpha(const GearAnim& a) { return a.t < 1.f ? 1.f - a.t : 0.f; }
inline float gearCurDy(const GearAnim& a) { return (a.reduced || a.t >= 1.f) ? 0.f : float(a.dir) * kGearSlide * (1.f - a.t); }   // upshift (dir +1): enters from below (+y) to 0
inline float gearPrevDy(const GearAnim& a) { return (a.reduced || a.t >= 1.f) ? 0.f : -float(a.dir) * kGearSlide * a.t; }       // leaves upward on an upshift
}  // namespace nr

// Menu gate: the dial (every skin) fades out while a game menu is open and back in when it closes. The DuskDial panel itself is never gated
// (the dial stays visible behind it). Pure: the VH_STATE_* bits come from ViceHook's gameState() (see speedo.cpp), tests feed them directly.
namespace gate {
constexpr uint32_t kLoading = 1u, kFadedOut = 2u, kMap = 8u, kPauseMenu = 16u, kPaused = 32u, kSwitching = 64u, kShop = 512u, kPhone = 1024u, kMenu = 2048u, kNotReady = 0x80000000u;   // = VH_STATE_*
// Only the GAME's own screens hide the dial. kMenu (a mod's menu on the input stack: Kerosene, VODKA, DuskDial's own panel) and other plugins' input owners never do (owner decision).
constexpr uint32_t kHideMask = kLoading | kFadedOut | kMap | kPauseMenu | kPaused | kSwitching | kShop | kPhone;
constexpr float kFadeTime = 0.2f, kHoldTime = 0.05f;   // seconds: full fade; a state must hold this long before the fade starts (ignores one-frame blips)
// state = gameState() bits; otherOwner = an input owner other than DuskDial's own panel is on top. The panel being open always wins.
// Hard states hide the dial INSTANTLY (alpha 0 on the very first tick they are seen): the pause menu freezes the overlay's last frame, so a fade would freeze half-visible.
// Soft states (loading / black screen / character switch, plus the weaker fallbacks) keep the hold + fade.
constexpr uint32_t kHardMask = kMap | kPauseMenu | kPaused | kShop | kPhone, kSoftMask = kLoading | kFadedOut | kSwitching;
static_assert((kHardMask | kSoftMask) == kHideMask && (kHardMask & kSoftMask) == 0, "hard + soft = hide mask");
inline bool hardHidden(uint32_t state, bool panelOpen, bool hardExtra) { return !panelOpen && (((state & kHardMask) != 0) || hardExtra); }
inline bool softHidden(uint32_t state, bool panelOpen, bool softExtra) { return !panelOpen && (((state & kSoftMask) != 0) || softExtra); }
// A fallback signal that could be wrong on some setups (a cursor that is always visible, a clock native that never moves) only counts once its NORMAL
// value has been seen for 1 s while the player drove with no panel open (learning); after that, leaving normal is the signal.
// An armed signal that stays abnormal for kDisarm s of driving is a setup quirk (cursor always shown after all): it disarms again and counts in 'disarms'.
constexpr float kDisarm = 30.f;
struct Learn { float good = 0.f, bad = 0.f; bool armed = false; int disarms = 0; };
inline bool learnStep(Learn& l, bool normal, bool learning, float dt) {
    dt = (dt >= 0.f && dt <= 0.1f) ? dt : (dt > 0.1f ? 0.1f : 0.f);
    if (!normal) l.good = 0.f; else if (learning) l.good += dt;
    if (l.good >= 1.f) l.armed = true;
    if (l.armed && !normal && learning) { l.bad += dt; if (l.bad >= kDisarm) { l.armed = false; l.good = 0.f; l.bad = 0.f; ++l.disarms; } }
    else if (normal) l.bad = 0.f;
    return l.armed && !normal;
}
// game clock (GET_GAME_TIMER, ms): a clock that has not moved for kClockStill seconds of wall time while frames keep coming means the game is paused
constexpr float kClockStill = 0.15f;
struct ClockWatch { int last = -1; float still = 0.f; Learn l; };
inline bool clockStep(ClockWatch& c, int timerMs, bool learning, float dt) {
    dt = (dt >= 0.f && dt <= 0.1f) ? dt : (dt > 0.1f ? 0.1f : 0.f);
    c.still = (timerMs != c.last) ? 0.f : c.still + dt; c.last = timerMs;
    return learnStep(c.l, c.still < kClockStill, learning, dt);
}
// Esc leak: a panel closed by a key keeps the input owner (the keyboard / pad block) until the key that was down at the close is physically up
// for kGrace seconds, so the game never sees the release / repeat of that key. kMax caps the hold (a stuck key must not leak the owner for ever).
constexpr float kGrace = 0.12f, kMaxHold = 1.5f;
struct ReleaseHold { float quiet = 0.f, total = 0.f; };
inline bool releaseReady(ReleaseHold& r, bool anyDown, float dt) {
    dt = (dt >= 0.f && dt <= 0.1f) ? dt : (dt > 0.1f ? 0.1f : 0.f);
    r.quiet = anyDown ? 0.f : r.quiet + dt; r.total += dt;
    return r.quiet >= kGrace || r.total >= kMaxHold;
}
// log throttle for the gate diagnostic: a line is due when the state, the owner name or the hide result differs from the last LOGGED one, at most every kLogGap s, at most kLogMax lines
constexpr float kLogGap = 0.25f; constexpr int kLogMax = 400;
struct LogState { bool have = false; uint32_t st = 0; char owner[64] = {}; unsigned flags = 0; float lastT = -10.f; int count = 0; };
inline bool logDue(LogState& l, uint32_t st, const char* owner, unsigned flags, float t) {
    const bool changed = !l.have || l.st != st || l.flags != flags || strncmp(l.owner, owner, sizeof l.owner - 1) != 0;
    if (!changed || l.count >= kLogMax || t - l.lastT < kLogGap) return false;
    l.have = true; l.st = st; l.flags = flags; { size_t i = 0; for (; i + 1 < sizeof l.owner && owner[i]; ++i) l.owner[i] = owner[i]; l.owner[i] = 0; } l.lastT = t; ++l.count;
    return true;
}
struct Fade { float f = 1.f, held = 0.f; };
inline void fadeStep(Fade& d, bool hide, float dt) {
    dt = (dt >= 0.f && dt <= 0.1f) ? dt : (dt > 0.1f ? 0.1f : 0.f);
    d.held = hide ? d.held + dt : 0.f;
    const bool out = hide && d.held >= kHoldTime;
    d.f += (out ? -1.f : 1.f) * dt / kFadeTime;
    d.f = d.f < 0.f ? 0.f : d.f > 1.f ? 1.f : d.f;
}
// the dial is drawn while the player drives (not in a cutscene), or as a preview while the panel is open
// hard: alpha to 0 now (no hold, no fade-out); soft: hold + fade; neither: fade in over kFadeTime.
// (declared after Fade / fadeStep below)
inline bool dialVisible(bool driving, bool panelOpen) { return driving || panelOpen; }
inline void fadeStep2(Fade& d, bool hard, bool soft, float dt) {
    if (hard) { d.f = 0.f; d.held = 0.f; return; }
    fadeStep(d, soft, dt);
}
// 'pause pending': Esc / pad Start went down while driving with the panel closed. The game's pause menu follows within a frame or two and then freezes the overlay, so the dial hides at once.
// Stays on while the key is down and kPendQuiet s after the release (a menu that animates in), at most kPendMax s.
constexpr float kPendQuiet = 0.3f, kPendMax = 1.0f;
struct PausePending { bool on = false, wasDown = false; float quiet = 0.f, total = 0.f; };
inline bool pendingStep(PausePending& p, bool down, bool allowed, float dt) {
    dt = (dt >= 0.f && dt <= 0.1f) ? dt : (dt > 0.1f ? 0.1f : 0.f);
    const bool edge = down && !p.wasDown; p.wasDown = down;
    if (!allowed) { p.on = false; return false; }
    if (edge) { p.on = true; p.quiet = 0.f; p.total = 0.f; }
    if (p.on) { p.total += dt; p.quiet = down ? 0.f : p.quiet + dt; if (p.quiet >= kPendQuiet || p.total >= kPendMax) p.on = false; }
    return p.on;
}
}  // namespace gate
