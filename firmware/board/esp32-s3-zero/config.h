#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

#include <driver/gpio.h>

/*
 * ESP32-S3-Zero 桌面机器人（小智 AI 移植版）
 * 硬件：ESP32-S3-Zero（4MB Flash / 2MB PSRAM）
 *       + TB6612FNG 双路电机（GP1/2/4/5/6，小智固件不驱动）
 *       + 集成音频模块 ICS43434 + MAX98357（5V 供电）
 *       + SSD1306 128x64 OLED（I2C）
 *       + 板载 BOOT 键作对话键
 */

#define AUDIO_INPUT_SAMPLE_RATE  16000
#define AUDIO_OUTPUT_SAMPLE_RATE 24000

/* 集成模块把麦克风和功放的 I2S 引脚分开引出 → 用 Simplex（两组独立时钟） */
#define AUDIO_I2S_METHOD_SIMPLEX

#ifdef AUDIO_I2S_METHOD_SIMPLEX

/* ---- 麦克风 ICS43434 ---- */
#define AUDIO_I2S_MIC_GPIO_DIN  GPIO_NUM_8    /* 模块 SD  → ESP32 输入 */
#define AUDIO_I2S_MIC_GPIO_SCK  GPIO_NUM_9    /* 模块 SCK → 位时钟 */
#define AUDIO_I2S_MIC_GPIO_WS   GPIO_NUM_10   /* 模块 WS  → 帧同步 */

/* ---- 功放 MAX98357 ---- */
#define AUDIO_I2S_SPK_GPIO_DOUT GPIO_NUM_11   /* 模块 DIN  ← ESP32 输出 */
#define AUDIO_I2S_SPK_GPIO_BCLK GPIO_NUM_12   /* 模块 BCLK ← 位时钟 */
#define AUDIO_I2S_SPK_GPIO_LRCK GPIO_NUM_13   /* 模块 LRCLK ← 帧同步 */

#endif

/* ---- 按键 ---- */
#define BOOT_BUTTON_GPIO        GPIO_NUM_0

/* ---- OLED SSD1306 128x64 ---- */
#define DISPLAY_SDA_PIN GPIO_NUM_7
#define DISPLAY_SCL_PIN GPIO_NUM_3
#define DISPLAY_WIDTH   128
#define DISPLAY_HEIGHT  64
#define DISPLAY_MIRROR_X false
#define DISPLAY_MIRROR_Y true    /* 实测屏幕上下颠倒，翻转 Y 轴 */

/*
 * 注意：GP1 / GP2 / GP4 / GP5 / GP6 被 TB6612 电机驱动占用，
 * 本固件里不初始化、不驱动它们，避免和小车动作冲突。
 * GP21 是板载 WS2812，暂不驱动（省 RAM）。
 */

#endif  // _BOARD_CONFIG_H_
