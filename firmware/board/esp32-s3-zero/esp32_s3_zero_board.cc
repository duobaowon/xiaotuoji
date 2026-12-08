/*
 * ESP32-S3-Zero 桌面机器人 —— 小智 AI 自定义板卡（带眼睛表情 + 三运动模式）
 *
 * 相比官方 bread-compact-wifi 板：
 *   1. 显示层被 RoboEyes 接管：自己用 EyeCanvas(esp_lcd 1bpp) 画眼睛，
 *      小智的 Display 返回 NoDisplay，避免两边抢屏幕。
 *   2. 眼睛表情跟随小智状态：待机/聆听/说话/启动 各一种 mood。
 *   3. 移植原版 jiqiren 的三个模式（sleep/wiggle/curious）到 RobotMotors 任务。
 *   4. 通过 MCP 工具让小智能调用：切模式、走两步、查状态。
 *   5. 只用板载 BOOT 键，不驱动 LED，绝不碰音频/OLED 之外的引脚。
 */

#include "wifi_board.h"
#include "codecs/no_audio_codec.h"
#include "display/display.h"
#include "application.h"
#include "button.h"
#include "device_state.h"
#include "mcp_server.h"
#include "config.h"
#include "eye_canvas.h"
#include "robot_motors.h"

#include <string>

#include <esp_random.h>
#include <esp_timer.h>

/* RoboEyes 是老式 Arduino 库：构造函数未初始化全部成员，IDF 的 -Werror 会拦，
 * 这里在本地把这两个警告压掉（不影响其它文件） */
#pragma GCC diagnostic ignored "-Wuninitialized"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"

/* RoboEyes 是 Arduino 生态的模板库：需要 byte / millis() / random(n) 三个兼容件 */
using byte = uint8_t;
#define millis()   ((unsigned long)(esp_timer_get_time() / 1000ULL))
#define random(n)  ((long)(esp_random() % (uint32_t)(n)))
#include "FluxGarage_RoboEyes.h"

#include <esp_log.h>
#include <driver/i2c_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#define TAG "Esp32S3ZeroBoard"

class Esp32S3ZeroBoard : public WifiBoard {
private:
    i2c_master_bus_handle_t display_i2c_bus_ = nullptr;
    esp_lcd_panel_io_handle_t panel_io_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    EyeCanvas* eye_canvas_ = nullptr;
    RoboEyes<EyeCanvas>* robo_eyes_ = nullptr;
    RobotMotors* motors_ = nullptr;
    Button boot_button_;

