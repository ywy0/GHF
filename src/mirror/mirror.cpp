#include "mirror.h"
#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <cstdio>

static std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring result(len, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &result[0], len);
    return result;
}

// ─── mirror lists ───

const std::vector<MirrorInfo> cloneMirrors = {
    {"ghproxy.net",          "https://ghproxy.net/"},
    {"gh-proxy.com",         "https://gh-proxy.com/"},
    {"github.akams.cn",      "https://github.akams.cn/"},
};

const std::vector<const char*> webMirrors = {
    "https://github.akams.cn/",
};

// ─── URL building ───

std::string buildCloneUrl(const MirrorInfo& m, const std::string& repoPath) {
    return m.prefix + std::string("https://github.com/") + repoPath;
}

static std::string buildProbeUrl(const MirrorInfo& m, const std::string& repoPath) {
    // Probe the repo root (without .git) to check if mirror has it cached
    std::string path = repoPath;
    if (path.size() > 4 && path.substr(path.size() - 4) == ".git") {
        path = path.substr(0, path.size() - 4);
    }
    return m.prefix + std::string("https://github.com/") + path;
}

// ─── mirror probing ───

static int probeOne(const MirrorInfo& m, const std::string& repoPath) {
    std::string url = buildProbeUrl(m, repoPath);

    // Parse host + path from url
    // url format: https://host/path
    std::string hostStr, pathStr;
    size_t schemeEnd = url.find("://");
    if (schemeEnd == std::string::npos) return -1;
    size_t hostStart = schemeEnd + 3;
    size_t pathStart = url.find('/', hostStart);
    if (pathStart == std::string::npos) {
        hostStr = url.substr(hostStart);
        pathStr = "/";
    } else {
        hostStr = url.substr(hostStart, pathStart - hostStart);
        pathStr = url.substr(pathStart);
    }

    std::wstring host = utf8ToWide(hostStr);
    std::wstring path = utf8ToWide(pathStr);

    HINTERNET session = WinHttpOpen(L"GHF/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return -1;

    HINTERNET conn = WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!conn) { WinHttpCloseHandle(session); return -1; }

    HINTERNET req = WinHttpOpenRequest(conn, L"HEAD", path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!req) { WinHttpCloseHandle(conn); WinHttpCloseHandle(session); return -1; }

    DWORD timeout = 5000;
    WinHttpSetOption(req, WINHTTP_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    WinHttpSetOption(req, WINHTTP_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));
    WinHttpSetOption(req, WINHTTP_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));

    DWORD start = GetTickCount();
    BOOL ok = WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                  WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (!ok) { WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session); return -1; }

    ok = WinHttpReceiveResponse(req, nullptr);
    if (!ok) { WinHttpCloseHandle(req); WinHttpCloseHandle(conn); WinHttpCloseHandle(session); return -1; }

    DWORD statusCode = 0;
    DWORD size = sizeof(statusCode);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &size, WINHTTP_NO_HEADER_INDEX);

    DWORD elapsed = GetTickCount() - start;
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);

    if (statusCode >= 200 && statusCode < 400) return (int)elapsed;
    return -1;
}

std::vector<MirrorResult> probeMirrors(const std::string& repoPath) {
    std::vector<MirrorResult> results;

    for (const auto& m : cloneMirrors) {
        int latency = probeOne(m, repoPath);
        if (latency >= 0) {
            results.push_back({&m, buildCloneUrl(m, repoPath), latency});
        }
    }

    std::sort(results.begin(), results.end(),
              [](const MirrorResult& a, const MirrorResult& b) { return a.latencyMs < b.latencyMs; });

    return results;
}
