/*
 * BossKey_Mouse_RP2040 - Raspberry Pi Pico (RP2040) 鼠标模拟器固件
 * 用途：模拟真实 USB 鼠标，让 Raw Input 类游戏（异环等）识别连点
 *
 * 适用板子：Raspberry Pi Pico / Pico W / 任意 RP2040 开发板
 *
 * Arduino IDE 配置（关键！）：
 *   1. 文件 → 首选项 → 附加开发板管理器网址填入：
 *      https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
 *   2. 工具 → 开发板 → 开发板管理器 → 搜 "Raspberry Pi Pico" →
 *      安装 "Raspberry Pi RP2040 Boards"（作者 Earle Philhower）
 *   3. 工具 → 开发板 → Raspberry Pi RP2040 Boards → Raspberry Pi Pico
 *   4. 工具 → USB Stack → 选 "Adafruit TinyUSB"（HID 鼠标必需）
 *   5. 上传时若识别不到端口：按住 Pico 上的 BOOTSEL 按钮再插 USB
 *
 * 串口协议（115200 波特率，单字节命令）：
 *   'C'  单击左键一次
 *   'D'  按下左键（不释放）
 *   'U'  释放左键
 *   'R'  开始连点模式（自主连点 + 随机抖动）
 *   'S'  停止连点
 *   'V'  查询状态（返回 "OK"）
 */

#include <Mouse.h>

bool rapidMode = false;
int cpsMin = 20;
int cpsMax = 30;
unsigned long lastClick = 0;
int delayMs = 0;

void setup() {
    Mouse.begin();
    Serial.begin(115200);
    // 等待 USB 串口就绪（最多 3 秒）
    unsigned long t0 = millis();
    while (!Serial && millis() - t0 < 3000) delay(10);

    randomSeed(micros());  // RP2040 用 micros() 做随机种子，避免依赖模拟引脚

    Serial.println(F("BossKey Mouse Ready (RP2040)"));
}

void doClick() {
    Mouse.click(MOUSE_LEFT);
}

void loop() {
    // 处理串口命令
    while (Serial.available() > 0) {
        char cmd = Serial.read();
        switch (cmd) {
            case 'C': doClick(); break;
            case 'D': Mouse.press(MOUSE_LEFT); break;
            case 'U': Mouse.release(MOUSE_LEFT); break;
            case 'R':
                rapidMode = true;
                lastClick = millis();
                delayMs = 0;
                break;
            case 'S':
                rapidMode = false;
                Mouse.release(MOUSE_LEFT);
                break;
            case 'V':
                Serial.println(F("OK"));
                break;
            default: break;
        }
    }

    // 连点模式：自主连点 + 随机抖动
    if (rapidMode) {
        unsigned long now = millis();
        if (now - lastClick >= (unsigned long)delayMs) {
            doClick();
            // 随机延迟：baseDelay = 1000/cps, 再加 ±18% 抖动
            int baseDelay = 1000 / random(cpsMin, cpsMax + 1);
            int jitter = (int)(baseDelay * 0.18 * (random(-100, 100) / 100.0));
            int d = baseDelay + jitter;
            if (d < 8) d = 8;
            delayMs = d;
            lastClick = now;
        }
    }
}
