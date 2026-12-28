// DuskDial updater, HTTPS client on WinHTTP. Certificate validation is always on; hosts come from an allowlist.
#pragma once
#include <string>
#include <vector>
#include <atomic>
#include <functional>

namespace dd {
struct NetPolicy {
    std::vector<std::string> httpsHosts;   // exact host allowlist for https URLs
    std::string loopbackHost;              // "" in production. Tests only: "127.0.0.1" lets plain http://127.0.0.1:PORT through
    std::string userAgent;                 // "DuskDial/<ver>": the ONLY thing identifying us
    int connectMs = 15000, ioMs = 15000, totalMs = 120000, maxRedirects = 5;
};
struct HttpResult {
    int status = 0;                  // 0 = transport failure (see error)
    std::string error;
    std::string etag;
    long retryAfterSec = 0;          // Retry-After / x-ratelimit-reset delta, 0 if none
    bool rateLimited = false;        // 403/429 or x-ratelimit-remaining: 0
    std::string finalUrl;
    std::vector<unsigned char> body; // at most maxBytes
};
struct HttpRequest {
    std::string url;
    size_t maxBytes = 262144;
    std::string ifNoneMatch;         // optional
    std::string accept = "application/vnd.github+json";
    const std::atomic<bool>* cancel = nullptr;
    std::function<void(size_t got, size_t total)> progress;   // total 0 when unknown
};
// Follows at most maxRedirects redirects, each re-checked against the allowlist (https only). No credentials, no cookies, no auth.
HttpResult httpGet(const NetPolicy& pol, const HttpRequest& req);
bool urlAllowed(const NetPolicy& pol, const std::string& url);
}
