#include "utils/admin.h"
#include "utils/config.h"
#include "proxy/sni_proxy.h"   // winsock2.h before windows.h (in encoding.h)
#include "utils/doh_resolver.h"
#include "utils/encoding.h"
#include "hosts/hosts_file.h"
#include "hosts/github_domains.h"
#include "mirror/mirror.h"
#include "gui/tray_app.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static void printUsage() {
    printf(
        "GHF — GitHubFaster — speed up GitHub access\n\n"
        "USAGE:\n"
        "  ghf hosts show           Show GHF-managed hosts entries\n"
        "  ghf hosts update         Resolve GitHub IPs and write to hosts (admin)\n"
        "  ghf hosts remove         Remove GHF entries from hosts (admin)\n"
        "  ghf hosts open           Open hosts file in Notepad\n"
        "  ghf hosts backup         Backup current hosts file\n"
        "\n"
        "  ghf proxy start          Start SNI proxy daemon (admin)\n"
        "  ghf proxy stop           Stop SNI proxy daemon\n"
        "  ghf proxy status         Check proxy status\n"
        "\n"
        "  ghf config show          Show current configuration\n"
        "  ghf config set <k> <v>   Set a config value\n"
        "\n"
        "  ghf ip resolve <domain>  Resolve domain via DoH\n"
        "  ghf ip test              Test connectivity to GitHub domains\n"
        "\n"
        "  ghf clone <user/repo>    Clone a GitHub repo via fastest mirror\n"
        "  ghf browse <user/repo>   Open a GitHub repo in web mirror\n"
        "\n"
        "  ghf help                 Show this help\n"
    );
}

// ─── hosts commands ───

static int cmdHostsShow() {
    HostsFile hf;
    auto entries = hf.getGhfEntries();

    if (entries.empty()) {
        printf("No GHF entries in hosts file.\n");
        return 0;
    }

    printf("GHF-managed hosts entries:\n\n");
    for (const auto& e : entries) {
        printf("  %-18s %s\n", e.ip.c_str(), e.hostname.c_str());
    }
    return 0;
}

static int cmdHostsUpdate() {
    if (!isAdmin()) {
        printf("Hosts update requires administrator privileges. Elevating...\n");
        return elevateToAdmin() ? 0 : 1;
    }

    printf("Resolving GitHub domain IPs...\n\n");
    HostsFile hf;

    std::vector<HostsEntry> entries;
    const auto& domains = getGitHubDomains();

    for (const auto& d : domains) {
        printf("  %-35s ", d.domain.c_str());
        fflush(stdout);

        auto ips = resolveDomain(d.domain);
        if (ips.empty()) {
            printf("FAILED (no IPs)\n");
            continue;
        }

        std::string best = pickBestIp(ips, 443);
        printf("-> %s", best.c_str());

        if (ips.size() > 1) {
            printf("  (%zu IPs total)", ips.size());
        }
        printf("\n");

        entries.push_back({best, d.domain});
    }

    if (entries.empty()) {
        fprintf(stderr, "\nNo IPs resolved. Check your network.\n");
        return 1;
    }

    hf.writeGhfEntries(entries);
    printf("\nWrote %zu entries to %s\n", entries.size(), HostsFile::path().c_str());
    printf("Backup saved to %%APPDATA%%\\GHF\\backups\\\n");
    return 0;
}

static int cmdHostsOpen() {
    std::string p = HostsFile::path();
    std::wstring wp = widen(p);
    ShellExecuteW(nullptr, L"open", L"notepad.exe", wp.c_str(), nullptr, SW_SHOW);
    printf("Opening %s\n", p.c_str());
    return 0;
}

static int cmdHostsRemove() {
    if (!isAdmin()) {
        printf("Hosts modification requires administrator privileges. Elevating...\n");
        return elevateToAdmin() ? 0 : 1;
    }

    HostsFile hf;
    auto entries = hf.getGhfEntries();
    if (entries.empty()) {
        printf("No GHF entries to remove.\n");
        return 0;
    }

    hf.removeGhfEntries();
    printf("Removed %zu GHF entries from hosts file.\n", entries.size());
    return 0;
}

static int cmdHostsBackup() {
    HostsFile hf;
    hf.backup();
    printf("Hosts file backed up to %%APPDATA%%\\GHF\\backups\\\n");
    return 0;
}

