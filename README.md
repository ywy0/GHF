# GHF — GitHubFaster

轻量级 Windows 单文件 exe，加速 GitHub 访问。**组合 hosts 修改 + 镜像克隆/浏览**，无需外部依赖。

## 编译

```bash
mingw32-make
```

需要 MinGW-w64，静态链接，输出 `ghf.exe`（约 2.8MB）。

## 使用

命令行带参启动；双击 exe 进入系统托盘模式（右键菜单操作）。

### 镜像克隆 / 浏览

```powershell
ghf clone ywy0/GHF        # 探测可用的 clone 镜像，选最快的克隆
ghf browse ywy0/GHF       # 用 web 镜像打开仓库
```

### hosts 管理

```powershell
ghf hosts show             # 查看已写入的条目
ghf hosts update           # DoH 解析最优 IP，写入 hosts（需管理员）
ghf hosts remove           # 移除 GHF 条目（需管理员）
ghf hosts open             # 用记事本打开 hosts 文件
ghf hosts backup           # 备份当前 hosts
```

### SNI 代理

```powershell
ghf proxy start            # 启动后台 SNI 代理
ghf proxy stop             # 停止
ghf proxy status           # 状态
```

### 配置与工具

```powershell
ghf config show            # 查看配置 (%APPDATA%\GHF\config.json)
ghf config set lang zh     # 切换中文
ghf ip test                # 测试 GitHub 域名连通性
```

## 原理

| 功能 | 说明 | 效果 |
|------|------|------|
| hosts 更新 | 通过阿里/腾讯 DoH 解析 GitHub CDN 域名最优 IP | 对 DNS 劫持有效，对 GFW SNI 过滤无效 |
| 镜像克隆 | 探测 ghproxy.net / gh-proxy.com / github.akams.cn，选最快的克隆 | 绕过 GFW，实测可用 |
| 镜像浏览 | 用 github.akams.cn 打开仓库网页 | 绕过 GFW |
| SNI 代理 | 本地解析 TLS ClientHello，DoH 查 IP 后直连 | 需配合 hosts 把域名指到 127.0.0.1 |

## 项目结构

```
src/
├── main.cpp              # CLI 入口
├── gui/
│   └── tray_app.cpp      # 系统托盘 GUI（中英双语）
├── mirror/
│   ├── mirror.h          # 镜像列表 + 探测定时
│   └── mirror.cpp        # WinHTTP HEAD 探测 + 排序
├── utils/
│   ├── admin.cpp         # 管理员提权
│   ├── config.cpp        # JSON 配置读写
│   ├── doh_resolver.cpp  # DoH 解析 (dns.aliyuncs.com / doh.pub)
│   └── encoding.h        # UTF-8 ↔ UTF-16 转换
├── hosts/
│   ├── hosts_file.cpp    # hosts 标记块读写 + 自动备份
│   └── github_domains.cpp
└── proxy/
    ├── sni_proxy.cpp     # SNI 代理
    ├── tls_hello.cpp     # TLS ClientHello 解析
    └── tunnel.cpp        # TCP 双向转发
```
