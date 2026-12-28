#include "dd_updater.h"
#include "dd_core.h"
#include "dd_update_config.h"
#include <windows.h>
#include <bcrypt.h>
#include <atomic>
#include <mutex>
#include <ctime>
#include <map>
#include <algorithm>

namespace dd {
namespace {

constexpr size_t kMaxApiJson = 256 * 1024, kMaxSums = 64 * 1024, kMaxZip = 16u << 20, kNotesBytes = 2048;

struct G {
    std::mutex m;
    UConfig cfg;
    bool inited = false;
    UStatus st;
    std::atomic<bool> cancel{ false };
    std::atomic<int> busy{ 0 };
    ULONGLONG initTick = 0;
    bool autoDone = false;
    int64_t lastStartedCheck = 0;       // for manual rate limit
    int64_t nextAutoAt = 0;             // after failures
    std::string etag, etagChannel;      // in-memory only
    std::string cachedLatestTag;        // release the etag belongs to
    bool dismissedThisRun = false;
    std::string releaseTag;             // tag of the Available release ("v1.2.3")
} g;

// ---------------------------------------------------------------- helpers
std::wstring W(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n); return w;
}
std::string U8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr); return s;
}
int64_t nowSec() { return g.cfg.now ? g.cfg.now() : (int64_t)time(nullptr); }
std::wstring dirW() { std::wstring d = W(g.cfg.installDir); while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back(); return d; }
std::wstring pathIn(const wchar_t* name) { return dirW() + L"\\" + name; }
std::wstring iniPath() { return pathIn(L"DuskDial.ini"); }
std::wstring updDir() { return pathIn(L"DuskDial.update"); }
std::wstring stateFile() { return updDir() + L"\\state.txt"; }
std::wstring backupDir() { return pathIn(L"DuskDial.backup"); }
std::wstring targetPath() { return pathIn(W(g.cfg.pluginFile).c_str()); }

void setState(UState s, const std::string& err = "") {
    std::lock_guard<std::mutex> l(g.m);
    g.st.state = s; g.st.error = err;
    g.st.badge = s == UState::Available || s == UState::ReadyRestart;
}
void fail(const std::string& why, bool wasCheck, bool isAuto) {
    std::lock_guard<std::mutex> l(g.m);
    g.st.state = UState::Failed; g.st.error = why; g.st.errorWasCheck = wasCheck; g.st.auto_ = isAuto; g.st.badge = false;
}

