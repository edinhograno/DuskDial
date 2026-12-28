#include "dd_core.h"
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <algorithm>

namespace dd {

// ============================================================ SemVer
static bool parseUInt(const std::string& s, size_t& i, int& out) {
    size_t st = i; long v = 0;
    while (i < s.size() && isdigit((unsigned char)s[i])) { v = v * 10 + (s[i] - '0'); if (v > 999999) return false; ++i; }
    if (i == st) return false;
    if (i - st > 1 && s[st] == '0') return false;
    out = (int)v; return true;
}
bool parseVersion(const std::string& str, Ver& out) {
    std::string s = str;
    if (!s.empty() && s[0] == 'v') s.erase(0, 1);
    size_t i = 0; Ver v;
    if (!parseUInt(s, i, v.major) || i >= s.size() || s[i++] != '.') return false;
    if (!parseUInt(s, i, v.minor) || i >= s.size() || s[i++] != '.') return false;
    if (!parseUInt(s, i, v.patch)) return false;
    if (i < s.size()) {
        if (s.compare(i, 6, "-beta.") != 0) return false;
        i += 6;
        if (!parseUInt(s, i, v.beta)) return false;
    }
    if (i != s.size()) return false;
    out = v; return true;
}
int compareVersion(const Ver& a, const Ver& b) {
    if (a.major != b.major) return a.major < b.major ? -1 : 1;
    if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
    if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
    if (a.beta == b.beta) return 0;
    if (a.beta < 0) return 1;     // release > prerelease
    if (b.beta < 0) return -1;
    return a.beta < b.beta ? -1 : 1;
}
std::string versionString(const Ver& v) {
    std::string r = std::to_string(v.major) + "." + std::to_string(v.minor) + "." + std::to_string(v.patch);
    if (v.beta >= 0) r += "-beta." + std::to_string(v.beta);
    return r;
}

// ============================================================ hex / ct
std::string hexEncode(const uint8_t* p, size_t n) {
    static const char* h = "0123456789abcdef"; std::string r;
    for (size_t i = 0; i < n; i++) { r += h[p[i] >> 4]; r += h[p[i] & 15]; }
    return r;
}
bool hexDecode(const std::string& hex, uint8_t* out, size_t n) {
    if (hex.size() != n * 2) return false;
    for (size_t i = 0; i < n; i++) {
        int v[2];
        for (int k = 0; k < 2; k++) {
            char c = hex[i * 2 + k];
            if (c >= '0' && c <= '9') v[k] = c - '0';
            else if (c >= 'a' && c <= 'f') v[k] = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') v[k] = c - 'A' + 10;
            else return false;
        }
        out[i] = (uint8_t)(v[0] << 4 | v[1]);
    }
    return true;
}
bool ctEqual(const void* a, const void* b, size_t n) {
    const uint8_t* x = (const uint8_t*)a; const uint8_t* y = (const uint8_t*)b; uint8_t d = 0;
    for (size_t i = 0; i < n; i++) d |= x[i] ^ y[i];
    return d == 0;
}

// ============================================================ SHA-256
static inline uint32_t ror32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
std::string sha256Hex(const void* data, size_t n) {
    static const uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
    uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
    const uint8_t* p = (const uint8_t*)data;
    auto block = [&](const uint8_t* b) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)b[i*4] << 24 | (uint32_t)b[i*4+1] << 16 | (uint32_t)b[i*4+2] << 8 | b[i*4+3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = ror32(w[i-15],7) ^ ror32(w[i-15],18) ^ (w[i-15] >> 3);
            uint32_t s1 = ror32(w[i-2],17) ^ ror32(w[i-2],19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=h[0],b2=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = ror32(e,6) ^ ror32(e,11) ^ ror32(e,25), ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = ror32(a,2) ^ ror32(a,13) ^ ror32(a,22), mj = (a & b2) ^ (a & c) ^ (b2 & c);
            uint32_t t2 = S0 + mj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b2; b2 = a; a = t1 + t2;
        }
        h[0]+=a;h[1]+=b2;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
    };
    size_t full = n / 64;
    for (size_t i = 0; i < full; i++) block(p + i * 64);
    size_t rem = n - full * 64;
    std::vector<uint8_t> tail(p + full * 64, p + full * 64 + rem);
    tail.push_back(0x80);
    while ((tail.size() % 64) != 56) tail.push_back(0);
    uint64_t bits = (uint64_t)n * 8;
    for (int i = 7; i >= 0; i--) tail.push_back((uint8_t)(bits >> (i * 8)));
    for (size_t i = 0; i < tail.size(); i += 64) block(tail.data() + i);
    uint8_t out[32];
    for (int i = 0; i < 8; i++) { out[i*4]=(uint8_t)(h[i]>>24); out[i*4+1]=(uint8_t)(h[i]>>16); out[i*4+2]=(uint8_t)(h[i]>>8); out[i*4+3]=(uint8_t)h[i]; }
    return hexEncode(out, 32);
}

