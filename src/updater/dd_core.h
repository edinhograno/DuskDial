// DuskDial updater, pure functions (no game, no network): unit-tested in plugin\test.
#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

namespace dd {

// ---- SemVer -----------------------------------------------------------------------------------
struct Ver { int major = 0, minor = 0, patch = 0; int beta = -1; };   // beta<0: stable release
// Accepts "1.2.3" or "1.2.3-beta.4", optionally with one leading 'v'. Numbers <= 999999, no leading zeros. false otherwise.
bool parseVersion(const std::string& s, Ver& out);
int  compareVersion(const Ver& a, const Ver& b);   // <0 a<b, 0 equal, >0 a>b. prerelease < release of same core.
std::string versionString(const Ver& v);

// ---- Hashes -----------------------------------------------------------------------------------
std::string sha256Hex(const void* data, size_t n);                // 64 lowercase hex
void sha512(const uint8_t* data, size_t n, uint8_t out[64]);
bool hexDecode(const std::string& hex, uint8_t* out, size_t n);   // exactly n bytes
std::string hexEncode(const uint8_t* p, size_t n);
bool ctEqual(const void* a, const void* b, size_t n);

// ---- ed25519 ----------------------------------------------------------------------------------
bool ed25519Verify(const uint8_t sig[64], const uint8_t* msg, size_t n, const uint8_t pk[32]);   // also rejects S >= L
#ifdef DD_WITH_SIGN   // tools and tests only, never in the shipped .asi
void ed25519PublicKey(const uint8_t seed[32], uint8_t pk[32]);
void ed25519Sign(const uint8_t seed[32], const uint8_t* msg, size_t n, uint8_t sig[64]);
#endif

// ---- Names / paths ----------------------------------------------------------------------------
// Zip-slip guard: flat, safe file name only (no dirs, "..", drive, ':', control chars, device names, trailing dot/space).
bool isSafeFlatName(const std::string& name);
// Fixed allowlist of names a release zip may contain (case-insensitive): DuskDial.asi DuskDial.ini README.md LICENSE NOTICE.md
bool isAllowedZipName(const std::string& name);
// Is URL https://HOST/... with HOST in the list (exact match, no userinfo, no port except none)? Returns host.
bool urlHostAllowed(const std::string& url, const std::vector<std::string>& hosts, std::string* hostOut = nullptr);
// Plain text for display: drops every '~' and '%', control chars, C1, bidi/zero-width/private-use, invalid UTF-8; max bytes and lines.
std::string sanitizeNotes(const std::string& s, size_t maxBytes, size_t maxLines = 60);

// ---- SHA256SUMS.txt ---------------------------------------------------------------------------
struct Sums {
    std::vector<std::pair<std::string, std::string>> files;   // name, hex
    int64_t expires = 0;                 // "# expires=<unix>"   0: none
    bool disableAutoUpdate = false;      // "# disable_autoupdate=1"
    Ver minSafe; bool hasMinSafe = false; // "# min_safe_version=X.Y.Z"
    std::vector<Ver> blocked;    // "# blocked_versions=1.0.1,1.0.2"
};
bool parseSums(const std::string& text, Sums& out);
const std::string* sumsFind(const Sums& s, const std::string& name);

// ---- Minimal bounded JSON (GitHub release objects) --------------------------------------------
struct Json {
    enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
    bool b = false; double num = 0; std::string str;
    std::vector<Json> items;                         // Arr
    std::vector<std::pair<std::string, Json>> kv;    // Obj
    const Json* get(const char* key) const;
    std::string s(const char* key) const;            // "" when missing/not string
};
// depth<=16, <=5000 nodes, strings <=64KB, duplicate keys rejected. false on any violation.
bool parseJson(const std::string& text, Json& out);

// ---- Zip (in memory) --------------------------------------------------------------------------
struct ZipFile { std::string name; std::vector<uint8_t> data; };
struct ZipLimits { size_t maxEntries = 64, maxTotal = 32u << 20, maxFile = 16u << 20; };
// Reads stored/deflate entries, verifies CRC32, rejects encrypted/zip64/dirs/unsafe or non-allowlisted names/duplicates
// (case-insensitive) and size bombs. false + err on any violation: nothing is partially returned.
bool zipExtract(const uint8_t* zip, size_t n, const ZipLimits& lim, std::vector<ZipFile>& out, std::string& err);
bool inflateRaw(const uint8_t* in, size_t n, uint8_t* out, size_t outCap, size_t& outLen);   // exposed for tests
uint32_t crc32(const uint8_t* p, size_t n);

// ---- PE sanity (never executed) ---------------------------------------------------------------
bool looksLikeX64Dll(const std::vector<uint8_t>& b);

} // namespace dd
