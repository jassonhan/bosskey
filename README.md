# BossKey

Windows 后台快捷键工具 —— 紧急情况下快速隐藏 / 关闭预定进程，附带鼠标连击、防睡眠、输入避让，以及与 Arduino/RP2040 硬件鼠标的联动。

当前正式版：**BossKeyLite v1.1**（单文件 Win32 C++，无第三方依赖，静态编译）。

---

## 功能一览

| 功能 | 说明 |
|------|------|
| **多组独立热键** | 每组自定义名称、独立最小化/杀死热键、独立进程列表 |
| **部分匹配进程名** | 输入 `Wuthering` 即可匹配 `Client-Win64-Shipping.exe` |
| **强制最小化** | `SW_FORCEMINIMIZE` + `SC_MINIMIZE`，DirectX 全屏也生效 |
| **双通道杀进程** | `taskkill /F` 失败 → `TerminateProcess` 直接强杀 |
| **管理员提权** | 任务计划自动以最高权限启动，开机不弹 UAC |
| **开机自启** | 注册表 Run + 任务计划双保险 |
| **安装向导** | 首次运行弹出文件夹选择，自动部署 + 打开 README |
| **自身进程名伪装** | 可重命名为任何 .exe，防 IT 黑名单 |
| **单实例** | 互斥量防重复启动 |
| **鼠标连击** | 连点 N 次后长按第 N+1 下触发自动连点，松开即停；支持软件通道 + Arduino 硬件鼠标通道 |
| **防止睡眠** | `SetThreadExecutionState` 保持系统/显示器唤醒 + 周期性 ±n px 鼠标微动（净位移 0） |
| **本地控制端口** | 监听 `127.0.0.1`，文本协议 `ON [秒] [周期] [px]` / `OFF` / `STATUS` |
| **调试日志** | 面板实时输出 + 写盘（端口收发 / 连点 / 移动鼠标 / 结束进程 / 输入避让） |
| **输入避让** | 连点优先级置于选定按键（键盘任意键 + 鼠标右键，可多选）之下；这些键激活时临时屏蔽连点 |

## 仓库结构

```
bosskey/
├── README.md
├── LICENSE
├── windows/
│   ├── BossKeyLite.cpp           # 最新源码（v1.1，正式精简版）
│   ├── BossKeyLite.exe           # 预编译产物（v1.1）
│   ├── BossKey_v19.3.cpp         # 精简前最后一版源码（功能基线）
│   ├── build.bat                 # 编译脚本
│   └── config.ini.example        # 配置样例
├── versions/                     # 历史版本源码（v14 → v19.3，42 个）
├── arduino/                      # Arduino / RP2040 硬件鼠标固件
└── macos/                        # macOS 版（Objective-C）
```

## 快速开始（Windows）

1. 运行 `windows/BossKeyLite.exe`（首次运行弹安装向导，选择安装目录）
2. 连按 `Ctrl + Alt + H` 5 次呼出配置面板
3. 编辑热键 / 进程列表 / 连点参数后点「保存配置」

### 默认热键

| 动作 | 快捷键 |
|------|--------|
| 最小化进程 | `Ctrl + Alt + M` |
| 杀死进程 | `Ctrl + Alt + K` |
| 显示配置面板 | `Ctrl + Alt + H`（连按 5 次） |
| 连点开关 | `Ctrl + Alt + A` |

### 编译

```bat
g++ -O2 -municode -mwindows -static BossKeyLite.cpp -o BossKeyLite.exe ^
    -luser32 -lshell32 -ladvapi32 -lole32 -luuid -lwinmm -lws2_32
```

或双击 `build.bat`（TDM-GCC / MinGW-w64 / MSVC 均可）。

## 配置说明（config.ini）

```ini
[UI]
Hotkey=Ctrl+Alt+H
Threshold=5
TimeWindow=3000
AutoStart=1
RunAsAdmin=1
SelfRename=Bosskey.exe

[AutoClick]
Enabled=0
Hotkey=Ctrl+Alt+A
TriggerClicks=5
TriggerWindow=1000
CPSMin=20
CPSMax=30
UseArduino=1
ComPort=COM11
Beep=1

[KeepAwake]
Enabled=1
Seconds=-1        ; -1 = 长期
Interval=60       ; 刷新周期(秒)
MovePx=1          ; ±n px 微动
PortEnabled=1
Port=18888

[Avoid]
Enabled=0         ; 输入避让
HoldMs=250        ; 松键后继续屏蔽(ms)
Keys=Q;RMB        ; 分号分隔；VK 十进制 或 RMB(鼠标右键)

[Group.1]
Name=游戏
Minimize=Ctrl+Alt+M
Kill=Ctrl+Alt+K
Processes=Wuthering Waves.exe;Client-Win64-Shipping.exe;steam.exe
```

进程匹配规则：**部分匹配**（不区分大小写），多个词用 `;` 分隔。

## 输入避让（Auto-Avoid）

在《绝区零》等输入要求苛刻的游戏中，连续左键输出会持续占用动作并冲掉 E / 闪避等按键。
开启「输入避让」后，连点（含 Arduino 硬件鼠标）的优先级会置于选定按键之下：

1. 勾选「启用输入避让」（即时生效）
2. 点「添加避让键」→ 按任意键盘键 或 鼠标右键 录入（Esc 取消）
3. 列表选中项点「删除选中」可移除
4. 「松键后继续屏蔽(ms)」默认 250：键松开后仍屏蔽一段时间，确保游戏先吃到 E/闪避

检测同时走低层键盘钩子 + `GetAsyncKeyState` 轮询兜底，避免钩子被连点自身的
`WH_JOURNALPLAYBACK` 或游戏干扰而漏检。

## 本地控制端口（127.0.0.1）

| 命令 | 说明 |
|------|------|
| `ON [秒] [周期] [px]` | 开启防睡眠（秒=-1 长期） |
| `OFF` | 关闭防睡眠 |
| `STATUS` | 查询当前状态 |

## Arduino 硬件鼠标

`arduino/` 内提供 RP2040 / 32U4 固件，把 Pico 等板子模拟成真实 USB 鼠标，
解决 Raw Input 游戏对软件连点的屏蔽。

具体烧录步骤与串口协议（`C` 单击 / `D` 按下 / `U` 抬起 / `R` 连点 / `S` 停止 / `V` 状态）
见 [arduino/README.md](arduino/README.md)。

## macOS 版

`macos/` 为 Cocoa 原生实现（Objective-C），功能对应 Windows 版的核心部分。
编译与权限说明见 [macos/README_MAC.md](macos/README_MAC.md)。

## 注意事项

1. **管理员权限**：勾选「管理员运行」后，程序通过 Windows 任务计划以最高权限启动
2. **进程匹配**：v14+ 支持部分匹配，只需输入进程名的特征片段
3. **反作弊/内核保护**：部分游戏反作弊会阻止 `taskkill`，v13+ 已加入 `TerminateProcess` 兜底
4. **退出程序**：配置界面关闭只是隐藏面板；完全退出请通过任务管理器结束进程
5. **版本归档**：`versions/` 保存关键版本源码，后续修改不覆写

## 许可

MIT License，见 [LICENSE](LICENSE)。
