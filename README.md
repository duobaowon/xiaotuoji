# ESP32-S3-Zero 桌面机器人 · 小智 AI + 表情眼睛

> 4MB Flash / 2MB PSRAM 的极限裁剪版：会说话、会眨眼、会自己溜达的桌面小车。

📖 **在线接线文档**：https://duobaowon.github.io/xiaotuoji/

<p align="center">
  <img src="docs/robot.jpg" width="420" alt="实物：硬件自检中，屏幕显示 robot ready / press BOOT">
</p>

<p align="center"><sub>硬件自检程序运行中：OLED 显示 <code>robot ready / press BOOT</code></sub></p>

## 它能做什么

- 🗣 **小智 AI 语音对话**：说「你好小智」唤醒，或单击 BOOT 键开始/结束对话
- 👀 **RoboEyes 眼睛表情**：聆听时变开心、说话时好奇张望、配网时一脸疲惫
- 🚗 **三种自主运动模式**：`sleep` 静止 / `wiggle` 轻晃 / `curious` 随机探索
- 🤖 **MCP 工具联动**：AI 可直接调用电机（`self.robot.set_mode` / `self.robot.move` / `self.robot.get_mode`）
- 📄 **完整接线文档**：`docs/wiring.html`（可直接用 GitHub Pages 打开）

## 硬件清单

| 部件 | 型号 | 说明 |
|---|---|---|
| 主控 | **ESP32-S3-Zero** | 4MB Flash / 2MB PSRAM（四线 QSPI），无 CH340 |
| 电机驱动 | **TB6612FNG** | PWMA/PWMB 接 3V3 常高，靠 IN 脚控方向 |
| 电机 | N20 减速电机 ×2 | 右轮实测反接，代码内取反补偿 |
| 音频 | ICS43434 + MAX98357 集成模块 | 5V 供电，麦克风与功放 I2S 引脚独立引出 |
| 屏幕 | SSD1306 128×64 OLED | I²C，地址 0x3C |
| 电源 | TP4050 + 2×16340 并联 + MT3608 | 升压 5V；USB 与电池**不可同时接** |

## 引脚分配

| 功能 | GPIO | 说明 |
|---|---|---|
| 电机使能 STBY | **GP1** | 拉高才输出，代码里先写方向再拉高 |
| 左轮 AIN1 / AIN2 | **GP4 / GP2** | 方向控制 |
| 右轮 BIN1 / BIN2 | **GP5 / GP6** | 方向控制（软件取反） |
| 麦克风 SD / SCK / WS | **GP8 / GP9 / GP10** | I²S 输入 |
| 功放 DIN / BCLK / LRCLK | **GP11 / GP12 / GP13** | I²S 输出 |
| OLED SCL / SDA | **GP3 / GP7** | I²C |
| BOOT 键 | **GP0** | 对话 / 配网 |

## 目录结构

```
.
├── docs/                      接线文档（HTML 可交互 + PDF 便于手机查看）
├── firmware/
│   ├── board/esp32-s3-zero/   自定义板型（小智固件用）
│   ├── selftest/              Arduino 硬件自检程序（不依赖小智）
│   └── sdkconfig.fragment     需要追加到上游 sdkconfig.defaults 的配置
├── patches/
│   └── 0001-upstream-integration.patch   对上游 3 个文件的改动
└── scripts/
    ├── install.sh             Linux / macOS / Git Bash
    └── install.ps1            Windows PowerShell
```

## 快速开始

### 0. 前置

- **ESP-IDF v5.5.x**（本项目在 v5.5.5 上验证；上游 v2.2.4 要求 ≥ 5.4，最新版要求 6.0+）
- 一块 ESP32-S3-Zero（4MB Flash / 2MB PSRAM）

### 1. 拉取上游固件（锁定 v2.2.4）

```bash
git clone -b v2.2.4 --depth 1 https://github.com/78/xiaozhi-esp32.git
cd xiaozhi-esp32
```

### 2. 安装本项目的板型

```bash
# Git Bash / Linux / macOS
../xiaotuoji/scripts/install.sh .

# Windows PowerShell
powershell -ExecutionPolicy Bypass -File ..\xiaotuoji\scripts\install.ps1 -Xz .
```

脚本做三件事：拷贝板型目录 → 应用补丁（注册 Kconfig/CMake + 语音模型加载兜底）→ 放置配置片段。

### 3. 应用配置并编译

```bash
cat sdkconfig.fragment >> sdkconfig.defaults
idf.py set-target esp32s3
idf.py build
idf.py -p COM3 -b 460800 flash
```

