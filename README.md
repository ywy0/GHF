# GHF — GitHub 加速器

Windows 单文件 exe，无需外部依赖。双击系统托盘运行，右键操作。核心功能：**镜像克隆 + 镜像浏览**。

## 编译

```bash
mingw32-make
```

MinGW-w64 静态链接，输出 `ghf.exe`（约 2.8MB）。

## 使用

### 镜像克隆（核心功能）

```powershell
ghf clone ywy0/GHF        # 自动探测所有 clone 镜像，选最快的 git clone
ghf clone ywy0/GHF.git    # 支持 .git 后缀
```

当前可用的 clone 镜像：`ghproxy.net`、`gh-proxy.com`、`github.akams.cn`

### 镜像浏览

```powershell
ghf browse ywy0/GHF       # 用 web 镜像打开仓库网页
```

当前可用 web 镜像：`github.akams.cn`

### hosts 管理（对 DNS 劫持场景有效）

```powershell
ghf hosts update           # DoH 解析最优 IP，写入 hosts（需管理员）
ghf hosts show             # 查看已写入的条目
ghf hosts remove           # 移除 GHF 写入的条目（需管理员）
ghf hosts open             # 用记事本打开 hosts 文件
ghf hosts backup           # 备份当前 hosts
```

写入格式（标记块，方便识别和删除）：
```
# >>> GHF-START — 2026-05-29 19:30:00 <<<
20.205.243.166  github.com
185.199.108.133  raw.githubusercontent.com
...
# <<< GHF-END <<<
```

### 配置与工具

```powershell
ghf config show            # 查看配置 (%APPDATA%\GHF\config.json)
ghf config set lang zh     # 切换中文 / 英文
ghf ip test                # 测试 GitHub 各域名连通性
ghf ip resolve github.com  # DoH 解析某个域名
```

### 系统托盘

双击 `ghf.exe`（不带参数）进入系统托盘，右键菜单：

- 状态行（hosts 条目数 + 代理状态）
- Update Hosts / Remove Hosts / Open Hosts File
- Clone Repo / Browse Repo（弹出输入框填 user/repo）
- Start/Stop Proxy
- Test Connectivity
- Language（English / 中文）
- About / Exit

## 原理

GFW 对 GitHub 的封锁分几层：

| 层级 | 方式 | hosts 方案 | 镜像方案 |
|------|------|-----------|---------|
| DNS 污染 | 返回错误 IP | 有效 | 有效 |
| IP 黑名单 | 阻断特定 IP | 部分有效 | 有效 |
| SNI 检测 | 检查 TLS 握手中的域名 | **无效** | 有效 |

hosts 方案只能解决 DNS 层面问题，对 SNI 检测无能为力。镜像方案因为走不同域名，不会被 SNI 检测拦截。这也是为什么 `ghf clone` / `ghf browse` 才是真正有用的功能。

SNI 代理模块（`ghf proxy`）尝试在本地解析 TLS ClientHello 然后直连真实 IP，但需要把 GitHub 域名 hosts 指向 127.0.0.1，实际效果有限。

## 项目结构

```
src/
├── main.cpp              # CLI 入口，命令路由
├── gui/
│   └── tray_app.cpp      # 系统托盘 GUI，中英双语
├── mirror/
│   ├── mirror.h/cpp      # 镜像列表 + WinHTTP HEAD 探测定时
├── utils/
│   ├── admin.cpp         # 管理员权限检测和提权
│   ├── config.cpp        # JSON 配置读写
│   ├── doh_resolver.cpp  # DoH 解析 (阿里 dns.aliyuncs.com / 腾讯 doh.pub)
│   └── encoding.h        # UTF-8 ↔ UTF-16 转换
├── hosts/
│   ├── hosts_file.cpp    # hosts 标记块读写 + 自动备份
│   └── github_domains.cpp # GitHub 相关域名列表
└── proxy/
    ├── sni_proxy.cpp     # SNI 代理服务器
    ├── tls_hello.cpp     # TLS ClientHello SNI 解析
    └── tunnel.cpp        # TCP 双向转发
```
