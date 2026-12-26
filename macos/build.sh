#!/bin/bash
# BossKey macOS 编译脚本
# 使用 Xcode 自带的 clang

echo "=== BossKey macOS Build ==="

# 检查 clang
if ! command -v clang &> /dev/null; then
    echo "错误: 未找到 clang，请安装 Xcode 或 Command Line Tools"
    echo "  xcode-select --install"
    exit 1
fi

echo "编译中..."
clang -framework Cocoa -framework Carbon -O2 -o BossKey BossKey.m -fobjc-arc

if [ $? -eq 0 ]; then
    echo "编译成功: $(du -h BossKey | cut -f1)"
    echo ""
    echo "首次运行需要授予辅助功能权限："
    echo "  系统设置 → 隐私与安全性 → 辅助功能 → 添加 BossKey"
    echo ""
    echo "运行: ./BossKey"
else
    echo "编译失败"
    exit 1
fi
