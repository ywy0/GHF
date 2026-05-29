#include "doh_resolver.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <sstream>

static std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring result(len, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &result[0], len);
    return result;
}

static std::string httpGet(const std::wstring& host, const std::wstring& path) {
    HINTERNET session = WinHttpOpen(L"GHF/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return {};

    HINTERNET conn = WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!conn) { WinHttpCloseHandle(session); return {}; }

    HINTERNET req = WinHttpOpenRequest(conn, L"GET", path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!req) { WinHttpCloseHandle(conn); WinHttpCloseHandle(session); return {}; }

    // Set 5-second timeouts so blocked hosts fail fast
    DWORD timeout = 5000;
    WinHttpSetOption(req, WINHTTP_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    WinHttpSetOption(req, WINHTTP_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));
    WinHttpSetOption(req, WINHTTP_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));

    std::string result;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, nullptr)) {

        DWORD bytesRead = 0;
        char buf[4096];
        while (WinHttpReadData(req, buf, sizeof(buf), &bytesRead)) {
            if (bytesRead == 0) break;
            result.append(buf, bytesRead);
        }
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return result;
}

static std::vector<std::string> dohResolve(const std::wstring& host, const std::string& domain) {
    std::vector<std::string> ips;
    std::string path = "/resolve?name=" + domain + "&type=A";
    std::string resp = httpGet(host, utf8ToWide(path));

    const char* pat = "\"data\":\"";
    size_t pos = 0;
    while ((pos = resp.find(pat, pos)) != std::string::npos) {
        pos += strlen(pat);
        size_t end = resp.find('"', pos);
        if (end != std::string::npos) {
            std::string ip = resp.substr(pos, end - pos);
            int a, b, c, d;
            if (sscanf(ip.c_str(), "%d.%d.%d.%d", &a, &b, &c, &d) == 4) {
                ips.push_back(ip);
            }
        }
    }
    return ips;
}

std::vector<std::string> resolveDomain(const std::string& domain) {
    // Try Alibaba DNS first, then DNSPod, then system DNS
    auto ips = dohResolve(L"dns.aliyuncs.com", domain);
    if (ips.empty()) {
        ips = dohResolve(L"doh.pub", domain);
    }
    // Fallback: use system DNS (getaddrinfo)
    if (ips.empty()) {
        struct addrinfo hints = {}, *result = nullptr;
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        int ret = getaddrinfo(domain.c_str(), nullptr, &hints, &result);
        if (ret == 0 && result) {
            for (auto* rp = result; rp; rp = rp->ai_next) {
                char ipStr[INET_ADDRSTRLEN] = {};
                auto* addr = (struct sockaddr_in*)rp->ai_addr;
                inet_ntop(AF_INET, &addr->sin_addr, ipStr, sizeof(ipStr));
                ips.push_back(ipStr);
            }
            freeaddrinfo(result);
        }
    }
    return ips;
}

std::string pickBestIp(const std::vector<std::string>& ips, int port) {
    if (ips.empty()) return {};

    // Simple TCP connect test — pick the first one that connects fast
    int bestTime = 99999;
    std::string bestIp;

    for (const auto& ip : ips) {
        SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (sock == INVALID_SOCKET) continue;

        // Non-blocking connect
        u_long mode = 1;
        ioctlsocket(sock, FIONBIO, &mode);

        sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_port = htons((u_short)port);
        inet_pton(AF_INET, ip.c_str(), &addr.sin_addr);

        DWORD start = GetTickCount();
        connect(sock, (sockaddr*)&addr, sizeof(addr));

        // Wait with short timeout (2 seconds)
        fd_set wset;
        FD_ZERO(&wset);
        FD_SET(sock, &wset);
        timeval tv = {2, 0};
        if (select(0, nullptr, &wset, nullptr, &tv) > 0) {
            DWORD elapsed = GetTickCount() - start;
            if (elapsed < (DWORD)bestTime) {
                bestTime = elapsed;
                bestIp = ip;
            }
        }

        closesocket(sock);
        if (bestTime < 200) break; // Good enough
    }

    return bestIp.empty() ? ips[0] : bestIp;
}
