#include "dd_net.h"
#include "dd_core.h"
#include <windows.h>
#include <winhttp.h>
#include <cstdlib>
#include <ctime>

namespace dd {
static std::wstring widen(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n); return w;
}
static std::string narrow(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr); return s;
}
bool urlAllowed(const NetPolicy& pol, const std::string& url) {
    if (urlHostAllowed(url, pol.httpsHosts)) return true;
#ifdef DD_TEST_NET   // plain-http loopback exists only in the test build, never in the shipped .asi
    if (!pol.loopbackHost.empty() && url.compare(0, 7, "http://") == 0) {
        std::string pre = "http://" + pol.loopbackHost;
        if (url.compare(0, pre.size(), pre) == 0 && (url.size() == pre.size() || url[pre.size()] == ':' || url[pre.size()] == '/')) return true;
    }
#endif
    return false;
}
static std::wstring queryHeader(HINTERNET req, DWORD level, LPCWSTR name = WINHTTP_HEADER_NAME_BY_INDEX) {
    DWORD len = 0;
    WinHttpQueryHeaders(req, level, name, WINHTTP_NO_OUTPUT_BUFFER, &len, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || len == 0 || len > 8192) return L"";
    std::wstring w(len / sizeof(wchar_t), L'\0');
    if (!WinHttpQueryHeaders(req, level, name, &w[0], &len, WINHTTP_NO_HEADER_INDEX)) return L"";
    w.resize(len / sizeof(wchar_t));
    while (!w.empty() && w.back() == L'\0') w.pop_back();
    return w;
}

