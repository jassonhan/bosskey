# BossKey + Arduino 硬件鼠标方案

解决异环等 Raw Input 游戏连点失效的问题。Arduino 模拟真实 USB 鼠标，游戏无法区分。

## 你的板子

**Raspberry Pi Pico (RP2040)** —— 原生 USB，完美支持 HID 鼠标 + 串口。

## 核心方案：Arduino Mbed OS RP2040 core（国内可用，无需 GitHub）

你已装好 `Arduino Mbed OS RP2040 Boards`，它内置 USBHID 库，直接可用。

### 烧录步骤

1. 打开 Arduino IDE
2. 打开 `C:\Users\Jasson Han\Arduino\BossKey_Mouse_Mbed\BossKey_Mouse_Mbed.ino`
3. 工具 → 开发板 → `Raspberry Pi Pico`
4. 工具 → 端口 → 选 Pico 的 COM 口
5. 点击上传

**端口不识别时**：按住 Pico 的 BOOTSEL 按钮 → 插 USB → 松手 → 进入 UF2 模式再上传。

### 验证

- 烧录后 Pico 识别为 USB 鼠标 + 串口
- 串口监视器（115200）显示 `BossKey Mouse Ready (RP2040 Mbed)`
- 发 `V` 回 `OK`

## 串口协议（BossKey ↔ Arduino）

| 命令 | 含义 |
|------|------|
| `C` | 单击左键一次 |
| `D` | 按下左键 |
| `U` | 释放左键 |
| `R` | 开始连点（自主连点 + 随机抖动）|
| `S` | 停止连点 |
| `V` | 查询状态（返回 "OK"）|

波特率 115200，8N1。

## BossKey 端配置

1. 确认 Pico 的 COM 端口号（设备管理器 → 端口）
2. 编辑 `config.ini` 的 `[AutoClick]` 段：

```ini
[AutoClick]
UseArduino=1
ComPort=COM9
```

3. 运行 `BossKey_v17.3.exe`
4. `Ctrl+Alt+A` 启用 → 点击 5 次按住 → Pico 模拟真实鼠标连点

## 文件

```
BossKey_arduino/
├── BossKey_Mouse_Mbed.ino     # RP2040 + Mbed core 版 ← 你现在用这个
├── BossKey_Mouse_RP2040.ino   # RP2040 + Earle Philhower core 版（需 GitHub）
├── BossKey_Mouse.ino          # 32U4 版（Pro Micro/Leonardo）
└── README.md
```
