#include "tray_app.h"
#include "../proxy/sni_proxy.h"
#include "../utils/encoding.h"
#include "../utils/config.h"
#include "../utils/doh_resolver.h"
#include "../utils/admin.h"
#include "../hosts/hosts_file.h"
#include "../hosts/github_domains.h"
#include "../mirror/mirror.h"
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <thread>
#include <cstdio>
#include <cstdarg>

#define WM_TRAYICON  (WM_APP + 1)
#define IDM_UPDATE    1001
#define IDM_REMOVE    1002
#define IDM_PROXY     1003
#define IDM_TEST      1004
#define IDM_LANG_EN   1005
#define IDM_LANG_ZH   1006
#define IDM_OPEN      1007
#define IDM_ABOUT     1008
#define IDM_EXIT      1009
#define IDM_STATUS    1010
#define IDM_CLONE     1011
#define IDM_BROWSE    1012

static HWND            g_hwnd = nullptr;
static HMENU           g_menu = nullptr;
static NOTIFYICONDATAW g_nid  = {};

// ─── i18n ───

struct I18N { const wchar_t* en; const wchar_t* zh; };

enum Str {
    S_STATUS_FMT, S_UPDATE, S_REMOVE, S_START_PROXY, S_STOP_PROXY,
    S_TEST, S_LANGUAGE, S_LANG_EN, S_LANG_ZH, S_OPEN_HOSTS, S_ABOUT, S_EXIT,
    S_APP_NAME, S_RUNNING_INFO, S_NEED_ADMIN, S_RESOLVING, S_RESOLVE_FAIL,
    S_WRITTEN, S_REMOVED, S_PROXY_STARTED, S_PROXY_STOPPED, S_PROXY_STARTING,
    S_RUNNING, S_STOPPED, S_TEST_RESULT, S_LANG_FMT, S_LANG_TO_EN, S_LANG_TO_ZH,
    S_CLONE_REPO, S_BROWSE_REPO, S_CLONE_PROMPT, S_CLONING, S_NO_MIRROR,
    _S_COUNT
};

static const I18N S[_S_COUNT] = {
    [S_STATUS_FMT]    = { L"Hosts: %zu  |  Proxy: %s", L"Hosts: %zu  |  代理: %s" },
    [S_UPDATE]        = { L"Update Hosts",              L"更新 Hosts" },
    [S_REMOVE]        = { L"Remove Hosts",              L"移除 Hosts" },
    [S_START_PROXY]   = { L"Start Proxy",               L"启动代理" },
    [S_STOP_PROXY]    = { L"Stop Proxy",                L"停止代理" },
    [S_TEST]          = { L"Test Connectivity",         L"测试连通性" },
    [S_LANGUAGE]      = { L"Language",                  L"语言" },
    [S_LANG_EN]       = { L"English",                   L"English" },
    [S_LANG_ZH]       = { L"中文",                      L"中文" },
    [S_OPEN_HOSTS]    = { L"Open Hosts File",           L"打开 Hosts 文件" },
    [S_ABOUT]         = { L"About",                     L"关于" },
    [S_EXIT]          = { L"Exit",                      L"退出" },
    [S_APP_NAME]      = { L"GHF — GitHubFaster",        L"GHF — GitHub 加速器" },
    [S_RUNNING_INFO]  = { L"GHF is running.\nRight-click for menu.", L"GHF 已在托盘运行。\n右键打开菜单。" },
    [S_NEED_ADMIN]    = { L"Requires admin rights.",     L"需要管理员权限。" },
    [S_RESOLVING]     = { L"Resolving GitHub IPs...",    L"正在解析 GitHub IP..." },
    [S_RESOLVE_FAIL]  = { L"Failed to resolve IPs.",     L"解析 IP 失败，请检查网络。" },
    [S_WRITTEN]       = { L"Written %zu entries.",       L"已写入 %zu 条记录。" },
    [S_REMOVED]       = { L"Entries removed.",           L"已移除 GHF 条目。" },
    [S_PROXY_STARTED] = { L"Proxy started on %s:%d",     L"代理已启动 (%s:%d)" },
    [S_PROXY_STOPPED] = { L"Proxy stopped.",             L"代理已停止。" },
    [S_PROXY_STARTING]= { L"Starting proxy...",          L"正在启动代理..." },
    [S_RUNNING]       = { L"Running",                    L"运行中" },
    [S_STOPPED]       = { L"Stopped",                    L"未运行" },
    [S_TEST_RESULT]   = { L"%d reachable, %d failed (%zu)", L"%d 可达, %d 失败 (共 %zu)" },
    [S_LANG_FMT]      = { L"Language: %s",               L"当前语言: %s" },
    [S_LANG_TO_EN]    = { L"Language changed to English.", L"语言已切换为 English。" },
    [S_LANG_TO_ZH]    = { L"Language changed to \x4E2D\x6587.", L"语言已切换为中文。" },
    [S_CLONE_REPO]    = { L"Clone Repo...",                               L"克隆仓库..." },
    [S_BROWSE_REPO]   = { L"Browse Repo...",                              L"浏览仓库..." },
    [S_CLONE_PROMPT]  = { L"Enter repo (user/repo):",                     L"输入仓库 (user/repo):" },
    [S_CLONING]       = { L"Cloning via %s (%d ms)...",                   L"正在通过 %s 克隆 (%d ms)..." },
    [S_NO_MIRROR]     = { L"No mirror has this repo. Fallback to direct.", L"无镜像缓存此仓库，使用直连。" },
};