HttpResult httpGet(const NetPolicy& pol, const HttpRequest& rq) {
    HttpResult R;
    const ULONGLONG t0 = GetTickCount64();
    std::string url = rq.url;
    HINTERNET ses = WinHttpOpen(widen(pol.userAgent).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { R.error = "network unavailable"; return R; }
    WinHttpSetTimeouts(ses, 5000, pol.connectMs, pol.ioMs, pol.ioMs);
    DWORD protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | 0x2000 /*TLS 1.3*/;
    WinHttpSetOption(ses, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof protos);
    DWORD pol2 = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;   // we follow redirects ourselves, re-checking every hop
    DWORD offFeat[] = { WINHTTP_DISABLE_REDIRECTS, WINHTTP_DISABLE_COOKIES, WINHTTP_DISABLE_AUTHENTICATION };
    bool setOk = WinHttpSetOption(ses, WINHTTP_OPTION_REDIRECT_POLICY, &pol2, sizeof pol2) != FALSE;
    for (DWORD f : offFeat) WinHttpSetOption(ses, WINHTTP_OPTION_DISABLE_FEATURE, &f, sizeof f);
    if (!setOk) { WinHttpCloseHandle(ses); R.error = "cannot disable automatic redirects"; return R; }

    for (int hop = 0; hop <= pol.maxRedirects; hop++) {
        R.status = 0;
        if (!urlAllowed(pol, url)) { R.error = "host not allowed"; break; }
        if (rq.cancel && *rq.cancel) { R.error = "cancelled"; break; }
        std::wstring wurl = widen(url);
        URL_COMPONENTS uc = {}; uc.dwStructSize = sizeof uc;
        wchar_t host[256], path[2048], extra[1024];
        uc.lpszHostName = host; uc.dwHostNameLength = 256; uc.lpszUrlPath = path; uc.dwUrlPathLength = 2048;
        uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 1024;
        if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) { R.error = "bad url"; break; }
        const bool secure = uc.nScheme == INTERNET_SCHEME_HTTPS;
        std::wstring fullPath = std::wstring(path, uc.dwUrlPathLength) + std::wstring(extra, uc.dwExtraInfoLength);
        HINTERNET con = WinHttpConnect(ses, std::wstring(host, uc.dwHostNameLength).c_str(), uc.nPort, 0);
        if (!con) { R.error = "connect failed"; break; }
        HINTERNET req = WinHttpOpenRequest(con, L"GET", fullPath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
        if (!req) { WinHttpCloseHandle(con); R.error = "request failed"; break; }
        std::wstring hdr = L"Accept: " + widen(rq.accept) + L"\r\nX-GitHub-Api-Version: 2022-11-28\r\n";
        if (!rq.ifNoneMatch.empty() && hop == 0) hdr += L"If-None-Match: " + widen(rq.ifNoneMatch) + L"\r\n";
        bool ok = WinHttpSendRequest(req, hdr.c_str(), (DWORD)-1, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(req, nullptr);
        if (!ok) {
            DWORD e = GetLastError();
            R.error = (e == ERROR_WINHTTP_SECURE_FAILURE || e == ERROR_WINHTTP_SECURE_CERT_CN_INVALID || e == ERROR_WINHTTP_SECURE_INVALID_CA || e == ERROR_WINHTTP_SECURE_CERT_DATE_INVALID)
                ? "TLS certificate rejected" : (e == ERROR_WINHTTP_TIMEOUT ? "timeout" : "offline or unreachable");
            WinHttpCloseHandle(req); WinHttpCloseHandle(con); break;
        }
        DWORD status = 0, sl = sizeof status;
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sl, WINHTTP_NO_HEADER_INDEX);
        if (status >= 300 && status < 400 && status != 304) {
            std::string loc = narrow(queryHeader(req, WINHTTP_QUERY_LOCATION));
            WinHttpCloseHandle(req); WinHttpCloseHandle(con);
            if (loc.empty()) { R.error = "redirect without location"; break; }
            if (loc.compare(0, 4, "http") != 0) { R.error = "relative redirect refused"; break; }
            url = loc;
            if (hop == pol.maxRedirects) R.error = "too many redirects";
            continue;
        }
        R.status = (int)status; R.finalUrl = url;
        R.etag = narrow(queryHeader(req, WINHTTP_QUERY_ETAG));
        {
            std::string rem = narrow(queryHeader(req, WINHTTP_QUERY_CUSTOM, L"x-ratelimit-remaining"));
            std::string ra = narrow(queryHeader(req, WINHTTP_QUERY_RETRY_AFTER));
            std::string rst = narrow(queryHeader(req, WINHTTP_QUERY_CUSTOM, L"x-ratelimit-reset"));
            if (status == 429 || (status == 403 && (rem == "0" || !ra.empty()))) R.rateLimited = true;
            if (rem == "0") R.rateLimited = true;
            if (!ra.empty()) R.retryAfterSec = atol(ra.c_str());
            else if (!rst.empty()) { long long d = atoll(rst.c_str()) - (long long)time(nullptr); if (d > 0 && d < 7 * 86400) R.retryAfterSec = (long)d; }
        }
        size_t total = 0; bool bad = false;
        {
            std::string cl = narrow(queryHeader(req, WINHTTP_QUERY_CONTENT_LENGTH));
            if (!cl.empty()) { total = (size_t)_strtoui64(cl.c_str(), nullptr, 10); if (total > rq.maxBytes) { R.error = "response too large"; bad = true; } }
        }
        if (status == 200 && !bad) {
            for (;;) {
                if (rq.cancel && *rq.cancel) { R.error = "cancelled"; bad = true; break; }
                if (GetTickCount64() - t0 > (ULONGLONG)pol.totalMs) { R.error = "timeout"; bad = true; break; }
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(req, &avail)) { R.error = "read failed"; bad = true; break; }
                if (avail == 0) break;
                if (R.body.size() + avail > rq.maxBytes) { R.error = "response too large"; bad = true; break; }
                size_t at = R.body.size(); R.body.resize(at + avail);
                DWORD got = 0;
                if (!WinHttpReadData(req, R.body.data() + at, avail, &got)) { R.error = "read failed"; bad = true; break; }
                R.body.resize(at + got);
                if (rq.progress) rq.progress(R.body.size(), total);
            }
            if (!bad && total && R.body.size() != total) { R.error = "incomplete download"; bad = true; }
        }
        WinHttpCloseHandle(req); WinHttpCloseHandle(con);
        if (bad) { R.status = 0; R.body.clear(); }
        WinHttpCloseHandle(ses);
        return R;
    }
    WinHttpCloseHandle(ses);
    if (R.error.empty()) R.error = "failed";
    R.status = 0; return R;
}
}
