# 第三方组件与许可声明

本项目是个人 DIY 硬件项目，站在以下开源工作的肩膀上：

## 1. xiaozhi-esp32（上游固件框架）

- 项目：https://github.com/78/xiaozhi-esp32
- 版本：**v2.2.4**（本项目锁定此版本；上游更新版本要求 ESP-IDF v6.0+，本机环境为 v5.5.5）
- 许可：**MIT License**
- 版权：Copyright (c) 2025 Shenzhen Xinzhi Future Technology Co., Ltd.

本仓库的 `patches/0001-upstream-integration.patch` 是对该项目的修改（新增板型注册 + 语音模型加载兜底）。
按 MIT 许可要求，此处保留原始版权声明。

## 2. FluxGarage RoboEyes（眼睛表情库）

- 项目：https://github.com/FluxGarage/RoboEyes
- 文件：`firmware/board/esp32-s3-zero/FluxGarage_RoboEyes.h`
- 许可：**GNU General Public License v3.0**
- 版权：Copyright (C) 2024-2025 Dennis Hoelscher

该库以 GPL-3.0 发布。由于本项目在编译期与它结合成同一份固件，
**本仓库整体按 GPL-3.0 发布**（见 `LICENSE`）。

## 3. 原始机器人设计

- 硬件形态与「睡眠 / 摆动 / 好奇」三模式逻辑参考开源桌面机器人设计「千秋我不见」（ESP32-C3 版本）。
- `firmware/selftest/robot_test.ino` 与 `firmware/board/esp32-s3-zero/robot_motors.h`
  中的运动逻辑由该项目思路改写而来，适配 TB6612FNG 与本机接线。

## 4. 本项目自身代码

- `firmware/board/esp32-s3-zero/`（除 RoboEyes 头文件）
- `firmware/selftest/`
- `patches/`
- `docs/`（接线文档）
- `scripts/`

以上由本项目作者编写，按 **GPL-3.0** 发布。
