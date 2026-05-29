#include "sni_proxy.h"
#include "tls_hello.h"
#include "tunnel.h"
#include "../utils/doh_resolver.h"
#include "../utils/config.h"
#include <windows.h>
#include <ws2tcpip.h>
#include <fstream>
#include <thread>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <algorithm>

SniProxy::SniProxy(const std::string& listenAddr, int port)
    : listenSocket_(INVALID_SOCKET)
    , listenAddr_(listenAddr)
    , port_(port)
    , running_(false)
{}

SniProxy::~SniProxy() {
    stop();
}

void SniProxy::stop() {
    running_ = false;
    if (listenSocket_ != INVALID_SOCKET) {
        closesocket(listenSocket_);
        listenSocket_ = INVALID_SOCKET;
    }
}

void SniProxy::run() {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);

    listenSocket_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSocket_ == INVALID_SOCKET) {
        fprintf(stderr, "Failed to create listening socket. Error: %d\n", WSAGetLastError());
        WSACleanup();
        return;
    }

    // Allow address reuse
    int reuse = 1;
    setsockopt(listenSocket_, SOL_SOCKET, SO_REUSEADDR, (char*)&reuse, sizeof(reuse));

    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons((u_short)port_);
    inet_pton(AF_INET, listenAddr_.c_str(), &addr.sin_addr);

    if (bind(listenSocket_, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
        fprintf(stderr, "Failed to bind to %s:%d. Error: %d\n",
                listenAddr_.c_str(), port_, WSAGetLastError());
        closesocket(listenSocket_);
        listenSocket_ = INVALID_SOCKET;
        WSACleanup();
        return;
    }

    if (listen(listenSocket_, SOMAXCONN) == SOCKET_ERROR) {
        fprintf(stderr, "Failed to listen. Error: %d\n", WSAGetLastError());
        closesocket(listenSocket_);
        listenSocket_ = INVALID_SOCKET;
        WSACleanup();
        return;
    }

    printf("GHF SNI proxy listening on %s:%d\n", listenAddr_.c_str(), port_);
    running_ = true;

    while (running_) {
        sockaddr_in clientAddr = {};
        socklen_t clientLen = sizeof(clientAddr);
        SOCKET client = accept(listenSocket_, (sockaddr*)&clientAddr, &clientLen);

        if (client == INVALID_SOCKET) {
            if (!running_) break;
            continue;
        }

        // Handle each connection in a new thread
        std::thread([this](SOCKET client) {
            struct Closer { SOCKET s; ~Closer() { closesocket(s); } } closer{client};

            // Set recv timeout
            int timeout = 5000;
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (char*)&timeout, sizeof(timeout));

            // Peek at initial data to parse TLS ClientHello
            std::vector<uint8_t> peekBuf(4096);
            int n = recv(client, (char*)peekBuf.data(), (int)peekBuf.size(), MSG_PEEK);
            if (n <= 0) return;

            peekBuf.resize(n);
            std::string sni = parseSni(peekBuf);

            if (sni.empty()) {
                // Not TLS with SNI — pass through to original destination
                // For now, just close; we can't determine the real destination
                return;
            }

            // Check if it's a GitHub domain
            bool isGh = (sni.find("github") != std::string::npos ||
                         sni.find("githubusercontent.com") != std::string::npos ||
                         sni.find("fastly.net") != std::string::npos);
            (void)isGh; // We handle all SNI domains

            // Resolve real IP using DoH
            auto ips = resolveDomain(sni);
            if (ips.empty()) {
                fprintf(stderr, "GHF: failed to resolve %s\n", sni.c_str());
                return;
            }

            std::string realIp = pickBestIp(ips, 443);
            printf("GHF: %s -> %s\n", sni.c_str(), realIp.c_str());

            // Connect to real destination
            SOCKET remote = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (remote == INVALID_SOCKET) return;

            sockaddr_in remoteAddr = {};
            remoteAddr.sin_family = AF_INET;
            remoteAddr.sin_port = htons(443);
            inet_pton(AF_INET, realIp.c_str(), &remoteAddr.sin_addr);

            // Set send timeout
            setsockopt(remote, SOL_SOCKET, SO_SNDTIMEO, (char*)&timeout, sizeof(timeout));

            if (connect(remote, (sockaddr*)&remoteAddr, sizeof(remoteAddr)) == SOCKET_ERROR) {
                fprintf(stderr, "GHF: failed to connect to %s:443\n", realIp.c_str());
                closesocket(remote);
                return;
            }

            // Bidirectional forward
            tunnel(client, remote);
            closesocket(remote);
        }, client).detach();
    }

    WSACleanup();
}

// Background process management

std::string SniProxy::pidFilePath() {
    const char* appData = getenv("APPDATA");
    if (!appData) return {};
    std::string dir = std::string(appData) + "\\GHF";
    CreateDirectoryA(dir.c_str(), nullptr);
    return dir + "\\ghf-proxy.pid";
}

void SniProxy::startBackground(const std::string& listenAddr, int port) {
    if (isRunning()) {
        printf("Proxy is already running (PID: %d)\n", getPid());
        return;
    }

    // Launch ourselves with a special flag
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);

    std::string args = "proxy --daemon --listen " + listenAddr + " --port " + std::to_string(port);
    std::wstring wargs(args.begin(), args.end());

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};

    if (!CreateProcessW(exe, wargs.data(), nullptr, nullptr,
                        FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        fprintf(stderr, "Failed to start proxy process. Error: %lu\n", GetLastError());
        return;
    }

    // Write PID file
    std::string pidPath = pidFilePath();
    if (!pidPath.empty()) {
        std::ofstream f(pidPath);
        f << pi.dwProcessId;
    }

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    printf("GHF SNI proxy started (PID: %lu) on %s:%d\n",
           pi.dwProcessId, listenAddr.c_str(), port);
}

void SniProxy::stopBackground() {
    int pid = getPid();
    if (pid <= 0) {
        printf("No running proxy found.\n");
        return;
    }

    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, (DWORD)pid);
    if (!h) {
        fprintf(stderr, "Failed to open process %d. Error: %lu\n", pid, GetLastError());
        // Clean up stale PID file
        DeleteFileA(pidFilePath().c_str());
        return;
    }

    if (TerminateProcess(h, 0)) {
        printf("GHF SNI proxy stopped (PID: %d)\n", pid);
        DeleteFileA(pidFilePath().c_str());
    } else {
        fprintf(stderr, "Failed to terminate process %d\n", pid);
    }
    CloseHandle(h);
}

bool SniProxy::isRunning() {
    int pid = getPid();
    if (pid <= 0) return false;

    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, (DWORD)pid);
    if (!h) {
        // Clean up stale PID file
        DeleteFileA(pidFilePath().c_str());
        return false;
    }

    DWORD exitCode = 0;
    GetExitCodeProcess(h, &exitCode);
    CloseHandle(h);

    return exitCode == STILL_ACTIVE;
}

int SniProxy::getPid() {
    std::ifstream f(pidFilePath());
    if (!f.is_open()) return -1;
    int pid = -1;
    f >> pid;
    return pid;
}