固件约 **2.09 MB / 3 MB 分区**（剩 31%）。

### 4. 首次配网

1. 开机后手机连热点 **`Xiaozhi-xxxx`**（开放热点，无密码）
2. 浏览器打开 **`192.168.4.1`**，选 WiFi、输密码
3. 连上后按屏幕/语音提示到 [xiaozhi.me](https://xiaozhi.me) 绑定设备

## 使用说明

### 按键

| 操作 | 功能 |
|---|---|
| **单击 BOOT** | 开始 / 结束对话 |
| **长按 BOOT 3 秒** | 强制进入配网模式（换 WiFi 时用） |
| 上电时按住 BOOT | 进入下载模式（烧录用） |

### 语音指令

| 说什么 | 效果 |
|---|---|
| 「你好小智」 | 唤醒（眼睛变开心） |
| 「进入睡眠模式」/「安静别动」 | 切 `sleep`，完全不动 |
| 「切换到摆动模式」 | 切 `wiggle`，小幅度轻晃 |
| 「切换到好奇模式」 | 切 `curious`，随机探索（**出厂默认**） |
| 「往前走一点」/「后退」/「左转」/「右转」/「停」 | 调用 `self.robot.move` |
| 「你现在是什么运动模式？」 | 调用 `self.robot.get_mode` |

### 配网时机

- 没有存过 WiFi → 开机 1.5 秒后**自动**进配网
- 存过但连不上 → **60 秒**超时后自动进配网
- 任何时候 → **长按 BOOT 3 秒**立即进配网
- 新网络是**追加**保存，旧的不丢，回家会自动连回

## 已知的坑（都是踩过的）

1. **别用串口监视器连 COM 口。** 串口工具打开端口时会拉 DTR/RTS，等于按住 BOOT + 复位，芯片会掉进下载模式（`waiting for download`），固件停止运行、一个字节日志都没有。恢复：拔插 USB，或
   `python -m esptool --chip esp32s3 -p COM3 --after hard_reset run`。
2. **USB 和电池不能同时接。** 5V 网络直连、无 ORing 隔离，两个电源会互相顶。
3. **右轮反接是软件补偿的。** `robot_motors.h` 的 `applyRaw()` 对 `BIN1/BIN2` 取反；以后把线换正了记得改回来。
4. **没有 OTA。** `partitions/v1/4m.csv` 只有 factory 分区，升级只能插 USB 重刷。
5. **配网时屏幕不显示提示。** 屏幕被 RoboEyes 独占（`GetDisplay()` 返回 `NoDisplay`），只能看眼睛变「累」+ 手机搜 `Xiaozhi-` 热点。
6. **PSRAM 必须是四线。** `CONFIG_SPIRAM_MODE_QUAD`；设成八线（OCT）会启动失败反复重启。
7. **唤醒词依赖 `model` 分区。** 4MB 分区表里没有 `assets` 分区，`patches/` 里的补丁让 `AudioService` 直接从 `model` 分区加载 `srmodels`，否则唤醒引擎根本不会创建（表现为按键能唤醒、语音无反应且无报错）。

## 硬件自检程序

`firmware/selftest/robot_test.ino` 是不依赖小智的 Arduino 程序：上电显示 `robot ready`，按 BOOT 依次前进 / 后退 / 左转 / 右转各 1 秒，屏幕同步英文提示。

- 依赖库：**U8g2**（库管理器安装）
- 开发板选 **ESP32S3 Dev Module**
- 蜂鸣默认关闭（`#define ENABLE_BEEP 0`），要听响改 1

建议**先跑自检确认接线正确，再刷小智固件**。

## 接线文档

- `docs/wiring.html` — 交互式完整文档（接线总图、电源、坑位清单）
- `docs/wiring.pdf` — 同内容 A4 版，方便手机查看
- **在线版**：https://duobaowon.github.io/xiaotuoji/wiring.html

![接线总览](docs/preview.png)

## 许可

本项目以 **GPL-3.0** 发布，因为眼睛表情库 RoboEyes 是 GPL-3.0。
上游 xiaozhi-esp32 为 MIT，版权归其作者所有。详见 [NOTICE.md](NOTICE.md)。

## 致谢

- [78/xiaozhi-esp32](https://github.com/78/xiaozhi-esp32) — 小智 AI 固件框架（MIT）
- [FluxGarage/RoboEyes](https://github.com/FluxGarage/RoboEyes) — 眼睛表情库（GPL-3.0）
- 开源桌面机器人设计「千秋我不见」— 硬件形态与三模式运动逻辑参考