    void InitializeDisplayI2c() {
        i2c_master_bus_config_t bus_config = {
            .i2c_port = (i2c_port_t)0,
            .sda_io_num = DISPLAY_SDA_PIN,
            .scl_io_num = DISPLAY_SCL_PIN,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .intr_priority = 0,
            .trans_queue_depth = 0,
            .flags = {
                .enable_internal_pullup = 1,
            },
        };
        ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &display_i2c_bus_));
    }

    /* 只初始化 SSD1306 面板，不创建 xiaozhi 的 OledDisplay（屏幕交给 RoboEyes） */
    void InitializeSsd1306Display() {
        esp_lcd_panel_io_i2c_config_t io_config = {
            .dev_addr = 0x3C,
            .on_color_trans_done = nullptr,
            .user_ctx = nullptr,
            .control_phase_bytes = 1,
            .dc_bit_offset = 6,
            .lcd_cmd_bits = 8,
            .lcd_param_bits = 8,
            .flags = {
                .dc_low_on_data = 0,
                .disable_control_phase = 0,
            },
            .scl_speed_hz = 400 * 1000,
        };
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c_v2(display_i2c_bus_, &io_config, &panel_io_));

        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = -1;
        panel_config.bits_per_pixel = 1;

        esp_lcd_panel_ssd1306_config_t ssd1306_config = {
            .height = static_cast<uint8_t>(DISPLAY_HEIGHT),
        };
        panel_config.vendor_config = &ssd1306_config;

        ESP_ERROR_CHECK(esp_lcd_new_panel_ssd1306(panel_io_, &panel_config, &panel_));

        ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_));
        if (esp_lcd_panel_init(panel_) != ESP_OK) {
            ESP_LOGE(TAG, "SSD1306 init failed");
            panel_ = nullptr;
            return;
        }
        ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel_, false));
        /* 实测屏幕上下颠倒 → 翻转 Y 轴（DISPLAY_MIRROR_Y） */
        ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel_, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y));
        ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_, true));
        ESP_LOGI(TAG, "SSD1306 ready (mirror_x=%d mirror_y=%d)", DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
    }

    void InitializeEyes() {
        if (panel_ == nullptr) {
            ESP_LOGE(TAG, "no panel, skip eyes");
            return;
        }
        eye_canvas_ = new EyeCanvas(panel_, DISPLAY_WIDTH, DISPLAY_HEIGHT);
        robo_eyes_ = new RoboEyes<EyeCanvas>(*eye_canvas_);
        robo_eyes_->begin(DISPLAY_WIDTH, DISPLAY_HEIGHT, 100);
        robo_eyes_->setAutoblinker(ON, 3, 2);   /* 自动眨眼：开，3±2 秒 */
        robo_eyes_->setIdleMode(ON, 2, 2);      /* 空闲时偶尔四处看 */
        robo_eyes_->setMood(DEFAULT);
        xTaskCreate(EyeTaskEntry, "robot_eyes", 3072, this, 4, nullptr);
        ESP_LOGI(TAG, "RoboEyes started");
    }

    static void EyeTaskEntry(void* arg) {
        static_cast<Esp32S3ZeroBoard*>(arg)->EyeLoop();
    }

    /* 眼睛动画：约 30fps，并跟随小智设备状态切换情绪 */
    void EyeLoop() {
        int last_state = -1;
        while (true) {
            auto state = Application::GetInstance().GetDeviceState();
            if (static_cast<int>(state) != last_state) {
                last_state = static_cast<int>(state);
                switch (state) {
                    case kDeviceStateListening:             /* 正在听用户说话 */
                        robo_eyes_->setMood(HAPPY);
                        robo_eyes_->setCuriosity(false);
                        break;
                    case kDeviceStateSpeaking:              /* 正在回答 */
                        robo_eyes_->setMood(DEFAULT);
                        robo_eyes_->setCuriosity(true);
                        break;
                    case kDeviceStateIdle:
                        robo_eyes_->setMood(DEFAULT);
                        robo_eyes_->setCuriosity(false);
                        break;
                    case kDeviceStateConnecting:
                    case kDeviceStateStarting:
                    case kDeviceStateWifiConfiguring:
                        robo_eyes_->setMood(TIRED);
                        break;
                    default:
                        robo_eyes_->setMood(DEFAULT);
                        break;
                }
            }
            robo_eyes_->update();
            vTaskDelay(pdMS_TO_TICKS(33));
        }
    }

    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            auto& app = Application::GetInstance();
            /* 配网状态下单击不做任何事，避免误触进入音频测试 */
            if (app.GetDeviceState() == kDeviceStateWifiConfiguring) {
                return;
            }
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            app.ToggleChatState();
        });

        /* 长按 3 秒：随时强制进入配网模式（换 WiFi 所在地时用） */
        boot_button_.OnLongPress([this]() {
            ESP_LOGW(TAG, "BOOT long pressed -> force wifi config mode");
            EnterWifiConfigMode();
        });
    }

    void InitializeMotors() {
        motors_ = new RobotMotors();
        motors_->Init();
        ESP_LOGI(TAG, "motors ready, mode=%s", motors_->ModeName());
    }

    /* 暴露给小智的 MCP 工具 */
    void InitializeTools() {
        auto& mcp = McpServer::GetInstance();

        mcp.AddTool("self.robot.set_mode",
            "切换机器人的自主运动模式：sleep=静止不动，wiggle=轻微摆动，curious=好奇地随机探索",
            PropertyList({ Property("mode", kPropertyTypeString) }),
            [this](const PropertyList& props) -> ReturnValue {
                std::string mode = props["mode"].value<std::string>();
                if (mode == "sleep") {
                    motors_->SetMode(RobotMotors::MODE_SLEEP);
                } else if (mode == "wiggle") {
                    motors_->SetMode(RobotMotors::MODE_WIGGLE);
                } else if (mode == "curious") {
                    motors_->SetMode(RobotMotors::MODE_CURIOUS);
                } else {
                    ESP_LOGW(TAG, "unknown mode: %s", mode.c_str());
                    return false;
                }
                ESP_LOGI(TAG, "mode -> %s", mode.c_str());
                return true;
            });

        mcp.AddTool("self.robot.move",
            "让机器人朝指定方向走一小段。direction 可选 forward/backward/left/right/stop，duration_ms 默认 800",
            PropertyList({
                Property("direction", kPropertyTypeString),
                Property("duration_ms", kPropertyTypeInteger, 800)
            }),
            [this](const PropertyList& props) -> ReturnValue {
                std::string dir = props["direction"].value<std::string>();
                int ms = props["duration_ms"].value<int>();
                if (ms < 100) ms = 100;
                if (ms > 3000) ms = 3000;

                RobotMotors::Action act;
                if (dir == "forward") {
                    act = RobotMotors::ACT_FORWARD;
                } else if (dir == "backward") {
                    act = RobotMotors::ACT_BACKWARD;
                } else if (dir == "left") {
                    act = RobotMotors::ACT_LEFT;
                } else if (dir == "right") {
                    act = RobotMotors::ACT_RIGHT;
                } else if (dir == "stop") {
                    act = RobotMotors::ACT_STOP;
                } else {
                    ESP_LOGW(TAG, "unknown direction: %s", dir.c_str());
                    return false;
                }
                motors_->MoveAsync(act, ms);
                ESP_LOGI(TAG, "move %s for %d ms", dir.c_str(), ms);
                return true;
            });

        mcp.AddTool("self.robot.get_mode",
            "查询机器人当前的运动模式",
            PropertyList(),
            [this](const PropertyList&) -> ReturnValue {
                return std::string(motors_->ModeName());
            });
    }

