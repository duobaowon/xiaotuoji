/*
 * ============================================================================
 *  桌面机器人 · 硬件自检程序
 *  ESP32-S3-Zero + TB6612FNG + 集成音频模块(ICS43434 + MAX98357) + OLED
 * ----------------------------------------------------------------------------
 *  对应接线文档：desktop-robot-wiring.html v2.3（实测接线）
 *
 *  上电后屏幕显示 "robot ready / press BOOT"，
 *  按一下 BOOT 键开始自检：
 *      前进 1s → 后退 1s → 左转 1s → 右转 1s →（蜂鸣，当前已关）
 *  每个动作屏幕同步显示英文提示，结束后回到待机。
 *
 *  可调开关：
 *      BIN1_FWD / BIN2_FWD ... 右轮方向补偿（实测右轮反接，已软件对调）
 *      ENABLE_BEEP ........... 0 = 关掉蜂鸣测试（当前），1 = 恢复哔哔两声
 *
 *  依赖库：U8g2（库管理器搜 "U8g2"，作者 olikraus）
 *  开发板：ESP32S3 Dev Module / Flash Size 4MB / PSRAM 打开
 *
 *  注意：BOOT 键就是 GPIO0。上电时不要按住它，否则会进下载模式。
 * ============================================================================
 */

#include <Arduino.h>
#include <U8x8lib.h>
#include <Wire.h>
#include <driver/i2s_std.h>

/* ======================= 引脚定义（与 v2.3 文档一致） ======================= */

/* --- TB6612 电机驱动 --- */
#define PIN_STBY   1
#define PIN_AIN1   4    /* 左电机方向 */
#define PIN_AIN2   2
#define PIN_BIN1   5    /* 右电机方向 */
#define PIN_BIN2   6

/* --- BOOT 按键（板载，按下为低） --- */
#define PIN_BTN    0

/* --- 功放 MAX98357（ESP32 输出） --- */
#define PIN_SPK_BCLK  12
#define PIN_SPK_LRCK  13
#define PIN_SPK_DOUT  11

/* --- 麦克风 ICS43434（本自检不用，留给后续小智 AI，仅记录） ---
 *   #define PIN_MIC_SCK   9
 *   #define PIN_MIC_WS    10
 *   #define PIN_MIC_DIN   8
 */

/* --- OLED I2C --- */
#define PIN_OLED_SCL  3
#define PIN_OLED_SDA  7

/* === 右轮方向补偿 ===
 * 实测右轮电机接线与左轮相反（发 "前进" 时它倒转），走线不好改，
 * 所以在这里把 B 通道电平对调。
 * 以后如果换了线、右轮正过来了，把下面两个值互换回来即可（LOW <-> HIGH）。 */
#define BIN1_FWD  LOW      /* 右轮"前进"时 BIN1 的电平 */
#define BIN2_FWD  HIGH     /* 右轮"前进"时 BIN2 的电平 */

/* === 蜂鸣测试开关 ===
 * 0 = 关掉声音测试（当前），1 = 恢复最后的哔哔两声 */
#define ENABLE_BEEP  0

/* 屏幕型号：0 = SSD1306（0.96" 常见）；1 = SH1106（1.3" 常见）
 * 出现花屏 / 只显示半边 / 整体偏两列，就把这里改成 1 再烧一次 */
#define OLED_SH1106   0

/* ======================= OLED ======================= */

#if OLED_SH1106
U8X8_SH1106_128X64_NONAME_HW_I2C oled(U8X8_PIN_NONE, PIN_OLED_SCL, PIN_OLED_SDA);
#else
U8X8_SSD1306_128X64_NONAME_HW_I2C oled(U8X8_PIN_NONE, PIN_OLED_SCL, PIN_OLED_SDA);
#endif

