#!/usr/bin/env bash
# 把本仓库的 ESP32-S3-Zero 板型安装进 xiaozhi-esp32（需 v2.2.4）
#
# 用法：
#   ./scripts/install.sh /path/to/xiaozhi-esp32
# 省略参数时默认用 ../xiaozhi-esp32
set -euo pipefail

XZ="${1:-../xiaozhi-esp32}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

if [ ! -d "$XZ/main/boards" ]; then
    echo "✗ 找不到 $XZ/main/boards —— 请先克隆 https://github.com/78/xiaozhi-esp32 并切到 v2.2.4"
    exit 1
fi

echo "→ 拷贝板型目录"
cp -r "$ROOT/firmware/board/esp32-s3-zero" "$XZ/main/boards/"

echo "→ 应用上游改动补丁（Kconfig / CMakeLists / audio_service）"
git -C "$XZ" apply "$ROOT/patches/0001-upstream-integration.patch"

echo "→ 放置配置片段"
cp "$ROOT/firmware/sdkconfig.fragment" "$XZ/sdkconfig.fragment"

cat <<'EOF'

✓ 安装完成。接下来：

    cd <xiaozhi-esp32>
    cat sdkconfig.fragment >> sdkconfig.defaults
    idf.py set-target esp32s3
    idf.py build
    idf.py -p COMx flash

EOF
