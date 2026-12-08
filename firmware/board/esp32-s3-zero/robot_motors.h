/*
 * RobotMotors —— 原版 jiqiren.ino 的电机与「三模式」移植
 *
 * 原版三个模式：
 *   SLEEP   睡眠：完全不动
 *   WIGGLE  摆动：低概率、小幅度、短促地动一下
 *   CURIOUS 好奇：较高概率、幅度更大、连续动几下（像在探索）
 *
 * 原版是 L298N 风格（每轮两个方向脚），这里映射到 TB6612：
 *   左轮 LF/LB -> AIN1/AIN2
 *   右轮 RF/RB -> BIN1/BIN2
 * 注意：实测右轮反接，所以 BIN 电平取反补偿（与 robot_test 一致）。
 *
 * 所有动作都是非阻塞的：MCP 工具调用不会卡住语音任务。
 */

#pragma once

#include <cstdint>

#include <driver/gpio.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

/* 电机引脚（与接线文档 v2.3 一致） */
#define M_STBY  GPIO_NUM_1
#define M_AIN1  GPIO_NUM_4   /* 左轮前进 */
#define M_AIN2  GPIO_NUM_2   /* 左轮后退 */
#define M_BIN1  GPIO_NUM_5   /* 右轮（物理反接，代码里取反） */
#define M_BIN2  GPIO_NUM_6

class RobotMotors {
public:
    enum Mode {
        MODE_SLEEP = 0,
        MODE_WIGGLE = 1,
        MODE_CURIOUS = 2,
    };

    /* 动作编号沿用原版 MOTOR() 的语义 */
    enum Action {
        ACT_STOP = 0,
        ACT_BACKWARD = 1,
        ACT_FORWARD = 2,
        ACT_LEFT = 3,
        ACT_RIGHT = 4,
        ACT_LEFT_BACK = 5,
        ACT_RIGHT_BACK = 6,
        ACT_LEFT_FWD = 7,
        ACT_RIGHT_FWD = 8,
    };

    void Init() {
        gpio_config_t io = {};
        io.pin_bit_mask = (1ULL << M_STBY) | (1ULL << M_AIN1) | (1ULL << M_AIN2) |
                          (1ULL << M_BIN1) | (1ULL << M_BIN2);
        io.mode = GPIO_MODE_OUTPUT;
        io.pull_up_en = GPIO_PULLUP_DISABLE;
        io.pull_down_en = GPIO_PULLDOWN_DISABLE;
        io.intr_type = GPIO_INTR_DISABLE;
        gpio_config(&io);

        /* 顺序：先把方向脚写低，再拉高 STBY */
        applyRaw(0, 0, 0, 0);
        gpio_set_level(M_STBY, 0);
        vTaskDelay(pdMS_TO_TICKS(50));
        gpio_set_level(M_STBY, 1);

        xTaskCreate(TaskEntry, "robot_motors", 3072, this, 3, nullptr);
    }

    void SetMode(Mode m) {
        mode_ = m;
        if (m == MODE_SLEEP) {
            manual_ = false;
            ApplyAction(ACT_STOP);
        }
    }
    Mode GetMode() const { return mode_; }

    /* 让机器人朝某方向动 ms 毫秒，到点自动停（非阻塞） */
    void MoveAsync(Action act, int ms) {
        if (act == ACT_STOP || ms <= 0) {
            manual_ = false;
            ApplyAction(ACT_STOP);
            return;
        }
        manual_act_ = static_cast<int>(act);
        manual_end_ms_ = NowMs() + ms;
        manual_ = true;
    }

    void Stop() {
        manual_ = false;
        ApplyAction(ACT_STOP);
    }

    const char* ModeName() const {
        switch (mode_) {
            case MODE_SLEEP: return "sleep";
            case MODE_WIGGLE: return "wiggle";
            default: return "curious";
        }
    }

private:
    static void TaskEntry(void* arg) {
        static_cast<RobotMotors*>(arg)->Run();
    }

    void Run() {
        while (true) {
            if (manual_) {
                if (NowMs() >= manual_end_ms_) {
                    ApplyAction(ACT_STOP);
                    manual_ = false;
                } else {
                    ApplyAction(manual_act_);
                }
            } else if (mode_ == MODE_WIGGLE) {
                /* 原版：if (random(120) == 1) MOTOR(random(9), 6~18, 40~90, 1) */
                if (rnd(120) == 0) {
                    DoMotor(rnd(9), rndRange(6, 18), rndRange(40, 90), 1);
                }
            } else if (mode_ == MODE_CURIOUS) {
                /* 原版：if (random(100) == 1) MOTOR(random(9), 5~50, 10~100, random(20))
                 * 次数压到最多 5 次，避免一次占用太久让小车跑远 */
                if (rnd(100) == 0) {
                    int times = rnd(5) + 1;
                    DoMotor(rnd(9), rndRange(5, 50), rndRange(10, 100), times);
                }
            }
            vTaskDelay(pdMS_TO_TICKS(40));
        }
    }

    /* 复刻原版 MOTOR(c, t1, t2, times)：动 t1 ms、停 t2 ms，重复 times 次 */
    void DoMotor(int act, int onMs, int offMs, int times) {
        for (int i = 0; i < times; ++i) {
            ApplyAction(act);
            vTaskDelay(pdMS_TO_TICKS(onMs));
            ApplyAction(ACT_STOP);
            vTaskDelay(pdMS_TO_TICKS(offMs));
        }
    }

    void ApplyAction(int act) {
        int lf = 0, lb = 0, rf = 0, rb = 0;
        switch (act) {
            case ACT_STOP: break;
            case ACT_BACKWARD:    lf = 0; lb = 1; rf = 0; rb = 1; break;
            case ACT_FORWARD:     lf = 1; lb = 0; rf = 1; rb = 0; break;
            case ACT_LEFT:        lf = 0; lb = 1; rf = 1; rb = 0; break;
            case ACT_RIGHT:       lf = 1; lb = 0; rf = 0; rb = 1; break;
            case ACT_LEFT_BACK:   lf = 0; lb = 1; rf = 0; rb = 0; break;
            case ACT_RIGHT_BACK:  lf = 0; lb = 0; rf = 0; rb = 1; break;
            case ACT_LEFT_FWD:    lf = 1; lb = 0; rf = 0; rb = 0; break;
            case ACT_RIGHT_FWD:   lf = 0; lb = 0; rf = 1; rb = 0; break;
            default: break;
        }
        applyRaw(lf, lb, rf, rb);
    }

    /* rf/rb 是"逻辑前进"电平，写入 BIN 时取反（右轮物理反接） */
    void applyRaw(int lf, int lb, int rf, int rb) {
        gpio_set_level(M_AIN1, lf);
        gpio_set_level(M_AIN2, lb);
        gpio_set_level(M_BIN1, rf ? 0 : 1);
        gpio_set_level(M_BIN2, rb ? 0 : 1);
    }

    static int64_t NowMs() { return esp_timer_get_time() / 1000; }

    static int rnd(int n) {
        if (n <= 0) return 0;
        return static_cast<int>(esp_random() % static_cast<uint32_t>(n));
    }
    static int rndRange(int a, int b) {
        if (b <= a) return a;
        return a + rnd(b - a + 1);
    }

    Mode mode_ = MODE_CURIOUS;      /* 原版默认"好奇模式" */
    volatile bool manual_ = false;
    int manual_act_ = ACT_STOP;
    int64_t manual_end_ms_ = 0;
};
