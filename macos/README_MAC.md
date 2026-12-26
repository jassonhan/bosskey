# BossKey macOS 版

macOS 原生老板键工具——全局热键一键隐藏/杀死预定应用。

## 与 Windows 版的对应关系

| 功能 | Windows 版 | macOS 版 |
|------|-----------|----------|
| 最小化进程 | `ShowWindow(SW_MINIMIZE)` | `[NSRunningApplication hide]` |
| 杀死进程 | `taskkill /F` | `[NSRunningApplication forceTerminate]` |
| 热键监听 | `RegisterHotKey` (Win32) | `RegisterEventHotKey` (Carbon) |
| 开机自启动 | 注册表 `Run` / 任务计划 | LaunchAgent plist |
| 后台运行 | `/SUBSYSTEM:WINDOWS` | `LSUIElement` (Dock 无图标) |
| 配置界面 | Win32 CreateWindow | Cocoa NSWindow |
| 单实例 | `CreateMutexW` | `NSRunningApplication` 检测 |
| 管理员提权 | `ShellExecute("runas")` | LaunchAgent (`RunAtLoad`) |

## 环境要求

- macOS 10.13+ (推荐 10.15+)
- Xcode 或 Command Line Tools（提供 clang 编译器）

## 编译

```bash
chmod +x build.sh && ./build.sh
# 或直接
clang -framework Cocoa -framework Carbon -O2 -o BossKey BossKey.m -fobjc-arc
```

## 首次运行权限

macOS 要求**辅助功能权限**才能控制其他应用：

1. `系统设置 → 隐私与安全性 → 辅助功能`
2. 点击 `+`，添加 `BossKey` 应用
3. 勾选启用

不授权则只能注册热键，无法隐藏/杀死应用。

## 快捷键（默认）

| 动作 | 快捷键 |
|------|--------|
| 隐藏预定应用 | `Ctrl + Option + M` |
| 强制退出预定应用 | `Ctrl + Option + K` |
| 显示配置界面 | `Ctrl + Option + H`（连按 5 次） |

## 配置

配置文件位置：`~/Library/Application Support/BossKey/config.plist`

格式为 macOS 标准 XML plist，可用 Xcode 或文本编辑器查看。推荐在配置界面中修改。

## 文件结构

```
BossKey_mac/
├── BossKey.m      # 源码（单文件 Objective-C）
├── build.sh       # 编译脚本
└── README_MAC.md  # 本文档
```

## 注意事项

1. 进程匹配为**部分匹配**（如 `Safari` 可匹配 `Safari.app`），不区分大小写
2. 热键修饰键：macOS 中 `Ctrl` = controlKey，`Opt` = optionKey (Alt)，`Cmd` = cmdKey
3. 如需卸载：退出 BossKey → 删除 `~/Library/LaunchAgents/com.bosskey.plist` → 删除应用文件