// ============================================================ SHA-512
static inline uint64_t ror64(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }
void sha512(const uint8_t* p, size_t n, uint8_t out[64]) {
    static const uint64_t K[80] = {
        0x428a2f98d728ae22ULL,0x7137449123ef65cdULL,0xb5c0fbcfec4d3b2fULL,0xe9b5dba58189dbbcULL,0x3956c25bf348b538ULL,0x59f111f1b605d019ULL,0x923f82a4af194f9bULL,0xab1c5ed5da6d8118ULL,
        0xd807aa98a3030242ULL,0x12835b0145706fbeULL,0x243185be4ee4b28cULL,0x550c7dc3d5ffb4e2ULL,0x72be5d74f27b896fULL,0x80deb1fe3b1696b1ULL,0x9bdc06a725c71235ULL,0xc19bf174cf692694ULL,
        0xe49b69c19ef14ad2ULL,0xefbe4786384f25e3ULL,0x0fc19dc68b8cd5b5ULL,0x240ca1cc77ac9c65ULL,0x2de92c6f592b0275ULL,0x4a7484aa6ea6e483ULL,0x5cb0a9dcbd41fbd4ULL,0x76f988da831153b5ULL,
        0x983e5152ee66dfabULL,0xa831c66d2db43210ULL,0xb00327c898fb213fULL,0xbf597fc7beef0ee4ULL,0xc6e00bf33da88fc2ULL,0xd5a79147930aa725ULL,0x06ca6351e003826fULL,0x142929670a0e6e70ULL,
        0x27b70a8546d22ffcULL,0x2e1b21385c26c926ULL,0x4d2c6dfc5ac42aedULL,0x53380d139d95b3dfULL,0x650a73548baf63deULL,0x766a0abb3c77b2a8ULL,0x81c2c92e47edaee6ULL,0x92722c851482353bULL,
        0xa2bfe8a14cf10364ULL,0xa81a664bbc423001ULL,0xc24b8b70d0f89791ULL,0xc76c51a30654be30ULL,0xd192e819d6ef5218ULL,0xd69906245565a910ULL,0xf40e35855771202aULL,0x106aa07032bbd1b8ULL,
        0x19a4c116b8d2d0c8ULL,0x1e376c085141ab53ULL,0x2748774cdf8eeb99ULL,0x34b0bcb5e19b48a8ULL,0x391c0cb3c5c95a63ULL,0x4ed8aa4ae3418acbULL,0x5b9cca4f7763e373ULL,0x682e6ff3d6b2b8a3ULL,
        0x748f82ee5defb2fcULL,0x78a5636f43172f60ULL,0x84c87814a1f0ab72ULL,0x8cc702081a6439ecULL,0x90befffa23631e28ULL,0xa4506cebde82bde9ULL,0xbef9a3f7b2c67915ULL,0xc67178f2e372532bULL,
        0xca273eceea26619cULL,0xd186b8c721c0c207ULL,0xeada7dd6cde0eb1eULL,0xf57d4f7fee6ed178ULL,0x06f067aa72176fbaULL,0x0a637dc5a2c898a6ULL,0x113f9804bef90daeULL,0x1b710b35131c471bULL,
        0x28db77f523047d84ULL,0x32caab7b40c72493ULL,0x3c9ebe0a15c9bebcULL,0x431d67c49c100d4cULL,0x4cc5d4becb3e42b6ULL,0x597f299cfc657e2aULL,0x5fcb6fab3ad6faecULL,0x6c44198c4a475817ULL };
    uint64_t h[8] = { 0x6a09e667f3bcc908ULL,0xbb67ae8584caa73bULL,0x3c6ef372fe94f82bULL,0xa54ff53a5f1d36f1ULL,0x510e527fade682d1ULL,0x9b05688c2b3e6c1fULL,0x1f83d9abfb41bd6bULL,0x5be0cd19137e2179ULL };
    std::vector<uint8_t> m(p, p + n);
    m.push_back(0x80);
    while ((m.size() % 128) != 112) m.push_back(0);
    for (int i = 0; i < 8; i++) m.push_back(0);
    uint64_t bits = (uint64_t)n * 8;
    for (int i = 7; i >= 0; i--) m.push_back((uint8_t)(bits >> (i * 8)));
    for (size_t off = 0; off < m.size(); off += 128) {
        uint64_t w[80]; const uint8_t* b = m.data() + off;
        for (int i = 0; i < 16; i++) { uint64_t v = 0; for (int k = 0; k < 8; k++) v = v << 8 | b[i*8+k]; w[i] = v; }
        for (int i = 16; i < 80; i++) {
            uint64_t s0 = ror64(w[i-15],1) ^ ror64(w[i-15],8) ^ (w[i-15] >> 7);
            uint64_t s1 = ror64(w[i-2],19) ^ ror64(w[i-2],61) ^ (w[i-2] >> 6);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint64_t a=h[0],b2=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for (int i = 0; i < 80; i++) {
            uint64_t S1 = ror64(e,14) ^ ror64(e,18) ^ ror64(e,41), ch = (e & f) ^ (~e & g);
            uint64_t t1 = hh + S1 + ch + K[i] + w[i];
            uint64_t S0 = ror64(a,28) ^ ror64(a,34) ^ ror64(a,39), mj = (a & b2) ^ (a & c) ^ (b2 & c);
            uint64_t t2 = S0 + mj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b2; b2 = a; a = t1 + t2;
        }
        h[0]+=a;h[1]+=b2;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
    }
    for (int i = 0; i < 8; i++) for (int k = 0; k < 8; k++) out[i*8+k] = (uint8_t)(h[i] >> (56 - 8*k));
}

// ============================================================ ed25519 (TweetNaCl derived, public domain)
namespace {
typedef int64_t gf[16];
const gf gf0 = {0}, gf1 = {1};
const gf D_ = {0x78a3,0x1359,0x4dca,0x75eb,0xd8ab,0x4141,0x0a4d,0x0070,0xe898,0x7779,0x4079,0x8cc7,0xfe73,0x2b6f,0x6cee,0x5203};
const gf D2_ = {0xf159,0x26b2,0x9b94,0xebd6,0xb156,0x8283,0x149a,0x00e0,0xd130,0xeef3,0x80f2,0x198e,0xfce7,0x56df,0xd9dc,0x2406};
const gf X_ = {0xd51a,0x8f25,0x2d60,0xc956,0xa7b2,0x9525,0xc760,0x692c,0xdc5c,0xfdd6,0xe231,0xc0a4,0x53fe,0xcd6e,0x36d3,0x2169};
const gf Y_ = {0x6658,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666};
const gf I_ = {0xa0b0,0x4a0e,0x1b27,0xc4ee,0xe478,0xad2f,0x1806,0x2f43,0xd7a7,0x3dfb,0x0099,0x2b4d,0xdf0b,0x4fc1,0x2480,0x2b83};
const uint64_t L_[32] = {0xed,0xd3,0xf5,0x5c,0x1a,0x63,0x12,0x58,0xd6,0x9c,0xf7,0xa2,0xde,0xf9,0xde,0x14,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0x10};

void set25519(gf r, const gf a) { for (int i = 0; i < 16; i++) r[i] = a[i]; }
void car25519(gf o) {
    for (int i = 0; i < 16; i++) {
        o[i] += (1LL << 16);
        int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c << 16;
    }
}
void sel25519(gf p, gf q, int b) {
    int64_t c = ~(int64_t)(b - 1);
    for (int i = 0; i < 16; i++) { int64_t t = c & (p[i] ^ q[i]); p[i] ^= t; q[i] ^= t; }
}
void pack25519(uint8_t* o, const gf n) {
    gf m, t; int64_t b;
    for (int i = 0; i < 16; i++) t[i] = n[i];
    car25519(t); car25519(t); car25519(t);
    for (int j = 0; j < 2; j++) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; i++) { m[i] = t[i] - 0xffff - ((m[i-1] >> 16) & 1); m[i-1] &= 0xffff; }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        b = (m[15] >> 16) & 1;
        m[14] &= 0xffff;
        sel25519(t, m, (int)(1 - b));
    }
    for (int i = 0; i < 16; i++) { o[2*i] = (uint8_t)(t[i] & 0xff); o[2*i+1] = (uint8_t)(t[i] >> 8); }
}
int neq25519(const gf a, const gf b) { uint8_t c[32], d[32]; pack25519(c, a); pack25519(d, b); return !ctEqual(c, d, 32); }
uint8_t par25519(const gf a) { uint8_t d[32]; pack25519(d, a); return d[0] & 1; }
void unpack25519(gf o, const uint8_t* n) { for (int i = 0; i < 16; i++) o[i] = n[2*i] + ((int64_t)n[2*i+1] << 8); o[15] &= 0x7fff; }
void A(gf o, const gf a, const gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] + b[i]; }
void Z(gf o, const gf a, const gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] - b[i]; }
void M(gf o, const gf a, const gf b) {
    int64_t t[31];
    for (int i = 0; i < 31; i++) t[i] = 0;
    for (int i = 0; i < 16; i++) for (int j = 0; j < 16; j++) t[i+j] += a[i] * b[j];
    for (int i = 0; i < 15; i++) t[i] += 38 * t[i+16];
    for (int i = 0; i < 16; i++) o[i] = t[i];
    car25519(o); car25519(o);
}
void S(gf o, const gf a) { M(o, a, a); }
void inv25519(gf o, const gf i) {
    gf c; for (int a = 0; a < 16; a++) c[a] = i[a];
    for (int a = 253; a >= 0; a--) { S(c, c); if (a != 2 && a != 4) M(c, c, i); }
    for (int a = 0; a < 16; a++) o[a] = c[a];
}
void pow2523(gf o, const gf i) {
    gf c; for (int a = 0; a < 16; a++) c[a] = i[a];
    for (int a = 250; a >= 0; a--) { S(c, c); if (a != 1) M(c, c, i); }
    for (int a = 0; a < 16; a++) o[a] = c[a];
}
void addp(gf p[4], gf q[4]) {
    gf a, b, c, d, t, e, f, g, h;
    Z(a, p[1], p[0]); Z(t, q[1], q[0]); M(a, a, t);
    A(b, p[0], p[1]); A(t, q[0], q[1]); M(b, b, t);
    M(c, p[3], q[3]); M(c, c, D2_);
    M(d, p[2], q[2]); A(d, d, d);
    Z(e, b, a); Z(f, d, c); A(g, d, c); A(h, b, a);
    M(p[0], e, f); M(p[1], h, g); M(p[2], g, f); M(p[3], e, h);
}
void cswap(gf p[4], gf q[4], uint8_t b) { for (int i = 0; i < 4; i++) sel25519(p[i], q[i], b); }
void packp(uint8_t* r, gf p[4]) {
    gf tx, ty, zi;
    inv25519(zi, p[2]); M(tx, p[0], zi); M(ty, p[1], zi);
    pack25519(r, ty); r[31] ^= par25519(tx) << 7;
}
void scalarmult(gf p[4], gf q[4], const uint8_t* s) {
    set25519(p[0], gf0); set25519(p[1], gf1); set25519(p[2], gf1); set25519(p[3], gf0);
    for (int i = 255; i >= 0; --i) {
        uint8_t b = (s[i/8] >> (i & 7)) & 1;
        cswap(p, q, b); addp(q, p); addp(p, p); cswap(p, q, b);
    }
}
void scalarbase(gf p[4], const uint8_t* s) {
    gf q[4];
    set25519(q[0], X_); set25519(q[1], Y_); set25519(q[2], gf1); M(q[3], X_, Y_);
    scalarmult(p, q, s);
}
void modL(uint8_t* r, int64_t x[64]) {
    int64_t carry; int i, j;
    for (i = 63; i >= 32; --i) {
        carry = 0;
        for (j = i - 32; j < i - 12; ++j) { x[j] += carry - 16 * x[i] * (int64_t)L_[j - (i - 32)]; carry = (x[j] + 128) >> 8; x[j] -= carry << 8; }
        x[j] += carry; x[i] = 0;
    }
    carry = 0;
    for (j = 0; j < 32; j++) { x[j] += carry - (x[31] >> 4) * (int64_t)L_[j]; carry = x[j] >> 8; x[j] &= 255; }
    for (j = 0; j < 32; j++) x[j] -= carry * (int64_t)L_[j];
    for (i = 0; i < 32; i++) { x[i+1] += x[i] >> 8; r[i] = (uint8_t)(x[i] & 255); }
}
void reduce(uint8_t r[64]) {
    int64_t x[64];
    for (int i = 0; i < 64; i++) x[i] = (int64_t)r[i];
    for (int i = 0; i < 64; i++) r[i] = 0;
    modL(r, x);
}
int unpackneg(gf r[4], const uint8_t p[32]) {
    gf t, chk, num, den, den2, den4, den6;
    set25519(r[2], gf1); unpack25519(r[1], p);
    S(num, r[1]); M(den, num, D_); Z(num, num, r[2]); A(den, r[2], den);
    S(den2, den); S(den4, den2); M(den6, den4, den2);
    M(t, den6, num); M(t, t, den);
    pow2523(t, t);
    M(t, t, num); M(t, t, den); M(t, t, den); M(r[0], t, den);
    S(chk, r[0]); M(chk, chk, den);
    if (neq25519(chk, num)) M(r[0], r[0], I_);
    S(chk, r[0]); M(chk, chk, den);
    if (neq25519(chk, num)) return -1;
    if (par25519(r[0]) == (p[31] >> 7)) Z(r[0], gf0, r[0]);
    M(r[3], r[0], r[1]);
    return 0;
}
} // anon