// ─── proxy commands ───

static int cmdProxyStart(int argc, char** argv) {
    if (!isAdmin()) {
        printf("Proxy requires administrator privileges. Elevating...\n");
        return elevateToAdmin() ? 0 : 1;
    }

    Config::instance().load();
    std::string listen = Config::instance().sniListen();
    int port = Config::instance().sniPort();

    // Allow CLI override
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--listen") == 0 && i + 1 < argc) {
            listen = argv[++i];
        }
    }

    SniProxy::startBackground(listen, port);
    return 0;
}

static int cmdProxyStop() {
    SniProxy::stopBackground();
    return 0;
}

static int cmdProxyStatus() {
    if (SniProxy::isRunning()) {
        printf("GHF SNI proxy is running (PID: %d)\n", SniProxy::getPid());
    } else {
        printf("GHF SNI proxy is not running.\n");
    }
    return 0;
}

static int cmdProxyDaemon(int argc, char** argv) {
    std::string listen = "127.0.0.1";
    int port = 443;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--listen") == 0 && i + 1 < argc) {
            listen = argv[++i];
        }
    }

    SniProxy proxy(listen, port);
    proxy.run();
    return 0;
}

// ─── config commands ───

static int cmdConfigShow() {
    Config::instance().load();
    printf("Configuration (%%APPDATA%%\\GHF\\config.json):\n\n");
    printf("  proxy_enabled  = %s\n", Config::instance().get("proxy_enabled").c_str());
    printf("  proxy_type     = %s\n", Config::instance().get("proxy_type").c_str());
    printf("  proxy_address  = %s\n", Config::instance().get("proxy_address").c_str());
    printf("  sni_port       = %s\n", Config::instance().get("sni_port").c_str());
    printf("  sni_listen     = %s\n", Config::instance().get("sni_listen").c_str());
    printf("  lang           = %s\n", Config::instance().get("lang", "en").c_str());
    return 0;
}

static int cmdConfigSet(int argc, char** argv) {
    Config::instance().load();

    for (int i = 0; i < argc - 1; i += 2) {
        std::string key = argv[i];
        std::string val = argv[i + 1];
        Config::instance().set(key, val);
        printf("  %s = %s\n", key.c_str(), val.c_str());
    }

    Config::instance().save();
    printf("Configuration saved.\n");
    return 0;
}

// ─── ip commands ───

static int cmdIpResolve(int argc, char** argv) {
    if (argc < 1) {
        fprintf(stderr, "Usage: ghf ip resolve <domain>\n");
        return 1;
    }

    std::string domain = argv[0];
    printf("Resolving %s via DoH...\n\n", domain.c_str());

    auto ips = resolveDomain(domain);
    if (ips.empty()) {
        printf("  No IPs resolved.\n");
        return 1;
    }

    for (const auto& ip : ips) {
        printf("  %s\n", ip.c_str());
    }

    std::string best = pickBestIp(ips, 443);
    printf("\n  Best: %s (lowest latency)\n", best.c_str());
    return 0;
}

static int cmdIpTest() {
    printf("Testing GitHub domain connectivity...\n\n");
    const auto& domains = getGitHubDomains();

    int ok = 0, fail = 0;
    for (const auto& d : domains) {
        printf("  %-35s ", d.domain.c_str());
        fflush(stdout);

        auto ips = resolveDomain(d.domain);
        if (ips.empty()) {
            printf("NO DNS\n");
            fail++;
            continue;
        }

        std::string best = pickBestIp(ips, 443);
        if (best.empty()) {
            printf("NO CONNECT\n");
            fail++;
        } else {
            printf("%s OK\n", best.c_str());
            ok++;
        }
    }

    printf("\n  %d reachable, %d failed (of %zu)\n", ok, fail, domains.size());
    return fail > 0 ? 1 : 0;
}

// ─── mirror commands ───

