#!/bin/bash
# ============================================================
#  BossKey macOS 一键编译 + 打包脚本
#  运行: chmod +x make-app.sh && ./make-app.sh
#  产出: BossKey.app (可直接拖入应用程序目录)
# ============================================================
set -e

echo "======================================="
echo "  BossKey macOS - 编译 & 打包"
echo "======================================="

# 检查 clang
if ! command -v clang &> /dev/null; then
    echo "❌ 未找到 clang, 请先安装 Xcode Command Line Tools:"
    echo "   xcode-select --install"
    exit 1
fi

APP_NAME="BossKey.app"
EXEC_NAME="BossKey"
BUILD_DIR="build"

# 清理旧文件
rm -rf "$APP_NAME" "$BUILD_DIR"
mkdir -p "$BUILD_DIR/MacOS"

echo ""
echo "[1/4] 编译..."
clang -framework Cocoa -framework Carbon -O2 \
    -o "$BUILD_DIR/MacOS/$EXEC_NAME" BossKey.m -fobjc-arc

if [ ! -f "$BUILD_DIR/MacOS/$EXEC_NAME" ]; then
    echo "❌ 编译失败"
    exit 1
fi
echo "    ✓ 编译成功 ($(du -h "$BUILD_DIR/MacOS/$EXEC_NAME" | cut -f1))"

echo ""
echo "[2/4] 创建 .app bundle..."

mkdir -p "$BUILD_DIR/Resources"

# Info.plist
cat > "$BUILD_DIR/Info.plist" << 'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN"
    "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key>
    <string>BossKey</string>
    <key>CFBundleDisplayName</key>
    <string>BossKey</string>
    <key>CFBundleIdentifier</key>
    <string>com.bosskey.app</string>
    <key>CFBundleVersion</key>
    <string>1.0</string>
    <key>CFBundleShortVersionString</key>
    <string>1.0</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleExecutable</key>
    <string>BossKey</string>
    <key>CFBundleIconFile</key>
    <string></string>
    <key>LSMinimumSystemVersion</key>
    <string>10.13</string>
    <key>LSUIElement</key>
    <true/>
    <key>NSHighResolutionCapable</key>
    <true/>
    <key>NSAppleEventsUsageDescription</key>
    <string>BossKey 需要使用辅助功能权限来控制其他应用的窗口。</string>
    <key>NSSupportsAutomaticGraphicsSwitching</key>
    <true/>
</dict>
</plist>
PLIST

mv "$BUILD_DIR" "$APP_NAME"
echo "    ✓ $APP_NAME 已创建"

echo ""
echo "[3/4] 签名 (可选, ad-hoc)..."
codesign --force --deep --sign - "$APP_NAME" 2>/dev/null || \
    echo "    (跳过签名: 未安装开发者证书, App 仍可运行)"

echo ""
echo "[4/4] 设置权限..."
chmod +x "$APP_NAME/Contents/MacOS/$EXEC_NAME"
xattr -cr "$APP_NAME" 2>/dev/null || true

echo ""
echo "======================================="
echo "  ✅ 打包完成!"
echo "======================================="
echo ""
echo "  输出: $(pwd)/$APP_NAME"
echo "  大小: $(du -sh "$APP_NAME" | cut -f1)"
echo ""
echo "使用方法:"
echo "  1. 双击 BossKey.app 启动"
echo "  2. 首次运行需授权辅助功能权限:"
echo "     系统设置 → 隐私与安全性 → 辅助功能 → 添加 BossKey"
echo "  3. 默认快捷键:"
echo "     ⌃⌥M  隐藏预定应用"
echo "     ⌃⌥K  强制退出预定应用"
echo "     ⌃⌥H  连按5次打开配置"
echo ""
echo "如需分发给其他人, 可制作 DMG:"
echo "  hdiutil create -volname BossKey -srcfolder BossKey.app BossKey.dmg"
echo ""