static const wchar_t* L(int idx) {
    Config::instance().load();
    return (Config::instance().get("lang", "en") == "zh") ? S[idx].zh : S[idx].en;
}
static void saveLang(const char* lang) {
    Config::instance().set("lang", lang);
    Config::instance().save();
}

// ─── helpers ───

static void showBalloon(int titleIdx, int msgIdx, int fmtArgCount, ...) {
    va_list va;
    va_start(va, fmtArgCount);
    wchar_t buf[256];
    _vsnwprintf(buf, _countof(buf), L(msgIdx), va);
    va_end(va);

    g_nid.cbSize = sizeof(NOTIFYICONDATAW);
    g_nid.uFlags = NIF_INFO;
    g_nid.dwInfoFlags = NIIF_INFO;
    wcsncpy(g_nid.szInfoTitle, L(titleIdx), _countof(g_nid.szInfoTitle) - 1);
    wcsncpy(g_nid.szInfo, buf, _countof(g_nid.szInfo) - 1);
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

// Simple wrappers for the common 0-arg balloon case
static void balloon(int titleIdx, int msgIdx, DWORD flags = NIIF_INFO) {
    g_nid.cbSize = sizeof(NOTIFYICONDATAW);
    g_nid.uFlags = NIF_INFO;
    g_nid.dwInfoFlags = flags;
    wcsncpy(g_nid.szInfoTitle, L(titleIdx), _countof(g_nid.szInfoTitle) - 1);
    wcsncpy(g_nid.szInfo, L(msgIdx), _countof(g_nid.szInfo) - 1);
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

static void refreshMenu() {
    if (g_menu) DestroyMenu(g_menu);
    g_menu = CreatePopupMenu();

    auto entries = HostsFile().getGhfEntries();
    bool running = SniProxy::isRunning();
    wchar_t status[128];
    swprintf(status, _countof(status), L(S_STATUS_FMT), entries.size(),
             running ? L(S_RUNNING) : L(S_STOPPED));
    AppendMenuW(g_menu, MF_STRING | MF_GRAYED, IDM_STATUS, status);

    AppendMenuW(g_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(g_menu, MF_STRING, IDM_UPDATE, L(S_UPDATE));
    AppendMenuW(g_menu, MF_STRING, IDM_REMOVE, L(S_REMOVE));
    AppendMenuW(g_menu, MF_STRING, IDM_OPEN,  L(S_OPEN_HOSTS));
    AppendMenuW(g_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(g_menu, MF_STRING, IDM_CLONE, L(S_CLONE_REPO));
    AppendMenuW(g_menu, MF_STRING, IDM_BROWSE, L(S_BROWSE_REPO));
    AppendMenuW(g_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(g_menu, MF_STRING, IDM_PROXY, running ? L(S_STOP_PROXY) : L(S_START_PROXY));
    AppendMenuW(g_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(g_menu, MF_STRING, IDM_TEST, L(S_TEST));

    HMENU langMenu = CreatePopupMenu();
    AppendMenuW(langMenu, MF_STRING, IDM_LANG_EN, L(S_LANG_EN));
    AppendMenuW(langMenu, MF_STRING, IDM_LANG_ZH, L(S_LANG_ZH));
    AppendMenuW(g_menu, MF_POPUP, (UINT_PTR)langMenu, L(S_LANGUAGE));

    AppendMenuW(g_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(g_menu, MF_STRING, IDM_ABOUT, L(S_ABOUT));
    AppendMenuW(g_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(g_menu, MF_STRING, IDM_EXIT, L(S_EXIT));
}

// ─── actions ───

static void doUpdateHosts() {
    if (!isAdmin()) { balloon(S_APP_NAME, S_NEED_ADMIN, NIIF_WARNING); return; }
    balloon(S_APP_NAME, S_RESOLVING);

    std::thread([]() {
        HostsFile hf;
        std::vector<HostsEntry> entries;
        const auto& domains = getGitHubDomains();
        for (const auto& d : domains) {
            auto ips = resolveDomain(d.domain);
            if (!ips.empty()) {
                std::string best = pickBestIp(ips, 443);
                if (!best.empty()) entries.push_back({best, d.domain});
            }
        }
        if (entries.empty()) {
            balloon(S_APP_NAME, S_RESOLVE_FAIL, NIIF_ERROR);
            return;
        }
        hf.writeGhfEntries(entries);
        wchar_t msg[256];
        swprintf(msg, _countof(msg), L(S_WRITTEN), entries.size());
        showBalloon(S_APP_NAME, S_WRITTEN, 1, entries.size());
    }).detach();
}

static void doRemoveHosts() {
    if (!isAdmin()) { balloon(S_APP_NAME, S_NEED_ADMIN, NIIF_WARNING); return; }
    std::thread([]() {
        HostsFile hf;
        hf.removeGhfEntries();
        balloon(S_APP_NAME, S_REMOVED);
    }).detach();
}

static void doToggleProxy() {
    if (!isAdmin()) { balloon(S_APP_NAME, S_NEED_ADMIN, NIIF_WARNING); return; }
    if (SniProxy::isRunning()) {
        SniProxy::stopBackground();
        balloon(S_APP_NAME, S_PROXY_STOPPED);
    } else {
        Config::instance().load();
        SniProxy::startBackground(Config::instance().sniListen(), Config::instance().sniPort());
        balloon(S_APP_NAME, S_PROXY_STARTING);
    }
}

static void doOpenHosts() {
    std::string p = HostsFile::path();
    std::wstring wp = widen(p);
    ShellExecuteW(nullptr, L"open", L"notepad.exe", wp.c_str(), nullptr, SW_SHOW);
}

static void doTestConnectivity() {
    std::thread([]() {
        const auto& domains = getGitHubDomains();
        int ok = 0, fail = 0;
        for (const auto& d : domains) {
            auto ips = resolveDomain(d.domain);
            if (!ips.empty() && !pickBestIp(ips, 443).empty()) ok++; else fail++;
        }
        wchar_t msg[256];
        swprintf(msg, _countof(msg), L(S_TEST_RESULT), ok, fail, domains.size());
        showBalloon(S_APP_NAME, S_TEST_RESULT, 3, ok, fail, domains.size());
    }).detach();
}

// ─── simple input dialog (built in memory, no .rc needed) ───

struct InputCtx { const wchar_t* prompt; wchar_t result[256]; };

static INT_PTR CALLBACK InputDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* ctx = (InputCtx*)GetWindowLongPtrW(hDlg, GWLP_USERDATA);
    switch (msg) {
    case WM_INITDIALOG:
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)lParam);
        ctx = (InputCtx*)lParam;
        SetWindowTextW(GetDlgItem(hDlg, 1001), ctx->prompt);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK) {
            GetWindowTextW(GetDlgItem(hDlg, 1002), ctx->result, 255);
            EndDialog(hDlg, IDOK);
            return TRUE;
        }
        if (LOWORD(wParam) == IDCANCEL) {
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

// Write a wide string into buf, return bytes written (rounded up to WORD)
static size_t writeWide(BYTE* dst, const wchar_t* src) {
    size_t len = src ? (wcslen(src) + 1) * sizeof(wchar_t) : 2;
    if (src) memcpy(dst, src, len); else *(wchar_t*)dst = 0;
    return len;
}
// Write an atom: 0xFFFF followed by the atom ID
static size_t writeAtom(BYTE* dst, WORD atom) {
    *(WORD*)dst = 0xFFFF;
    *(WORD*)(dst + 2) = atom;
    return 4;
}

// Build DLGTEMPLATE in memory — avoids .rc dependency
static INT_PTR showInputDialog(HWND parent, InputCtx* ctx, const wchar_t* title) {
    BYTE buf[1024];
    memset(buf, 0, sizeof(buf));
    BYTE* p = buf;

    // --- DLGTEMPLATE header ---
    auto* dlg = (DLGTEMPLATE*)p;
    dlg->style = WS_POPUP | WS_BORDER | WS_SYSMENU | DS_MODALFRAME | WS_CAPTION | DS_SETFONT;
    dlg->dwExtendedStyle = 0;
    dlg->cdit = 3;
    dlg->x  = 0;
    dlg->y  = 0;
    dlg->cx = 180; // DLU width
    dlg->cy = 50;  // DLU height
    p += sizeof(DLGTEMPLATE);

    // --- menu (WORD), class (WORD) ---
    *(WORD*)p = 0; p += 2; // no menu
    *(WORD*)p = 0; p += 2; // no class (use default dialog class)

    // --- title ---
    p += writeWide(p, title);

    // --- DS_SETFONT: point size (WORD) + face name ---
    *(WORD*)p = 9; p += 2; // 9pt font
    p += writeWide(p, L"Segoe UI");

    // WORD-align
    p = (BYTE*)(((uintptr_t)p + 1) & ~1);

    // --- Item 1: static prompt label ---
    auto* it1 = (DLGITEMTEMPLATE*)p;
    it1->style = WS_CHILD | WS_VISIBLE;
    it1->dwExtendedStyle = 0;
    it1->x = 8; it1->y = 6; it1->cx = 164; it1->cy = 10;
    it1->id = 1001;
    p += sizeof(DLGITEMTEMPLATE);
    p += writeAtom(p, 0x0082);         // WC_STATIC
    p += writeWide(p, ctx->prompt);    // label text
    *(WORD*)p = 0; p += 2;            // no creation data
    p = (BYTE*)(((uintptr_t)p + 3) & ~3);

    // --- Item 2: edit control ---
    auto* it2 = (DLGITEMTEMPLATE*)p;
    it2->style = WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL;
    it2->dwExtendedStyle = WS_EX_CLIENTEDGE;
    it2->x = 8; it2->y = 18; it2->cx = 164; it2->cy = 12;
    it2->id = 1002;
    p += sizeof(DLGITEMTEMPLATE);
    p += writeAtom(p, 0x0081);         // WC_EDIT
    p += writeWide(p, nullptr);        // empty initial text
    *(WORD*)p = 0; p += 2;            // no creation data
    p = (BYTE*)(((uintptr_t)p + 3) & ~3);

    // --- Item 3: OK button ---
    auto* it3 = (DLGITEMTEMPLATE*)p;
    it3->style = WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON;
    it3->dwExtendedStyle = 0;
    it3->x = 55; it3->y = 34; it3->cx = 50; it3->cy = 12;
    it3->id = IDOK;
    p += sizeof(DLGITEMTEMPLATE);
    p += writeAtom(p, 0x0080);         // WC_BUTTON
    p += writeWide(p, L"OK");
    *(WORD*)p = 0; p += 2;            // no creation data

    return DialogBoxIndirectParamW(nullptr, (LPDLGTEMPLATE)buf, parent, InputDlgProc, (LPARAM)ctx);
}

static void doCloneRepo() {
    InputCtx ctx = { L(S_CLONE_PROMPT), {} };
    if (showInputDialog(g_hwnd, &ctx, L"GHF Clone") != IDOK) return;
    if (!ctx.result[0]) return;

    std::string repoPath = narrow(ctx.result);
    std::thread([repoPath]() {
        auto results = probeMirrors(repoPath);
        if (results.empty()) {
            balloon(S_APP_NAME, S_NO_MIRROR, NIIF_WARNING);
            std::string cmd = "git clone https://github.com/" + repoPath;
            system(cmd.c_str());
            return;
        }
        const auto& best = results[0];
        showBalloon(S_APP_NAME, S_CLONING, 2, best.mirror->name, best.latencyMs);
        std::string cmd = "git clone " + best.cloneUrl;
        system(cmd.c_str());
    }).detach();
}

static void doBrowseRepo() {
    InputCtx ctx = { L(S_CLONE_PROMPT), {} };
    if (showInputDialog(g_hwnd, &ctx, L"GHF Browse") != IDOK) return;
    if (!ctx.result[0]) return;

    std::string repoPath = narrow(ctx.result);
    if (repoPath.size() > 4 && repoPath.substr(repoPath.size() - 4) == ".git") {
        repoPath = repoPath.substr(0, repoPath.size() - 4);
    }
    const char* webMirror = webMirrors.empty() ? "https://github.com/" : webMirrors[0];
    std::string url = std::string(webMirror) + repoPath;
    ShellExecuteW(nullptr, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOW);
}

static void doAbout() {
    MessageBoxW(g_hwnd,
        L"GHF — GitHubFaster v1.0\n\n"
        L"Speed up GitHub access on Windows.\n"
        L"GitHub \x52A0\x901F\x5DE5\x5177\n\n"
        L"github.com/ywy0/GHF",
        L"GHF", MB_OK | MB_ICONINFORMATION);
}

// ─── window procedure ───

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_TRAYICON:
        if (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP) {
            refreshMenu();
            POINT pt;
            GetCursorPos(&pt);
            SetForegroundWindow(hwnd);
            TrackPopupMenu(g_menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
            PostMessage(hwnd, WM_NULL, 0, 0);
        }
        break;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDM_UPDATE:  doUpdateHosts(); refreshMenu(); break;
        case IDM_REMOVE:  doRemoveHosts(); refreshMenu(); break;
        case IDM_OPEN:    doOpenHosts(); break;
        case IDM_PROXY:   doToggleProxy(); refreshMenu(); break;
        case IDM_CLONE:   doCloneRepo(); break;
        case IDM_BROWSE:  doBrowseRepo(); break;
        case IDM_TEST:    doTestConnectivity(); break;
        case IDM_LANG_EN: saveLang("en"); balloon(S_APP_NAME, S_LANG_TO_EN); refreshMenu(); break;
        case IDM_LANG_ZH: saveLang("zh"); balloon(S_APP_NAME, S_LANG_TO_ZH); refreshMenu(); break;
        case IDM_ABOUT:   doAbout(); break;
        case IDM_EXIT:    Shell_NotifyIconW(NIM_DELETE, &g_nid); PostQuitMessage(0); break;
        }
        break;

    case WM_DESTROY:
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return 0;
}

// ─── entry ───

void runTrayApp(HINSTANCE hInstance) {
    const wchar_t* CLASS_NAME = L"GHF_TrayWindow";
    WNDCLASSW wc = {};
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.lpszClassName = CLASS_NAME;
    RegisterClassW(&wc);

    g_hwnd = CreateWindowExW(0, CLASS_NAME, L"GHF", 0,
                             0, 0, 0, 0, nullptr, nullptr, hInstance, nullptr);

    g_nid.cbSize = sizeof(NOTIFYICONDATAW);
    g_nid.hWnd   = g_hwnd;
    g_nid.uID    = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon  = LoadIcon(nullptr, IDI_APPLICATION);
    wcscpy(g_nid.szTip, L(S_APP_NAME));
    Shell_NotifyIconW(NIM_ADD, &g_nid);

    balloon(S_APP_NAME, S_RUNNING_INFO);

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Shell_NotifyIconW(NIM_DELETE, &g_nid);
}
