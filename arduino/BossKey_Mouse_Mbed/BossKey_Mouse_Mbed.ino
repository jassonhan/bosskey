/*
 * BossKey_Mouse_Mbed - Raspberry Pi Pico (RP2040) 鼠标模拟器
 * 适配 Arduino Mbed OS RP2040 core（无需下载 GitHub，国内可用）
 *
 * 适用板子：Raspberry Pi Pico / Pico W / 任意 RP2040 开发板
 *
 * Arduino IDE 配置：
 *   1. 工具 → 开发板 → Arduino Mbed OS RP2040 Boards → Raspberry Pi Pico
 *   2. 无需额外下载，Mbed core 内置 USBHID 库
 *   3. 上传时端口不识别：按住 Pico 的 BOOTSEL 按钮再插 USB
 *
 * 串口协议（115200 波特率，单字节命令）：
 *   'C'  单击左键一次
 *   'D'  按下左键（不释放）
 *   'U'  释放左键
 *   'R'  开始连点模式（自主连点 + 随机抖动）
 *   'S'  停止连点
 *   'V'  查询状态（返回 "OK"）
 */

#include <PluggableUSBHID.h>
#include <USBMouse.h>

USBMouse Mouse;

bool rapidMode = false;
int cpsMin = 20;
int cpsMax = 30;
unsigned long lastClick = 0;
int delayMs = 0;

void setup() {
    Serial.begin(115200);
    // 等待 USB 串口就绪（最多 3 秒）
    unsigned long t0 = millis();
    while (!Serial && millis() - t0 < 3000) delay(10);

    randomSeed(micros());
    // 不打印启动信息，避免残留数据干扰握手协议
}

void doClick() {
    Serial.write('K');        // 先回执：确认收到命令（串口链路通）
    Serial.flush();           // 立即发出，不等待
    Mouse.click(MOUSE_LEFT);  // 再点击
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
