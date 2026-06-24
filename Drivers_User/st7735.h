#ifndef ST7735_H
#define ST7735_H

#include "app_error.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ST7735_WIDTH 128u
#define ST7735_HEIGHT 160u

#define ST7735_COLOR_BLACK 0x0000u
#define ST7735_COLOR_WHITE 0xFFFFu
#define ST7735_COLOR_RED 0xF800u
#define ST7735_COLOR_GREEN 0x07E0u
#define ST7735_COLOR_BLUE 0x001Fu
#define ST7735_COLOR_CYAN 0x07FFu
#define ST7735_COLOR_YELLOW 0xFFE0u
#define ST7735_COLOR_GRAY 0x8410u
#define ST7735_COLOR_DARK 0x2104u

/**
 * @brief 初始化 ST7735S LCD。
 *
 * @return APP_STATUS_OK 表示初始化成功。
 */
app_status_t st7735_init(void);

/**
 * @brief 清屏。
 *
 * @param color RGB565 背景色。
 */
void st7735_clear(uint16_t color);

/**
 * @brief 填充矩形区域。
 *
 * @param x 起始 X 坐标。
 * @param y 起始 Y 坐标。
 * @param w 宽度。
 * @param h 高度。
 * @param color RGB565 颜色。
 */
void st7735_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                      uint16_t color);

/**
 * @brief 绘制 ASCII 字符串。
 *
 * 当前字体为 5x7 点阵，scale 控制整数倍放大。
 *
 * @param x 起始 X 坐标。
 * @param y 起始 Y 坐标。
 * @param text 以 '\0' 结尾的 ASCII 字符串。
 * @param fg 前景色。
 * @param bg 背景色。
 * @param scale 放大倍数，0 会按 1 处理。
 */
void st7735_draw_string(uint16_t x, uint16_t y, const char *text, uint16_t fg,
                        uint16_t bg, uint8_t scale);

/**
 * @brief 绘制无符号整数。
 *
 * @param x 起始 X 坐标。
 * @param y 起始 Y 坐标。
 * @param value 数值。
 * @param fg 前景色。
 * @param bg 背景色。
 * @param scale 放大倍数。
 */
void st7735_draw_u32(uint16_t x, uint16_t y, uint32_t value, uint16_t fg,
                     uint16_t bg, uint8_t scale);

#ifdef __cplusplus
}
#endif

#endif /* ST7735_H */