/* 显示两行文字（按 8x8 字符网格，16 列 x 8 行） */
void screen(const char *l1, const char *l2 = nullptr) {
  oled.clearDisplay();
  oled.setFont(u8x8_font_chroma48medium8_r);
  oled.drawString(0, 2, l1);
  if (l2 && l2[0]) oled.drawString(0, 4, l2);
}

/* ======================= I2S 功放 ======================= */

static i2s_chan_handle_t tx_handle = NULL;
static bool audio_ok = false;

bool audioInit() {
  i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chan_cfg.auto_clear = true;                       /* 不喂数据时自动补静音，避免爆音 */
  if (i2s_new_channel(&chan_cfg, &tx_handle, NULL) != ESP_OK) {
    Serial.println("[I2S] new_channel failed");
    return false;
  }

  i2s_std_config_t cfg = {};
  cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000);
  cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                     I2S_SLOT_MODE_STEREO);
  cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  cfg.gpio_cfg.bclk = (gpio_num_t)PIN_SPK_BCLK;
  cfg.gpio_cfg.ws   = (gpio_num_t)PIN_SPK_LRCK;
  cfg.gpio_cfg.dout = (gpio_num_t)PIN_SPK_DOUT;
  cfg.gpio_cfg.din  = I2S_GPIO_UNUSED;
  cfg.gpio_cfg.invert_flags.mclk_inv = false;
  cfg.gpio_cfg.invert_flags.bclk_inv = false;
  cfg.gpio_cfg.invert_flags.ws_inv   = false;

  if (i2s_channel_init_std_mode(tx_handle, &cfg) != ESP_OK) {
    Serial.println("[I2S] init_std_mode failed");
    return false;
  }
  if (i2s_channel_enable(tx_handle) != ESP_OK) {
    Serial.println("[I2S] enable failed");
    return false;
  }
  Serial.println("[I2S] ready: BCLK=12 LRCK=13 DOUT=11 @16kHz");
  return true;
}

static int16_t s_buf[512];   /* 256 帧立体声 */

/* 播放一个纯音（hz 频率，ms 时长，amp 0~1 幅度）
 * 名字故意不叫 tone()：Arduino 有同名内置函数，避免撞名 */
void playTone(float hz, int ms, float amp) {
  if (!audio_ok) { delay(ms); return; }

  const int   SR   = 16000;
  const float INC  = 2.0f * PI * hz / (float)SR;
  int   frames = SR * ms / 1000;
  float phase  = 0.0f;
  size_t written = 0;

  while (frames > 0) {
    int n = (frames < 256) ? frames : 256;
    for (int i = 0; i < n; i++) {
      int16_t s = (int16_t)(sinf(phase) * amp * 32767.0f);
      s_buf[i * 2]     = s;      /* 左声道 */
      s_buf[i * 2 + 1] = s;      /* 右声道：MAX98357 对 L/R 取平均，两路都填才够响 */
      phase += INC;
      if (phase >= 2.0f * PI) phase -= 2.0f * PI;
    }
    i2s_channel_write(tx_handle, s_buf, n * 4, &written, portMAX_DELAY);
    frames -= n;
  }
}

/* 输出一段静音，清掉 DMA 里的残留样本 */
void silence(int ms) {
  if (!audio_ok) { delay(ms); return; }
  memset(s_buf, 0, sizeof(s_buf));
  int frames = 16000 * ms / 1000;
  size_t written = 0;
  while (frames > 0) {
    int n = (frames < 256) ? frames : 256;
    i2s_channel_write(tx_handle, s_buf, n * 4, &written, portMAX_DELAY);
    frames -= n;
  }
}

/* ======================= 电机动作 ======================= */

void motorsStop() {
  digitalWrite(PIN_AIN1, LOW); digitalWrite(PIN_AIN2, LOW);
  digitalWrite(PIN_BIN1, LOW); digitalWrite(PIN_BIN2, LOW);
}

void goForward() {
  digitalWrite(PIN_AIN1, HIGH); digitalWrite(PIN_AIN2, LOW);
  digitalWrite(PIN_BIN1, BIN1_FWD); digitalWrite(PIN_BIN2, BIN2_FWD);
}