// ---- state file (UTF-8 key=value, atomic replace) ----
typedef std::map<std::string, std::string> KV;
KV loadState() {
    KV kv;
    HANDLE h = CreateFileW(stateFile().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return kv;
    std::string s; char buf[4096]; DWORD n; size_t total = 0;
    while (ReadFile(h, buf, sizeof buf, &n, nullptr) && n && total < 65536) { s.append(buf, n); total += n; }
    CloseHandle(h);
    size_t pos = 0;
    while (pos < s.size()) {
        size_t e = s.find('\n', pos); if (e == std::string::npos) e = s.size();
        std::string line = s.substr(pos, e - pos); pos = e + 1;
        size_t q = line.find('='); if (q == std::string::npos || q == 0) continue;
        kv[line.substr(0, q)] = line.substr(q + 1);
    }
    return kv;
}
void saveState(const KV& kv) {
    CreateDirectoryW(updDir().c_str(), nullptr);
    std::string s; for (auto& p : kv) { std::string v = p.second; for (auto& c : v) if (c == '\n' || c == '\r') c = ' '; s += p.first + "=" + v + "\n"; }
    std::wstring tmp = stateFile() + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w; WriteFile(h, s.data(), (DWORD)s.size(), &w, nullptr); CloseHandle(h);
    MoveFileExW(tmp.c_str(), stateFile().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
std::string packNotes(const std::string& n) { std::string r; for (char c : n) r += c == '\n' ? '~' : c; return r; }       // '~' never survives sanitizeNotes
std::string unpackNotes(const std::string& n) { std::string r; for (char c : n) r += c == '~' ? '\n' : c; return r; }

// ---- ini toggles (ASCII values) ----
bool iniCheckEnabled() { return GetPrivateProfileIntW(L"Update", L"check", 1, iniPath().c_str()) != 0; }
bool iniBeta() { wchar_t b[32] = {}; GetPrivateProfileStringW(L"Update", L"channel", L"stable", b, 32, iniPath().c_str()); return _wcsicmp(b, L"beta") == 0; }

bool placeholderRepo() { return g.cfg.owner.empty() || g.cfg.repo.empty() || g.cfg.owner.find('<') != std::string::npos || g.cfg.repo.find('<') != std::string::npos; }

bool randomHex(std::string& out) {
    uint8_t r[8]; if (BCryptGenRandom(nullptr, r, sizeof r, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return false;
    out = hexEncode(r, 8); return true;
}

// scan DuskDial.backup\DuskDial-X.Y.Z.asi, highest version below current
bool findBackup(std::wstring& pathOut, std::string& verOut) {
    Ver cur; if (!parseVersion(g.cfg.version, cur)) return false;
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((backupDir() + L"\\DuskDial-*.asi.bak").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool found = false; Ver best;
    do {
        if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        std::string n = U8(fd.cFileName);
        if (n.size() < 20 || n.compare(0, 9, "DuskDial-") != 0 || n.compare(n.size() - 8, 8, ".asi.bak") != 0) continue;
        Ver v; if (!parseVersion(n.substr(9, n.size() - 17), v) || v.beta >= 0 || compareVersion(v, cur) >= 0) continue;
        if (!found || compareVersion(v, best) > 0) { best = v; found = true; pathOut = backupDir() + L"\\" + fd.cFileName; verOut = versionString(v); }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}
void cleanOldN() {   // numbered leftovers DuskDial.asi.old.NNNN from swaps where .old was still busy
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((targetPath() + L".old.*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((dirW() + L"\\" + fd.cFileName).c_str()); } while (FindNextFileW(h, &fd));
    FindClose(h);
}
void refreshRollback() { std::wstring p; std::string v; bool b = findBackup(p, v); std::lock_guard<std::mutex> l(g.m); g.st.canRollback = b; }

std::string fetchText(const std::string& url, size_t cap, std::vector<unsigned char>& out, int p0, int p1, std::string& err) {
    HttpRequest rq; rq.url = url; rq.maxBytes = cap; rq.accept = "application/octet-stream"; rq.cancel = &g.cancel;
    rq.progress = [&](size_t got, size_t total) {
        if (total) { std::lock_guard<std::mutex> l(g.m); g.st.progress = p0 + (int)((p1 - p0) * (double)got / (double)total); }
    };
    HttpResult r = httpGet(g.cfg.net, rq);
    if (r.status != 200) { err = r.status ? "server answered " + std::to_string(r.status) : r.error; return ""; }
    out = std::move(r.body);
    return "ok";
}

// Write bytes to a new file and KEEP the handle open (share read+delete only), so nothing can modify it before the move.
HANDLE writeLocked(const std::wstring& path, const std::vector<uint8_t>& data, std::string& err) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = "cannot create staging file"; return h; }
    DWORD w = 0; size_t off = 0;
    while (off < data.size()) { DWORD chunk = (DWORD)std::min<size_t>(data.size() - off, 1u << 20); if (!WriteFile(h, data.data() + off, chunk, &w, nullptr) || !w) { err = "write failed (disk full?)"; CloseHandle(h); DeleteFileW(path.c_str()); return INVALID_HANDLE_VALUE; } off += w; }
    FlushFileBuffers(h);
    // read back through the same handle and compare hash
    SetFilePointer(h, 0, nullptr, FILE_BEGIN);
    std::vector<uint8_t> back(data.size()); off = 0;
    while (off < back.size()) { DWORD r = 0; if (!ReadFile(h, back.data() + off, (DWORD)std::min<size_t>(back.size() - off, 1u << 20), &r, nullptr) || !r) break; off += r; }
    if (off != data.size() || sha256Hex(back.data(), back.size()) != sha256Hex(data.data(), data.size())) { err = "staged file differs from verified bytes"; CloseHandle(h); DeleteFileW(path.c_str()); return INVALID_HANDLE_VALUE; }
    return h;
}

// rename-swap of the (possibly loaded) plugin: target -> target.old, staged -> target. Restores on failure.
bool swapIn(const std::wstring& staged, std::string& err) {
    const std::wstring tgt = targetPath(), old = tgt + L".old";
    const bool had = GetFileAttributesW(tgt.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (had) {
        DeleteFileW(old.c_str());   // stale .old of an earlier update (may fail if it is still loaded: then use a numbered name)
        std::wstring useOld = old;
        if (GetFileAttributesW(old.c_str()) != INVALID_FILE_ATTRIBUTES) useOld = old + L"." + std::to_wstring(GetTickCount64() % 100000);
        if (!MoveFileExW(tgt.c_str(), useOld.c_str(), MOVEFILE_WRITE_THROUGH)) { err = "cannot rename the current plugin (folder not writable or file locked)"; return false; }
        if (!MoveFileExW(staged.c_str(), tgt.c_str(), MOVEFILE_WRITE_THROUGH)) {
            MoveFileExW(useOld.c_str(), tgt.c_str(), MOVEFILE_WRITE_THROUGH);   // put the old one back
            err = "cannot place the new plugin; previous version restored"; return false;
        }
        return true;
    }
    if (!MoveFileExW(staged.c_str(), tgt.c_str(), MOVEFILE_WRITE_THROUGH)) { err = "cannot place the new plugin"; return false; }
    return true;
}

std::vector<uint8_t> readAll(const std::wstring& p, size_t cap) {
    std::vector<uint8_t> d; HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return d;
    uint8_t buf[65536]; DWORD n;
    while (ReadFile(h, buf, sizeof buf, &n, nullptr) && n) { d.insert(d.end(), buf, buf + n); if (d.size() > cap) { d.clear(); break; } }
    CloseHandle(h); return d;
}
// hash of the backup is kept in state.txt so rollback can prove the bytes are the ones we saved
bool recordBackupHash(const std::wstring& src, const std::wstring& bk, std::string&) {
    auto a = readAll(src, 16u << 20), b = readAll(bk, 16u << 20);
    if (a.empty() || a != b) return false;
    KV kv = loadState(); kv["bk_" + U8(bk.substr(bk.rfind(L'\\') + 1))] = sha256Hex(b.data(), b.size()); saveState(kv); return true;
}
// Common tail of install and rollback: stage bytes, back up current, swap, record.
bool stageAndSwap(const std::vector<uint8_t>& asi, const std::string& newVer, bool isRollback, std::string& err) {
    if (!looksLikeX64Dll(asi)) { err = "downloaded plugin is not a 64-bit DLL"; return false; }
    CreateDirectoryW(updDir().c_str(), nullptr);
    std::string rnd; if (!randomHex(rnd)) { err = "no random source"; return false; }
    const std::wstring stage = updDir() + L"\\" + W(rnd);
    if (!CreateDirectoryW(stage.c_str(), nullptr)) { err = "cannot create staging folder"; return false; }
    const std::wstring staged = stage + L"\\" + W(g.cfg.pluginFile) + L".new";
    HANDLE h = writeLocked(staged, asi, err);
    if (h == INVALID_HANDLE_VALUE) { RemoveDirectoryW(stage.c_str()); return false; }
    // backup the running version first (so Rollback works)
    CreateDirectoryW(backupDir().c_str(), nullptr);
    const std::wstring tgt = targetPath();
    if (GetFileAttributesW(tgt.c_str()) != INVALID_FILE_ATTRIBUTES) {
        std::wstring bk = backupDir() + L"\\DuskDial-" + W(g.cfg.version) + L".asi.bak";
        std::string bkErr;
        if (!CopyFileW(tgt.c_str(), bk.c_str(), FALSE) || !recordBackupHash(tgt, bk, bkErr)) { err = "cannot back up the current version"; CloseHandle(h); DeleteFileW(staged.c_str()); RemoveDirectoryW(stage.c_str()); return false; }
    }
    bool ok = swapIn(staged, err);
    CloseHandle(h);
    if (ok) {   // what is on disk now must be the verified bytes
        auto now = readAll(tgt, 16u << 20);
        if (now != asi) {
            ok = false; err = "installed file differs from verified bytes; restoring";
            const std::wstring old = tgt + L".old";
            DeleteFileW(tgt.c_str()); MoveFileExW(old.c_str(), tgt.c_str(), MOVEFILE_WRITE_THROUGH);
        }
    }
    DeleteFileW(staged.c_str()); RemoveDirectoryW(stage.c_str());
    if (!ok) return false;
    KV kv = loadState();
    if (isRollback) { kv.erase("pend_version"); kv.erase("pend_prev"); }
    else { kv["pend_version"] = newVer; kv["pend_prev"] = g.cfg.version; }
    saveState(kv);
    return true;
}

// ---------------------------------------------------------------- workers
struct Release { Ver ver; std::string tag, body; bool ok = false; };

bool pickRelease(const Json& j, bool beta, Release& out) {
    auto consider = [&](const Json& r) {
        if (r.type != Json::Obj) return;
        const Json* d = r.get("draft"); if (d && d->type == Json::Bool && d->b) return;
        Ver v; std::string tag = r.s("tag_name");
        if (tag.empty() || tag[0] != 'v' || !parseVersion(tag, v)) return;
        if (versionString(v) != tag.substr(1)) return;
        if (v.beta >= 0 && !beta) return;
        const Json* pr = r.get("prerelease");
        if (pr && pr->type == Json::Bool && pr->b && v.beta < 0) return;
        if (!out.ok || compareVersion(v, out.ver) > 0) { out.ver = v; out.tag = tag; out.body = r.s("body"); out.ok = true; }
    };
    if (j.type == Json::Obj) consider(j);
    else if (j.type == Json::Arr) for (auto& r : j.items) consider(r);
    return out.ok;
}

void doCheck(bool manual) {
    const bool beta = iniBeta();
    { std::lock_guard<std::mutex> l(g.m); g.st.state = UState::Checking; g.st.error.clear(); g.st.beta = beta; g.st.auto_ = !manual; g.st.errorWasCheck = false; }
    std::string url = g.cfg.apiBase + "/repos/" + g.cfg.owner + "/" + g.cfg.repo + (beta ? "/releases?per_page=10" : "/releases/latest");
    HttpRequest rq; rq.url = url; rq.maxBytes = kMaxApiJson; rq.cancel = &g.cancel;
    const std::string chan = beta ? "beta" : "stable";
    { std::lock_guard<std::mutex> l(g.m); if (!g.etag.empty() && g.etagChannel == chan) rq.ifNoneMatch = g.etag; }
    HttpResult r = httpGet(g.cfg.net, rq);
    KV kv = loadState();
    if (r.status == 200 && r.rateLimited) { kv["backoff_until"] = std::to_string(nowSec() + std::max<int64_t>(r.retryAfterSec, g.cfg.backoffSec)); saveState(kv); }   // answer is fine, but slow down
    if (r.status != 200 && (r.rateLimited || r.status == 403 || r.status == 429)) {
        int64_t wait = std::max<int64_t>(r.retryAfterSec, g.cfg.backoffSec);
        kv["backoff_until"] = std::to_string(nowSec() + wait); saveState(kv);
        fail("GitHub rate limit: will retry later", true, !manual); return;
    }
    bool haveCache; { std::lock_guard<std::mutex> l(g.m); haveCache = !g.cachedLatestTag.empty(); }
    if (r.status == 304 && haveCache) {
        kv["lastcheck"] = std::to_string(nowSec()); saveState(kv);
        std::lock_guard<std::mutex> l(g.m); g.st.lastCheck = nowSec();
        g.st.state = g.st.latest.empty() ? UState::UpToDate : UState::Available; g.st.badge = g.st.state == UState::Available; return;
    }
    if (r.status == 404 && !beta) {   // repository has no release yet
        kv["lastcheck"] = std::to_string(nowSec()); kv.erase("latest"); kv.erase("notes"); saveState(kv);
        std::lock_guard<std::mutex> l(g.m); g.st.state = UState::UpToDate; g.st.latest.clear(); g.st.notes.clear(); g.st.lastCheck = nowSec(); g.st.badge = false; return;
    }
    if (r.status != 200) { fail(r.status ? "GitHub answered " + std::to_string(r.status) : r.error, true, !manual); return; }
    Json j; std::string text(r.body.begin(), r.body.end());
    Release rel;
    if (!parseJson(text, j) || !pickRelease(j, beta, rel)) {
        // no release yet / unusable answer: treat as up to date, not an error
        kv["lastcheck"] = std::to_string(nowSec()); kv.erase("latest"); kv.erase("notes"); saveState(kv);
        std::lock_guard<std::mutex> l(g.m); g.st.state = UState::UpToDate; g.st.latest.clear(); g.st.notes.clear(); g.st.lastCheck = nowSec(); g.st.badge = false; return;
    }
    Ver cur; parseVersion(g.cfg.version, cur);
    kv["lastcheck"] = std::to_string(nowSec());
    std::lock_guard<std::mutex> l(g.m);
    g.etag = r.etag; g.etagChannel = chan; g.cachedLatestTag = rel.tag;
    g.st.lastCheck = nowSec();
    if (compareVersion(rel.ver, cur) > 0) {
        g.st.state = UState::Available; g.st.latest = versionString(rel.ver); g.releaseTag = rel.tag;
        g.st.notes = sanitizeNotes(rel.body, kNotesBytes);
        g.st.badge = true;
        g.st.toast = !g.dismissedThisRun && kv["dismissed"] != g.st.latest;
        kv["latest"] = g.st.latest; kv["notes"] = packNotes(g.st.notes);
    } else {
        g.st.state = UState::UpToDate; g.st.latest = versionString(rel.ver); g.st.notes.clear(); g.st.badge = false; g.st.toast = false;
        kv.erase("latest"); kv.erase("notes");
    }
    saveState(kv);
}

void doInstall() {
    std::string tag, latest; { std::lock_guard<std::mutex> l(g.m); tag = g.releaseTag; latest = g.st.latest; g.st.progress = 0; g.st.state = UState::Downloading; g.st.error.clear(); g.st.toast = false; }
    Ver rv, cur;
    if (tag.empty() || !parseVersion(tag, rv) || !parseVersion(g.cfg.version, cur)) { fail("no release selected", false, false); return; }
    if (compareVersion(rv, cur) <= 0) { fail("refusing to install a version that is not newer", false, false); return; }
    if (g.cfg.pubkeys.empty()) { fail("update signing key is not configured in this build: install is disabled", false, false); return; }
    const std::string zipName = std::string(DD_ASSET_PREFIX) + versionString(rv) + ".zip";
    const std::string base = g.cfg.downloadBase + "/" + g.cfg.owner + "/" + g.cfg.repo + "/releases/download/" + tag + "/";
    std::string err; std::vector<unsigned char> sumsB, sigB, zipB;
    if (fetchText(base + "SHA256SUMS.txt", kMaxSums, sumsB, 0, 2, err).empty()) { fail("SHA256SUMS.txt: " + err, false, false); return; }
    if (fetchText(base + "SHA256SUMS.txt.sig", 64, sigB, 2, 4, err).empty()) { fail("signature file: " + err, false, false); return; }
    if (sigB.size() != 64) { fail("signature file has the wrong size", false, false); return; }
    bool sigOk = false;
    for (auto& k : g.cfg.pubkeys) if (ed25519Verify(sigB.data(), sumsB.data(), sumsB.size(), k.data())) { sigOk = true; break; }
    if (!sigOk) { fail("signature check FAILED: update refused", false, false); return; }
    Sums sums; std::string sumsText(sumsB.begin(), sumsB.end());
    if (!parseSums(sumsText, sums)) { fail("SHA256SUMS.txt is malformed", false, false); return; }
    if (sums.disableAutoUpdate) { fail("the publisher has paused updates", false, false); return; }
    if (sums.expires && nowSec() > sums.expires) { fail("release manifest expired", false, false); return; }
    for (auto& b : sums.blocked) if (compareVersion(b, rv) == 0) { fail("this version was withdrawn by the publisher", false, false); return; }
    const std::string* want = sumsFind(sums, zipName);
    if (!want) { fail("zip is not listed in the signed manifest", false, false); return; }
    if (fetchText(base + zipName, kMaxZip, zipB, 4, 96, err).empty()) { fail("download: " + err, false, false); return; }
    { std::lock_guard<std::mutex> l(g.m); g.st.state = UState::Verifying; g.st.progress = 97; }
    if (g.cancel) { fail("cancelled", false, false); return; }
    if (sha256Hex(zipB.data(), zipB.size()) != *want) { fail("SHA-256 mismatch: update refused", false, false); return; }
    std::vector<ZipFile> files; ZipLimits lim; lim.maxFile = 8u << 20;
    if (!zipExtract(zipB.data(), zipB.size(), lim, files, err)) { fail("zip rejected: " + err, false, false); return; }
    const ZipFile* asi = nullptr; const ZipFile* ini = nullptr;
    for (auto& f : files) { std::string n = f.name; for (auto& c : n) c = (char)tolower((unsigned char)c); if (n == "duskdial.asi") asi = &f; else if (n == "duskdial.ini") ini = &f; }
    if (!asi) { fail("zip has no DuskDial.asi", false, false); return; }
    if (g.cancel) { fail("cancelled", false, false); return; }
    // the same in-memory bytes that were hashed are the ones written
    if (!stageAndSwap(asi->data, versionString(rv), false, err)) { fail(err, false, false); return; }
    if (ini) {   // defaults for reference only; the user's DuskDial.ini is never touched
        std::wstring p = pathIn(L"DuskDial.default.ini"), t = p + L".tmp";
        HANDLE h = CreateFileW(t.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(h, ini->data.data(), (DWORD)ini->data.size(), &w, nullptr); CloseHandle(h); MoveFileExW(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING); }
    }
    refreshRollback();
    { std::lock_guard<std::mutex> l(g.m); g.st.state = UState::ReadyRestart; g.st.progress = 100; g.st.badge = true; }
}

void doRollback() {
    std::wstring p; std::string ver;
    { std::lock_guard<std::mutex> l(g.m); g.st.state = UState::Verifying; g.st.progress = 0; g.st.error.clear(); }
    if (!findBackup(p, ver)) { fail("no backup to roll back to", false, false); return; }
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { fail("cannot read the backup", false, false); return; }
    std::vector<uint8_t> data; uint8_t buf[65536]; DWORD n;
    while (ReadFile(h, buf, sizeof buf, &n, nullptr) && n) { data.insert(data.end(), buf, buf + n); if (data.size() > (16u << 20)) break; }
    CloseHandle(h);
    {   // the backup must still be exactly what we saved
        KV kv = loadState(); auto it = kv.find("bk_" + U8(p.substr(p.rfind(L'\\') + 1)));
        if (it == kv.end() || it->second != sha256Hex(data.data(), data.size())) { fail("backup integrity check failed: not restoring", false, false); return; }
    }
    std::string err;
    if (!stageAndSwap(data, ver, true, err)) { fail(err, false, false); return; }
    refreshRollback();
    { std::lock_guard<std::mutex> l(g.m); g.st.state = UState::RolledBack; g.st.badge = false; g.st.latest = ver; }
}

struct Job { int kind; bool manual; HMODULE pin; };   // 0 check, 1 install, 2 rollback
DWORD WINAPI workerMain(LPVOID p) {
    Job* job = (Job*)p; Job j = *job; delete job;
    try {
        if (j.kind == 0) doCheck(j.manual); else if (j.kind == 1) doInstall(); else doRollback();
    } catch (...) { fail("internal error", j.kind == 0, !j.manual); }
    g.busy = 0;
    if (j.pin) FreeLibraryAndExitThread(j.pin, 0);   // drop the pin taken in start(); the DLL may unload now
    return 0;
}
} // anon
namespace {
bool start(int kind, bool manual) {
    int exp = 0;
    if (!g.busy.compare_exchange_strong(exp, 1)) return false;
    g.cancel = false;
    HMODULE pin = nullptr;
    if (g.cfg.hmodule) {   // +1 reference on this module: it cannot unload while the worker runs
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)&workerMain, &pin)) { g.busy = 0; return false; }
    }
    HANDLE t = CreateThread(nullptr, 0, workerMain, new Job{ kind, manual, pin }, 0, nullptr);
    if (!t) { if (pin) FreeLibrary(pin); g.busy = 0; return false; }
    CloseHandle(t);
    return true;
}
} // anon

// ---------------------------------------------------------------- public API
UConfig defaultConfig(void* hmodule, const std::string& installDir) {
    UConfig c;
    c.owner = DD_REPO_OWNER; c.repo = DD_REPO_NAME; c.version = DD_VERSION; c.installDir = installDir; c.hmodule = hmodule;
    c.net.httpsHosts = { "api.github.com", "github.com", "objects.githubusercontent.com", "release-assets.githubusercontent.com" };
    c.net.userAgent = std::string("DuskDial/") + DD_VERSION;
    const char* keys[] = { DD_PUBKEY_0, DD_PUBKEY_1 };
    for (auto k : keys) { std::array<uint8_t, 32> a{}; bool zero = true; if (hexDecode(k, a.data(), 32)) for (auto b : a) if (b) zero = false; if (!zero) c.pubkeys.push_back(a); }
    return c;
}
void resetForTests() { g.cancel = true; waitIdle(5000); g.cancel = false; g.inited = false; g.st = UStatus(); g.etag.clear(); g.cachedLatestTag.clear(); g.autoDone = false; g.nextAutoAt = 0; g.lastStartedCheck = 0; g.dismissedThisRun = false; g.releaseTag.clear(); }
void init(const UConfig& cfg) {
    g.cfg = cfg; g.inited = true; g.initTick = GetTickCount64();
    Ver v; if (!parseVersion(cfg.version, v)) { g.st.state = UState::Disabled; g.st.error = "bad local version"; return; }
    g.st = UStatus(); g.st.current = cfg.version;
    g.st.checkEnabled = iniCheckEnabled(); g.st.beta = iniBeta();
    KV kv = loadState();
    // boot-ok marker: the new build is the one running -> the old file may go
    auto pv = kv.find("pend_version");
    if (pv != kv.end()) {
        Ver p;
        if (pv->second == cfg.version) { DeleteFileW((targetPath() + L".old").c_str()); cleanOldN(); kv.erase("pend_version"); kv.erase("pend_prev"); saveState(kv); }
        else if (parseVersion(pv->second, p) && compareVersion(p, v) > 0) { g.st.state = UState::ReadyRestart; g.st.latest = pv->second; g.st.badge = true; }
        else { kv.erase("pend_version"); kv.erase("pend_prev"); saveState(kv); }
    }
    if (g.st.state != UState::ReadyRestart) {
        auto lt = kv.find("latest"); Ver lv;
        if (lt != kv.end() && parseVersion(lt->second, lv) && compareVersion(lv, v) > 0) {
            g.st.state = UState::Available; g.st.latest = lt->second; g.st.notes = sanitizeNotes(unpackNotes(kv["notes"]), kNotesBytes);
            g.releaseTag = "v" + lt->second; g.st.badge = true; g.st.toast = kv["dismissed"] != lt->second;
        }
    }
    { auto lc = kv.find("lastcheck"); if (lc != kv.end()) g.st.lastCheck = _atoi64(lc->second.c_str()); }
    if (placeholderRepo()) { g.st.state = UState::Disabled; g.st.error = "repository not configured"; g.st.checkEnabled = false; }
    else if (GetFileAttributesW(targetPath().c_str()) == INVALID_FILE_ATTRIBUTES) {   // ViceHook runs a COPY of the .asi: installDir must be the real mods folder
        g.st.state = UState::Disabled; g.st.error = "plugin folder not found: updates disabled"; g.st.checkEnabled = false;
    }
    else if (!g.st.checkEnabled) { g.st.state = UState::Disabled; }
    refreshRollback();
}
void shutdown() { g.cancel = true; }
void tick() {
    if (!g.inited || g.autoDone) return;
    if (GetTickCount64() - g.initTick < g.cfg.startDelayMs) return;
    g.autoDone = true;
    if (placeholderRepo() || !iniCheckEnabled()) return;
    KV kv = loadState();
    int64_t last = kv.count("lastcheck") ? _atoi64(kv["lastcheck"].c_str()) : 0;
    int64_t until = kv.count("backoff_until") ? _atoi64(kv["backoff_until"].c_str()) : 0;
    const int64_t n = nowSec();
    if (n < until || (last && n - last < g.cfg.autoIntervalSec && last <= n)) return;
    { std::lock_guard<std::mutex> l(g.m); g.lastStartedCheck = n; }
    start(0, false);
}
UStatus status() {
    std::lock_guard<std::mutex> l(g.m);
    UStatus s = g.st;
    s.checkEnabled = s.state != UState::Disabled || iniCheckEnabled();
    s.canInstall = s.state == UState::Available && !g.cfg.pubkeys.empty();
    const bool idle = g.busy == 0;
    s.canCheckNow = idle && s.state != UState::Disabled && s.state != UState::Downloading && s.state != UState::Verifying && (nowSec() - g.lastStartedCheck >= g.cfg.manualMinSec);
    return s;
}
bool checkNow() {
    if (!g.inited || placeholderRepo() || !iniCheckEnabled()) return false;
    const int64_t n = nowSec();
    { std::lock_guard<std::mutex> l(g.m); if (n - g.lastStartedCheck < g.cfg.manualMinSec) return false; }
    if (!start(0, true)) return false;
    { std::lock_guard<std::mutex> l(g.m); g.lastStartedCheck = n; }
    return true;
}
bool installNow() {
    { std::lock_guard<std::mutex> l(g.m); if (g.st.state != UState::Available) return false; }
    return start(1, true);
}
bool rollback() { std::wstring p; std::string v; if (!g.inited || !findBackup(p, v)) return false; return start(2, true); }
void dismissToast() {
    std::string lv;
    { std::lock_guard<std::mutex> l(g.m); g.st.toast = false; g.dismissedThisRun = true; lv = g.st.latest; }
    if (lv.empty()) return;
    KV kv = loadState(); kv["dismissed"] = lv; saveState(kv);
}
void setCheckEnabled(bool on) {
    WritePrivateProfileStringW(L"Update", L"check", on ? L"1" : L"0", iniPath().c_str());
    std::lock_guard<std::mutex> l(g.m); g.st.checkEnabled = on;
    if (!on) { g.st.state = UState::Disabled; g.st.badge = false; g.st.toast = false; }
    else if (g.st.state == UState::Disabled && !placeholderRepo()) g.st.state = UState::Idle;
}
void setBeta(bool on) { WritePrivateProfileStringW(L"Update", L"channel", on ? L"beta" : L"stable", iniPath().c_str()); std::lock_guard<std::mutex> l(g.m); g.st.beta = on; g.etag.clear(); }
bool reloadPlugins() {
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll"); if (!vh) return false;
    typedef void (*Fn)(); Fn f = (Fn)GetProcAddress(vh, "pluginsReload"); if (!f) return false;
    f(); return true;
}
bool waitIdle(unsigned ms) { ULONGLONG t0 = GetTickCount64(); while (g.busy.load() && GetTickCount64() - t0 < ms) Sleep(5); return g.busy.load() == 0; }

} // namespace dd