public:
    Esp32S3ZeroBoard() : boot_button_(BOOT_BUTTON_GPIO, false, 3000) {
        InitializeDisplayI2c();
        InitializeSsd1306Display();
        InitializeEyes();
        InitializeButtons();
        InitializeMotors();
        InitializeTools();
    }

    virtual AudioCodec* GetAudioCodec() override {
#ifdef AUDIO_I2S_METHOD_SIMPLEX
        static NoAudioCodecSimplex audio_codec(
            AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_SPK_GPIO_BCLK, AUDIO_I2S_SPK_GPIO_LRCK, AUDIO_I2S_SPK_GPIO_DOUT,
            AUDIO_I2S_MIC_GPIO_SCK,  AUDIO_I2S_MIC_GPIO_WS,   AUDIO_I2S_MIC_GPIO_DIN);
#else
        static NoAudioCodecDuplex audio_codec(
            AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_GPIO_BCLK, AUDIO_I2S_GPIO_WS, AUDIO_I2S_GPIO_DOUT, AUDIO_I2S_GPIO_DIN);
#endif
        return &audio_codec;
    }

    /* 屏幕由 RoboEyes 独占，小智这边给空显示实现，避免两边抢 I2C */
    virtual Display* GetDisplay() override {
        static NoDisplay no_display;
        return &no_display;
    }
};

DECLARE_BOARD(Esp32S3ZeroBoard);
