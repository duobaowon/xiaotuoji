# 把本仓库的 ESP32-S3-Zero 板型安装进 xiaozhi-esp32（需 v2.2.4）
#
# 用法（在仓库根目录）：
#   powershell -ExecutionPolicy Bypass -File .\scripts\install.ps1 -Xz D:\path\to\xiaozhi-esp32
param(
    [string]$Xz = "..\xiaozhi-esp32"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

if (-not (Test-Path "$Xz\main\boards")) {
    Write-Host "✗ 找不到 $Xz\main\boards —— 请先克隆 https://github.com/78/xiaozhi-esp32 并切到 v2.2.4" -ForegroundColor Red
    exit 1
}

Write-Host "→ 拷贝板型目录"
Copy-Item -Recurse -Force "$root\firmware\board\esp32-s3-zero" "$Xz\main\boards\"

Write-Host "→ 应用上游改动补丁"
git -C $Xz apply "$root\patches\0001-upstream-integration.patch"

Write-Host "→ 放置配置片段"
Copy-Item -Force "$root\firmware\sdkconfig.fragment" "$Xz\sdkconfig.fragment"

Write-Host @"

✓ 安装完成。接下来：

    cd $Xz
    Get-Content sdkconfig.fragment | Add-Content sdkconfig.defaults
    idf.py set-target esp32s3
    idf.py build
    idf.py -p COMx flash

"@ -ForegroundColor Green