static int cmdClone(int argc, char** argv) {
    if (argc < 1) {
        fprintf(stderr, "Usage: ghf clone <user/repo>\n");
        fprintf(stderr, "       ghf clone <user/repo.git>\n");
        return 1;
    }

    std::string repoPath = argv[0];
    printf("Probing mirrors for %s...\n\n", repoPath.c_str());

    auto results = probeMirrors(repoPath);

    if (results.empty()) {
        printf("No mirrors have this repo cached.\n");
        printf("Falling back to direct clone: git clone https://github.com/%s\n", repoPath.c_str());
        std::string cmd = "git clone https://github.com/" + repoPath;
        return system(cmd.c_str());
    }

    printf("Available mirrors (sorted by latency):\n");
    for (size_t i = 0; i < results.size(); i++) {
        printf("  %zu. %-25s %4d ms  %s\n",
               i + 1, results[i].mirror->name, results[i].latencyMs, results[i].cloneUrl.c_str());
    }

    const auto& best = results[0];
    printf("\nCloning via %s (%d ms)...\n", best.mirror->name, best.latencyMs);
    std::string cmd = "git clone " + best.cloneUrl;
    return system(cmd.c_str());
}

static int cmdBrowse(int argc, char** argv) {
    if (argc < 1) {
        fprintf(stderr, "Usage: ghf browse <user/repo>\n");
        return 1;
    }

    std::string repoPath = argv[0];
    if (repoPath.size() > 4 && repoPath.substr(repoPath.size() - 4) == ".git") {
        repoPath = repoPath.substr(0, repoPath.size() - 4);
    }

    // Use the first web mirror
    const char* webMirror = webMirrors.empty() ? "https://github.com/" : webMirrors[0];
    std::string url = std::string(webMirror) + repoPath;

    printf("Opening %s\n", url.c_str());
    std::wstring wurl = widen(url);
    ShellExecuteW(nullptr, L"open", wurl.c_str(), nullptr, nullptr, SW_SHOW);
    return 0;
}

// ─── main ───

int main(int argc, char** argv) {
    // Set console to UTF-8 for proper Chinese output
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    if (argc < 2) {
        FreeConsole();
        runTrayApp(GetModuleHandle(nullptr));
        return 0;
    }

    std::string cmd = argv[1];

    // Route command
    if (cmd == "help" || cmd == "--help" || cmd == "-h") {
        printUsage();
        return 0;
    }

    // hosts subcommands
    if (cmd == "hosts") {
        if (argc < 3) { printUsage(); return 1; }
        std::string sub = argv[2];
        if (sub == "show")   return cmdHostsShow();
        if (sub == "update") return cmdHostsUpdate();
        if (sub == "remove") return cmdHostsRemove();
        if (sub == "backup") return cmdHostsBackup();
        if (sub == "open")   return cmdHostsOpen();
        fprintf(stderr, "Unknown hosts command: %s\n", sub.c_str());
        return 1;
    }

    // proxy subcommands
    if (cmd == "proxy") {
        if (argc < 3) { printUsage(); return 1; }
        std::string sub = argv[2];
        if (sub == "start")  return cmdProxyStart(argc - 3, argv + 3);
        if (sub == "stop")   return cmdProxyStop();
        if (sub == "status") return cmdProxyStatus();
        if (sub == "--daemon") return cmdProxyDaemon(argc - 3, argv + 3);
        fprintf(stderr, "Unknown proxy command: %s\n", sub.c_str());
        return 1;
    }

    // config subcommands
    if (cmd == "config") {
        if (argc < 3) { printUsage(); return 1; }
        std::string sub = argv[2];
        if (sub == "show") return cmdConfigShow();
        if (sub == "set")  return cmdConfigSet(argc - 3, argv + 3);
        fprintf(stderr, "Unknown config command: %s\n", sub.c_str());
        return 1;
    }

    // ip subcommands
    if (cmd == "ip") {
        if (argc < 3) { printUsage(); return 1; }
        std::string sub = argv[2];
        if (sub == "resolve") return cmdIpResolve(argc - 3, argv + 3);
        if (sub == "test")    return cmdIpTest();
        fprintf(stderr, "Unknown ip command: %s\n", sub.c_str());
        return 1;
    }

    // clone command
    if (cmd == "clone") {
        return cmdClone(argc - 2, argv + 2);
    }

    // browse command
    if (cmd == "browse") {
        return cmdBrowse(argc - 2, argv + 2);
    }

    fprintf(stderr, "Unknown command: %s\n", cmd.c_str());
    printUsage();
    return 1;
}
