/*
 * BossKey_Mouse - Arduino 鼠标模拟器固件
 * 用途：模拟真实 USB 鼠标，让 Raw Input 类游戏（异环等）识别连点
 *
 * 适用板子：
 *   - Pro Micro / Leonardo / Micro (ATmega32U4) —— 原生 USB HID，直接烧录
 *   - Uno / Nano (ATmega328P) —— 需先刷 HoodLoader2 bootloader
 *
 * 串口协议（115200 波特率，单字节命令）：
 *   'C'  单击左键一次
 *   'D'  按下左键（不释放）
 *   'U'  释放左键
 *   'R'  开始连点模式（Arduino 自主连点，带随机抖动）
 *   'S'  停止连点
 *   'V'  查询状态（返回 "OK"）
 *
 * 连点参数：默认 20-30 CPS，±18% 随机抖动，防反作弊检测
 */

#include <Mouse.h>

bool rapidMode = false;
int cpsMin = 20;
int cpsMax = 30;
unsigned long lastClick = 0;
int delayMs = 0;

void setup() {
    Serial.begin(115200);
    Mouse.begin();
    randomSeed(analogRead(A0));
    // 启动提示
    Serial.println(F("BossKey Mouse Ready"));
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
