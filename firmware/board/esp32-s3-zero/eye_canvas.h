/*
 * EyeCanvas —— 给 FluxGarage RoboEyes 用的绘图适配层
 *
 * RoboEyes 原本依赖 Adafruit_GFX，只用到 4 个方法：
 *   clearDisplay() / fillRect() / fillRoundRect() / fillTriangle() / display()
 * 这里用 esp_lcd 的原生 1bpp 帧缓冲实现同样接口，直接把像素推给 SSD1306，
 * 不引入 Adafruit 库（省 flash，也避开和 xiaozhi Display 打架）。
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <climits>
#include <cstdint>
#include <cstring>

#include <esp_lcd_panel_ops.h>

#define EYE_MAX_W 128
#define EYE_MAX_H 64

class EyeCanvas {
public:
    explicit EyeCanvas(esp_lcd_panel_handle_t panel, int w = EYE_MAX_W, int h = EYE_MAX_H)
        : panel_(panel), width_(w), height_(h) {
        std::memset(buf_, 0, sizeof(buf_));
    }

    void clearDisplay() {
        std::memset(buf_, 0, sizeof(buf_));
    }

    void display() {
        if (panel_) {
            esp_lcd_panel_draw_bitmap(panel_, 0, 0, width_, height_, buf_);
        }
    }

    void fillRect(int x, int y, int w, int h, uint8_t color) {
        for (int yy = y; yy < y + h; ++yy) {
            for (int xx = x; xx < x + w; ++xx) {
                setPixel(xx, yy, color);
            }
        }
    }

    /* 圆角矩形：逐行算左右内缩量，用 sqrt 求圆角轮廓 */
    void fillRoundRect(int x, int y, int w, int h, int r, uint8_t color) {
        if (w <= 0 || h <= 0) return;
        if (r <= 0) {
            fillRect(x, y, w, h, color);
            return;
        }
        if (r > w / 2) r = w / 2;
        if (r > h / 2) r = h / 2;

        for (int dy = 0; dy < h; ++dy) {
            int inset = 0;
            if (dy < r) {
                float d = static_cast<float>(r - dy);
                inset = r - static_cast<int>(std::sqrt(static_cast<float>(r * r) - d * d));
            } else if (dy >= h - r) {
                float d = static_cast<float>(dy - (h - r - 1));
                inset = r - static_cast<int>(std::sqrt(static_cast<float>(r * r) - d * d));
            }
            for (int dx = inset; dx < w - inset; ++dx) {
                setPixel(x + dx, y + dy, color);
            }
        }
    }

    /* 三角形：扫描线填充 */
    void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t color) {
        int min_y = std::min({y0, y1, y2});
        int max_y = std::max({y0, y1, y2});
        for (int y = min_y; y <= max_y; ++y) {
            int xa = INT_MAX, xb = INT_MIN;
            scanEdge(x0, y0, x1, y1, y, &xa, &xb);
            scanEdge(x1, y1, x2, y2, y, &xa, &xb);
            scanEdge(x2, y2, x0, y0, y, &xa, &xb);
            if (xa <= xb) {
                for (int x = xa; x <= xb; ++x) setPixel(x, y, color);
            }
        }
    }

    void setPixel(int x, int y, uint8_t color) {
        if (x < 0 || x >= width_ || y < 0 || y >= height_) return;
        int index = (y >> 3) * width_ + x;   /* SSD1306 页格式：每 8 行一页 */
        uint8_t mask = static_cast<uint8_t>(1 << (y & 7));
        if (color) {
            buf_[index] |= mask;
        } else {
            buf_[index] &= static_cast<uint8_t>(~mask);
        }
    }

private:
    static void scanEdge(int x0, int y0, int x1, int y1, int y, int* xa, int* xb) {
        if (y0 == y1) return;                       /* 水平边跳过 */
        if (y < std::min(y0, y1) || y > std::max(y0, y1)) return;
        int x = x0 + static_cast<int>(static_cast<float>(y - y0) * (x1 - x0) /
                                      static_cast<float>(y1 - y0));
        if (x < *xa) *xa = x;
        if (x > *xb) *xb = x;
    }

    esp_lcd_panel_handle_t panel_;
    int width_;
    int height_;
    uint8_t buf_[EYE_MAX_W * EYE_MAX_H / 8];
};