bool ed25519Verify(const uint8_t sig[64], const uint8_t* msg, size_t n, const uint8_t pk[32]) {
    {   // S must be < L (no malleable signatures)
        int lt = 0;
        for (int i = 31; i >= 0; i--) {
            if (sig[32 + i] < L_[i]) { lt = 1; break; }
            if (sig[32 + i] > L_[i]) { lt = 0; break; }
        }
        if (!lt) return false;
    }
    gf p[4], q[4]; uint8_t t[32], h[64];
    if (unpackneg(q, pk)) return false;
    std::vector<uint8_t> buf(n + 64);
    memcpy(buf.data(), sig, 32); memcpy(buf.data() + 32, pk, 32); if (n) memcpy(buf.data() + 64, msg, n);
    sha512(buf.data(), n + 64, h); reduce(h);
    scalarmult(p, q, h);
    scalarbase(q, sig + 32);
    addp(p, q);
    packp(t, p);
    return ctEqual(t, sig, 32);
}

#ifdef DD_WITH_SIGN
static void expandSeed(const uint8_t seed[32], uint8_t d[64]) {
    sha512(seed, 32, d); d[0] &= 248; d[31] &= 127; d[31] |= 64;
}
void ed25519PublicKey(const uint8_t seed[32], uint8_t pk[32]) {
    uint8_t d[64]; gf p[4];
    expandSeed(seed, d); scalarbase(p, d); packp(pk, p);
}
void ed25519Sign(const uint8_t seed[32], const uint8_t* msg, size_t n, uint8_t sig[64]) {
    uint8_t d[64], pk[32], r[64], h[64]; gf p[4];
    expandSeed(seed, d); scalarbase(p, d); packp(pk, p);
    std::vector<uint8_t> buf(n + 64);
    memcpy(buf.data(), d + 32, 32); if (n) memcpy(buf.data() + 32, msg, n);
    sha512(buf.data(), n + 32, r); reduce(r);
    scalarbase(p, r); packp(sig, p);
    memcpy(buf.data(), sig, 32); memcpy(buf.data() + 32, pk, 32); if (n) memcpy(buf.data() + 64, msg, n);
    sha512(buf.data(), n + 64, h); reduce(h);
    int64_t x[64];
    for (int i = 0; i < 64; i++) x[i] = 0;
    for (int i = 0; i < 32; i++) x[i] = (int64_t)r[i];
    for (int i = 0; i < 32; i++) for (int j = 0; j < 32; j++) x[i+j] += (int64_t)h[i] * (int64_t)d[j];
    modL(sig + 32, x);
}
#endif

