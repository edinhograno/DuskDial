// DuskDial skin "Nightrun": estimated RPM + gear, derived ONLY from vehicle speed.
// ViceHook cannot read engine RPM or the engaged gear (see skin2/PLUGIN-NOTES.md), so the needle and the gear digit are a MODEL
// (SKIN2 SPEC "Sim model", constants fitted to the reference video), not game data. The settings caption says "RPM is estimated".
// Pure header: no ViceHook / Windows dependency, so the unit tests (test/dd_test_sim.cpp) call it directly.
#pragma once
#include <math.h>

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

// The two vehicle natives (engine running, reversing) are unverified in game, so they are filtered before they reach the sim:
// engine "off" counts only once the native has EVER said "running" (so a broken native cannot pin the dial to N), reverse needs the
// flag for 0.15 s and a speed under 40 km/h. State is per vehicle: pass fresh=true on the first frame / vehicle change.
struct Probe { bool engSeen = false; float revT = 0.f; };
inline void probe(Probe& p, bool fresh, bool engNative, bool revNative, float kmh, float dt, bool& eng, bool& rev) {
    if (fresh) p = Probe();
    if (engNative) p.engSeen = true;
    kmh = cleanKmh(kmh); dt = (dt >= 0.f && dt <= 0.1f) ? dt : (dt > 0.1f ? 0.1f : 0.f);
    eng = p.engSeen ? (engNative || kmh > 1.f) : true;
    p.revT = (revNative && kmh < 40.f) ? p.revT + dt : 0.f;
    rev = p.revT >= .15f;
}
}  // namespace nr