void goBackward() {
  digitalWrite(PIN_AIN1, LOW); digitalWrite(PIN_AIN2, HIGH);
  digitalWrite(PIN_BIN1, !BIN1_FWD); digitalWrite(PIN_BIN2, !BIN2_FWD);
}

void turnLeft() {   /* 原地左转：左轮后退、右轮前进 */
  digitalWrite(PIN_AIN1, LOW);  digitalWrite(PIN_AIN2, HIGH);
  digitalWrite(PIN_BIN1, BIN1_FWD); digitalWrite(PIN_BIN2, BIN2_FWD);
}

void turnRight() {  /* 原地右转：左轮前进、右轮后退 */
  digitalWrite(PIN_AIN1, HIGH); digitalWrite(PIN_AIN2, LOW);
  digitalWrite(PIN_BIN1, !BIN1_FWD); digitalWrite(PIN_BIN2, !BIN2_FWD);
}

/* ======================= 自检流程 ======================= */

void selfTest() {
  Serial.println("=== self test start ===");

  screen("SELF TEST", "1s each");
  delay(700);

  screen("move forward", "");
  Serial.println("forward");
  goForward();
  delay(1000);
  motorsStop();
  delay(150);          /* 换向前先停一下，减小 H 桥反转冲击 */

  screen("move backward", "");
  Serial.println("backward");
  goBackward();
  delay(1000);
  motorsStop();
  delay(150);

  screen("turn left", "");
  Serial.println("turn left");
  turnLeft();
  delay(1000);
  motorsStop();
  delay(150);

  screen("turn right", "");
  Serial.println("turn right");
  turnRight();
  delay(1000);
  motorsStop();
  delay(200);

  if (ENABLE_BEEP) {
    screen("beep beep", "");
    Serial.println("beep beep");
    silence(40);
    playTone(1000, 150, 0.22f);
    silence(120);
    playTone(1400, 150, 0.22f);
    silence(120);
  } else {
    Serial.println("beep skipped (ENABLE_BEEP=0)");
  }

  screen("test done", "BOOT = run again");
  Serial.println("=== self test done ===");
}

/* ======================= setup / loop ======================= */

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nrobot_test booting...");

  /* 电机：先把 4 根方向脚写成低，再拉高 STBY（顺序不能反） */
  pinMode(PIN_AIN1, OUTPUT); pinMode(PIN_AIN2, OUTPUT);
  pinMode(PIN_BIN1, OUTPUT); pinMode(PIN_BIN2, OUTPUT);
  digitalWrite(PIN_AIN1, LOW); digitalWrite(PIN_AIN2, LOW);
  digitalWrite(PIN_BIN1, LOW); digitalWrite(PIN_BIN2, LOW);

  pinMode(PIN_STBY, OUTPUT);
  digitalWrite(PIN_STBY, LOW);
  delay(50);
  digitalWrite(PIN_STBY, HIGH);

  pinMode(PIN_BTN, INPUT_PULLUP);

  /* OLED */
  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  Wire.setClock(400000);
  oled.begin();
  oled.setFont(u8x8_font_chroma48medium8_r);
  screen("robot ready", "press BOOT");

  /* 功放（ENABLE_BEEP=0 时不初始化，避免无谓的 audio FAILED 提示）*/
  if (ENABLE_BEEP) {
    audio_ok = audioInit();
    if (!audio_ok) screen("robot ready", "audio FAILED");
  }

  Serial.println("ready. press BOOT to run self test.");
}

void loop() {
  if (digitalRead(PIN_BTN) == LOW) {
    delay(30);                                  /* 消抖 */
    if (digitalRead(PIN_BTN) == LOW) {
      selfTest();
      while (digitalRead(PIN_BTN) == LOW) delay(10);   /* 等松手，避免连触发 */
      screen("robot ready", "press BOOT");
    }
  }
  delay(10);
}