// ============================================================ names / urls / text
static std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
bool isSafeFlatName(const std::string& n) {
    if (n.empty() || n.size() > 100) return false;
    for (unsigned char c : n) {
        if (c < 0x20 || c == 0x7f || c >= 0x80) return false;
        if (strchr("/\\:*?\"<>|", c)) return false;
    }
    if (n.find("..") != std::string::npos) return false;
    if (n.back() == '.' || n.back() == ' ' || n[0] == ' ' || n[0] == '.') return false;
    std::string base = lower(n.substr(0, n.find('.')));
    static const char* dev[] = { "con","prn","aux","nul","conin$","conout$" };
    for (auto d : dev) if (base == d) return false;
    if (base.size() == 4 && (base.compare(0, 3, "com") == 0 || base.compare(0, 3, "lpt") == 0) && base[3] >= '0' && base[3] <= '9') return false;
    return true;
}
bool isAllowedZipName(const std::string& name) {
    if (!isSafeFlatName(name)) return false;
    std::string l = lower(name);
    return l == "duskdial.asi" || l == "duskdial.ini" || l == "readme.md" || l == "license" || l == "notice.md";
}
bool urlHostAllowed(const std::string& url, const std::vector<std::string>& hosts, std::string* hostOut) {
    if (url.compare(0, 8, "https://") != 0) return false;
    size_t e = url.find_first_of("/?#", 8);
    std::string host = url.substr(8, e == std::string::npos ? std::string::npos : e - 8);
    if (host.empty() || host.find('@') != std::string::npos || host.find(':') != std::string::npos) return false;
    for (unsigned char c : host) if (!(isalnum(c) || c == '.' || c == '-')) return false;
    host = lower(host);
    for (auto& h : hosts) if (host == h) { if (hostOut) *hostOut = host; return true; }
    return false;
}
std::string sanitizeNotes(const std::string& s, size_t maxBytes, size_t maxLines) {
    std::string r; size_t lines = 1, i = 0;
    while (i < s.size() && r.size() < maxBytes) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) {
            i++;
            if (c == '\r') continue;
            if (c == '\n') { if (lines >= maxLines) break; lines++; r += '\n'; continue; }
            if (c == '\t') { r += ' '; continue; }
            if (c < 0x20 || c == 0x7f || c == '~' || c == '%') continue;   // '~' = game text tokens, '%' = never a format string
            r += (char)c; continue;
        }
        // strict UTF-8 decode; invalid sequences are dropped byte by byte
        size_t need = c >= 0xF0 && c <= 0xF4 ? 3 : c >= 0xE0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 99;
        if (need == 99 || i + need >= s.size()) { i++; continue; }
        uint32_t cp = need == 1 ? (c & 0x1F) : need == 2 ? (c & 0x0F) : (c & 0x07);
        bool ok = true;
        for (size_t k = 1; k <= need; k++) { unsigned char cc = (unsigned char)s[i + k]; if ((cc & 0xC0) != 0x80) { ok = false; break; } cp = cp << 6 | (cc & 0x3F); }
        if (!ok || (need == 2 && cp < 0x800) || (need == 3 && (cp < 0x10000 || cp > 0x10FFFF)) || (cp >= 0xD800 && cp < 0xE000)) { i++; continue; }
        const size_t len = need + 1;
        const bool bad = (cp >= 0x80 && cp <= 0x9F) || (cp >= 0x200B && cp <= 0x200F) || (cp >= 0x202A && cp <= 0x202E) ||
                         (cp >= 0x2060 && cp <= 0x206F) || cp == 0xFEFF || cp == 0x2028 || cp == 0x2029 || cp == 0xAD || cp == 0x061C || (cp >= 0xE000 && cp <= 0xF8FF) || (cp >= 0xFFF0 && cp <= 0xFFFF);
        i += len;
        if (bad) continue;
        if (r.size() + len > maxBytes) break;
        r.append(s, i - len, len);
    }
    return r;
}

// ============================================================ SHA256SUMS
bool parseSums(const std::string& text, Sums& out) {
    out = Sums();
    if (text.size() > 65536) return false;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        std::string line = text.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        pos = e == std::string::npos ? text.size() : e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        if (line[0] == '#') {
            size_t q = line.find('=');
            if (q == std::string::npos) continue;
            std::string k = lower(line.substr(1, q - 1)); while (!k.empty() && k[0] == ' ') k.erase(0, 1);
            std::string v = line.substr(q + 1);
            if (k == "expires") { char* end = nullptr; out.expires = _strtoi64(v.c_str(), &end, 10); if (v.empty() || *end || out.expires <= 0) return false; }
            else if (k == "disable_autoupdate") { if (v != "0" && v != "1") return false; out.disableAutoUpdate = v == "1"; }
            else if (k == "min_safe_version") { if (!parseVersion(v, out.minSafe)) return false; out.hasMinSafe = true; }
            else if (k == "blocked_versions") {
                size_t s2 = 0;
                while (s2 <= v.size()) { size_t c = v.find(',', s2); if (c == std::string::npos) c = v.size(); Ver bv; if (!parseVersion(v.substr(s2, c - s2), bv)) return false; out.blocked.push_back(bv); s2 = c + 1; }
            }
            continue;
        }
        if (line.size() < 67) return false;
        std::string hex = lower(line.substr(0, 64));
        uint8_t tmp[32];
        if (!hexDecode(hex, tmp, 32)) return false;
        size_t i = 64;
        if (line[i] != ' ') return false;
        while (i < line.size() && line[i] == ' ') i++;
        if (i < line.size() && line[i] == '*') i++;
        std::string name = line.substr(i);
        if (!isSafeFlatName(name)) return false;
        for (auto& f : out.files) if (f.first == name) return false;
        out.files.emplace_back(name, hex);
    }
    return true;
}
const std::string* sumsFind(const Sums& s, const std::string& name) {
    for (auto& f : s.files) if (f.first == name) return &f.second;
    return nullptr;
}

// ============================================================ JSON
const Json* Json::get(const char* key) const {
    if (type != Obj) return nullptr;
    for (auto& p : kv) if (p.first == key) return &p.second;
    return nullptr;
}
std::string Json::s(const char* key) const { const Json* j = get(key); return j && j->type == Str ? j->str : std::string(); }

namespace {
struct JP {
    const std::string& t; size_t i = 0; int nodes = 0;
    explicit JP(const std::string& s) : t(s) {}
    void ws() { while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r')) i++; }
    bool hex4(unsigned& v) {
        if (i + 4 > t.size()) return false;
        v = 0;
        for (int k = 0; k < 4; k++) {
            char h = t[i++]; v <<= 4;
            if (h >= '0' && h <= '9') v |= h - '0'; else if (h >= 'a' && h <= 'f') v |= h - 'a' + 10;
            else if (h >= 'A' && h <= 'F') v |= h - 'A' + 10; else return false;
        }
        return true;
    }
    bool str(std::string& o) {
        if (i >= t.size() || t[i] != '"') return false;
        i++;
        while (i < t.size()) {
            unsigned char c = (unsigned char)t[i++];
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (o.size() > 262144) return false;
            if (c != '\\') { o += (char)c; continue; }
            if (i >= t.size()) return false;
            char e = t[i++];
            switch (e) {
            case '"': o += '"'; break; case '\\': o += '\\'; break; case '/': o += '/'; break;
            case 'b': o += '\b'; break; case 'f': o += '\f'; break; case 'n': o += '\n'; break;
            case 'r': o += '\r'; break; case 't': o += '\t'; break;
            case 'u': {
                unsigned u; if (!hex4(u)) return false;
                if (u >= 0xD800 && u < 0xDC00) {
                    if (i + 2 > t.size() || t[i] != '\\' || t[i+1] != 'u') return false;
                    i += 2; unsigned lo; if (!hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
                    u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                } else if (u >= 0xDC00 && u < 0xE000) return false;
                if (u < 0x80) o += (char)u;
                else if (u < 0x800) { o += (char)(0xC0 | u >> 6); o += (char)(0x80 | (u & 63)); }
                else if (u < 0x10000) { o += (char)(0xE0 | u >> 12); o += (char)(0x80 | ((u >> 6) & 63)); o += (char)(0x80 | (u & 63)); }
                else { o += (char)(0xF0 | u >> 18); o += (char)(0x80 | ((u >> 12) & 63)); o += (char)(0x80 | ((u >> 6) & 63)); o += (char)(0x80 | (u & 63)); }
                break; }
            default: return false;
            }
        }
        return false;
    }
    bool val(Json& j, int depth) {
        if (depth > 16 || ++nodes > 5000) return false;
        ws(); if (i >= t.size()) return false;
        char c = t[i];
        if (c == '{') {
            i++; j.type = Json::Obj; ws();
            if (i < t.size() && t[i] == '}') { i++; return true; }
            for (;;) {
                ws(); std::string k; if (!str(k)) return false;
                for (auto& p : j.kv) if (p.first == k) return false;   // duplicate key
                ws(); if (i >= t.size() || t[i++] != ':') return false;
                Json v; if (!val(v, depth + 1)) return false;
                j.kv.emplace_back(std::move(k), std::move(v));
                ws(); if (i >= t.size()) return false;
                if (t[i] == ',') { i++; continue; }
                if (t[i] == '}') { i++; return true; }
                return false;
            }
        }
        if (c == '[') {
            i++; j.type = Json::Arr; ws();
            if (i < t.size() && t[i] == ']') { i++; return true; }
            for (;;) {
                Json v; if (!val(v, depth + 1)) return false;
                j.items.push_back(std::move(v));
                ws(); if (i >= t.size()) return false;
                if (t[i] == ',') { i++; continue; }
                if (t[i] == ']') { i++; return true; }
                return false;
            }
        }
        if (c == '"') { j.type = Json::Str; return str(j.str); }
        if (t.compare(i, 4, "true") == 0) { i += 4; j.type = Json::Bool; j.b = true; return true; }
        if (t.compare(i, 5, "false") == 0) { i += 5; j.type = Json::Bool; j.b = false; return true; }
        if (t.compare(i, 4, "null") == 0) { i += 4; j.type = Json::Null; return true; }
        if (c == '-' || isdigit((unsigned char)c)) {
            size_t st = i; if (t[i] == '-') i++;
            while (i < t.size() && (isdigit((unsigned char)t[i]) || strchr(".eE+-", t[i]))) i++;
            j.type = Json::Num; j.num = strtod(t.substr(st, i - st).c_str(), nullptr); return true;
        }
        return false;
    }
};
}
bool parseJson(const std::string& text, Json& out) {
    JP p(text); out = Json();
    if (!p.val(out, 0)) return false;
    p.ws();
    return p.i == text.size();
}

// ============================================================ CRC32 / inflate / zip
uint32_t crc32(const uint8_t* p, size_t n) {
    struct Tab { uint32_t t[256]; Tab() { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; } } };
    static const Tab tabs;   // C++11 thread-safe static init
    const uint32_t* tab = tabs.t;
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = tab[(c ^ p[i]) & 255] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

namespace {
// inflate after Mark Adler's puff algorithm, output bounded by outCap.
struct IS { const uint8_t* in; size_t inLen, inPos; uint32_t bitbuf; int bitcnt; uint8_t* out; size_t outCap, outPos; };
struct Huff { short count[16]; short symbol[288]; };
int bits(IS& s, int need) {
    long val = (long)s.bitbuf;
    while (s.bitcnt < need) {
        if (s.inPos >= s.inLen) return -1;
        val |= (long)s.in[s.inPos++] << s.bitcnt; s.bitcnt += 8;
    }
    s.bitbuf = (uint32_t)(val >> need); s.bitcnt -= need;
    return (int)(val & ((1L << need) - 1));
}
int decode(IS& s, const Huff& h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) {
        int b = bits(s, 1); if (b < 0) return -1;
        code |= b;
        int count = h.count[len];
        if (code - count < first) return h.symbol[index + (code - first)];
        index += count; first += count; first <<= 1; code <<= 1;
    }
    return -2;
}
int construct(Huff& h, const short* length, int n) {
    for (int l = 0; l <= 15; l++) h.count[l] = 0;
    for (int i = 0; i < n; i++) h.count[length[i]]++;
    if (h.count[0] == n) return 0;
    int left = 1;
    for (int l = 1; l <= 15; l++) { left <<= 1; left -= h.count[l]; if (left < 0) return left; }
    short offs[16]; offs[1] = 0;
    for (int l = 1; l < 15; l++) offs[l + 1] = (short)(offs[l] + h.count[l]);
    for (int i = 0; i < n; i++) if (length[i] != 0) h.symbol[offs[length[i]]++] = (short)i;
    return left;
}
int codes(IS& s, const Huff& lc, const Huff& dc) {
    static const short lens[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const short lext[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const short dists[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const short dext[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    for (;;) {
        int sym = decode(s, lc); if (sym < 0) return 1;
        if (sym < 256) { if (s.outPos >= s.outCap) return 2; s.out[s.outPos++] = (uint8_t)sym; }
        else if (sym == 256) return 0;
        else {
            sym -= 257; if (sym >= 29) return 3;
            int e = bits(s, lext[sym]); if (e < 0) return 1;
            int len = lens[sym] + e;
            int ds = decode(s, dc); if (ds < 0 || ds >= 30) return 3;
            e = bits(s, dext[ds]); if (e < 0) return 1;
            size_t dist = (size_t)dists[ds] + e;
            if (dist > s.outPos) return 4;
            if (s.outPos + len > s.outCap) return 2;
            for (int k = 0; k < len; k++) { s.out[s.outPos] = s.out[s.outPos - dist]; s.outPos++; }
        }
    }
}
struct FixedTables { Huff lc, dc; FixedTables() {
        short lengths[288]; int i;
        for (i = 0; i < 144; i++) lengths[i] = 8;
        for (; i < 256; i++) lengths[i] = 9;
        for (; i < 280; i++) lengths[i] = 7;
        for (; i < 288; i++) lengths[i] = 8;
        construct(lc, lengths, 288);
        for (i = 0; i < 30; i++) lengths[i] = 5;
        construct(dc, lengths, 30);
} };
int fixedBlock(IS& s) {
    static const FixedTables ft;   // thread-safe static init
    return codes(s, ft.lc, ft.dc);
}
int dynamicBlock(IS& s) {
    static const short order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    short lengths[320]; Huff lc, dc;
    int nlen = bits(s, 5), ndist = bits(s, 5), ncode = bits(s, 4);
    if (nlen < 0 || ndist < 0 || ncode < 0) return 1;
    nlen += 257; ndist += 1; ncode += 4;
    if (nlen > 286 || ndist > 30) return 3;
    int idx;
    for (idx = 0; idx < ncode; idx++) { int v = bits(s, 3); if (v < 0) return 1; lengths[order[idx]] = (short)v; }
    for (; idx < 19; idx++) lengths[order[idx]] = 0;
    if (construct(lc, lengths, 19) != 0) return 3;
    idx = 0;
    while (idx < nlen + ndist) {
        int sym = decode(s, lc); if (sym < 0) return 1;
        if (sym < 16) lengths[idx++] = (short)sym;
        else {
            int len = 0, rep;
            if (sym == 16) { if (idx == 0) return 3; len = lengths[idx - 1]; int b = bits(s, 2); if (b < 0) return 1; rep = 3 + b; }
            else if (sym == 17) { int b = bits(s, 3); if (b < 0) return 1; rep = 3 + b; }
            else { int b = bits(s, 7); if (b < 0) return 1; rep = 11 + b; }
            if (idx + rep > nlen + ndist) return 3;
            while (rep--) lengths[idx++] = (short)len;
        }
    }
    if (lengths[256] == 0) return 3;
    int err = construct(lc, lengths, nlen);
    if (err && (err < 0 || nlen - lc.count[0] != 1)) return 3;
    err = construct(dc, lengths + nlen, ndist);
    if (err && (err < 0 || ndist - dc.count[0] != 1)) return 3;
    return codes(s, lc, dc);
}
}
bool inflateRaw(const uint8_t* in, size_t n, uint8_t* out, size_t outCap, size_t& outLen) {
    IS s{ in, n, 0, 0, 0, out, outCap, 0 };
    int last;
    do {
        last = bits(s, 1); int type = bits(s, 2);
        if (last < 0 || type < 0) return false;
        int err;
        if (type == 0) {
            s.bitbuf = 0; s.bitcnt = 0;
            if (s.inPos + 4 > s.inLen) return false;
            unsigned len = s.in[s.inPos] | s.in[s.inPos + 1] << 8, nlen = s.in[s.inPos + 2] | s.in[s.inPos + 3] << 8;
            s.inPos += 4;
            if (len != (~nlen & 0xFFFF)) return false;
            if (s.inPos + len > s.inLen || s.outPos + len > s.outCap) return false;
            memcpy(s.out + s.outPos, s.in + s.inPos, len); s.inPos += len; s.outPos += len; err = 0;
        } else if (type == 1) err = fixedBlock(s);
        else if (type == 2) err = dynamicBlock(s);
        else return false;
        if (err) return false;
    } while (!last);
    outLen = s.outPos;
    return true;
}

namespace {
uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
}
bool zipExtract(const uint8_t* z, size_t n, const ZipLimits& lim, std::vector<ZipFile>& out, std::string& err) {
    out.clear();
    auto fail = [&](const char* m) { err = m; out.clear(); return false; };
    if (n < 22 || n > (size_t)0x7fffffff) return fail("zip too small");
    size_t eocd = std::string::npos;
    for (size_t k = 22; k <= n && k <= 22 + 64; k++) { size_t o = n - k; if (rd32(z + o) == 0x06054b50) { eocd = o; break; } }
    if (eocd == std::string::npos) return fail("no end of central directory");
    unsigned total = rd16(z + eocd + 10); uint32_t cdSize = rd32(z + eocd + 12), cdOff = rd32(z + eocd + 16);
    if (rd16(z + eocd + 4) != 0 || rd16(z + eocd + 6) != 0 || rd16(z + eocd + 8) != total) return fail("multi-disk zip");
    if (total == 0xFFFF || cdSize == 0xFFFFFFFFu || cdOff == 0xFFFFFFFFu) return fail("zip64 not supported");
    if (total == 0 || total > lim.maxEntries) return fail("bad entry count");
    if ((uint64_t)cdOff + cdSize > eocd) return fail("bad central directory");
    size_t p = cdOff; size_t sumTotal = 0;
    std::vector<std::string> seen;
    for (unsigned e = 0; e < total; e++) {
        if (p + 46 > (size_t)cdOff + cdSize || rd32(z + p) != 0x02014b50) return fail("bad central entry");
        unsigned flags = rd16(z + p + 8), method = rd16(z + p + 10);
        uint32_t crc = rd32(z + p + 16), csz = rd32(z + p + 20), usz = rd32(z + p + 24);
        unsigned nl = rd16(z + p + 28), xl = rd16(z + p + 30), cl = rd16(z + p + 32);
        uint32_t extAttr = rd32(z + p + 38), lho = rd32(z + p + 42);
        if (p + 46 + nl + xl + cl > (size_t)cdOff + cdSize) return fail("bad central entry length");
        std::string name((const char*)z + p + 46, nl);
        p += 46 + nl + xl + cl;
        if (flags & 1) return fail("encrypted entry");
        if (!name.empty() && name.back() == '/') return fail("directory entry");
        if (!isAllowedZipName(name)) return fail("entry name not allowed");
        if (((extAttr >> 16) & 0xF000) == 0xA000) return fail("symlink entry");
        std::string ln = lower(name);
        for (auto& s : seen) if (s == ln) return fail("duplicate entry");
        seen.push_back(ln);
        if (usz > lim.maxFile) return fail("entry too large");
        sumTotal += usz; if (sumTotal > lim.maxTotal) return fail("archive too large");
        if (method != 0 && method != 8) return fail("unsupported method");
        if (method == 0 && csz != usz) return fail("stored size mismatch");
        if (usz > (1u << 20) && csz > 0 && usz / csz > 200) return fail("suspicious compression ratio");
        if ((uint64_t)lho + 30 > cdOff) return fail("bad local offset");
        const uint8_t* lh = z + lho;
        if (rd32(lh) != 0x04034b50) return fail("bad local header");
        unsigned lnl = rd16(lh + 26), lxl = rd16(lh + 28);
        if ((uint64_t)lho + 30 + lnl + lxl + csz > cdOff) return fail("entry data out of range");
        if (lnl != nl || memcmp(lh + 30, name.data(), nl) != 0) return fail("local/central name mismatch");
        const uint8_t* data = lh + 30 + lnl + lxl;
        ZipFile f; f.name = name; f.data.resize(usz);
        if (method == 0) { if (usz) memcpy(f.data.data(), data, usz); }
        else {
            size_t got = 0;
            if (!inflateRaw(data, csz, f.data.data(), usz, got) || got != usz) return fail("inflate failed");
        }
        if (crc32(f.data.data(), f.data.size()) != crc) return fail("crc mismatch");
        out.push_back(std::move(f));
    }
    return true;
}

bool looksLikeX64Dll(const std::vector<uint8_t>& b) {
    if (b.size() < 0x200 || b[0] != 'M' || b[1] != 'Z') return false;
    uint32_t pe = rd32(b.data() + 0x3c);
    if ((uint64_t)pe + 24 > b.size() || memcmp(b.data() + pe, "PE\0\0", 4) != 0) return false;
    if (rd16(b.data() + pe + 4) != 0x8664) return false;
    return (rd16(b.data() + pe + 22) & 0x2000) != 0;   // IMAGE_FILE_DLL
}

} // namespace dd
