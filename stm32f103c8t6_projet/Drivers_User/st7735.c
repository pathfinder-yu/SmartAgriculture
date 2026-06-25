#include "st7735.h"

#include "bsp_lcd.h"
#include "bsp_time.h"

#include <stddef.h>

#define ST7735_X_OFFSET 2u
#define ST7735_Y_OFFSET 1u
#define ST7735_CHAR_W 5u
#define ST7735_CHAR_H 7u
#define ST7735_CHAR_SPACING 1u

static const uint8_t s_font_space[5] = {0x00, 0x00, 0x00, 0x00, 0x00};

/**
 * @brief 获取 5x7 ASCII 字模。
 *
 * 只保留状态页需要的字符，减少 Flash 占用。
 *
 * @param ch ASCII 字符。
 * @return 5 字节列扫描字模。
 */
static const uint8_t *st7735_font_get(char ch) {
  static const uint8_t font_0[5] = {0x3E, 0x51, 0x49, 0x45, 0x3E};
  static const uint8_t font_1[5] = {0x00, 0x42, 0x7F, 0x40, 0x00};
  static const uint8_t font_2[5] = {0x42, 0x61, 0x51, 0x49, 0x46};
  static const uint8_t font_3[5] = {0x21, 0x41, 0x45, 0x4B, 0x31};
  static const uint8_t font_4[5] = {0x18, 0x14, 0x12, 0x7F, 0x10};
  static const uint8_t font_5[5] = {0x27, 0x45, 0x45, 0x45, 0x39};
  static const uint8_t font_6[5] = {0x3C, 0x4A, 0x49, 0x49, 0x30};
  static const uint8_t font_7[5] = {0x01, 0x71, 0x09, 0x05, 0x03};
  static const uint8_t font_8[5] = {0x36, 0x49, 0x49, 0x49, 0x36};
  static const uint8_t font_9[5] = {0x06, 0x49, 0x49, 0x29, 0x1E};
  static const uint8_t font_a[5] = {0x7E, 0x11, 0x11, 0x11, 0x7E};
  static const uint8_t font_b[5] = {0x7F, 0x49, 0x49, 0x49, 0x36};
  static const uint8_t font_c[5] = {0x3E, 0x41, 0x41, 0x41, 0x22};
  static const uint8_t font_d[5] = {0x7F, 0x41, 0x41, 0x22, 0x1C};
  static const uint8_t font_e[5] = {0x7F, 0x49, 0x49, 0x49, 0x41};
  static const uint8_t font_f[5] = {0x7F, 0x09, 0x09, 0x09, 0x01};
  static const uint8_t font_g[5] = {0x3E, 0x41, 0x49, 0x49, 0x7A};
  static const uint8_t font_h[5] = {0x7F, 0x08, 0x08, 0x08, 0x7F};
  static const uint8_t font_i[5] = {0x00, 0x41, 0x7F, 0x41, 0x00};
  static const uint8_t font_l[5] = {0x7F, 0x40, 0x40, 0x40, 0x40};
  static const uint8_t font_m[5] = {0x7F, 0x02, 0x0C, 0x02, 0x7F};
  static const uint8_t font_n[5] = {0x7F, 0x04, 0x08, 0x10, 0x7F};
  static const uint8_t font_o[5] = {0x3E, 0x41, 0x41, 0x41, 0x3E};
  static const uint8_t font_p[5] = {0x7F, 0x09, 0x09, 0x09, 0x06};
  static const uint8_t font_r[5] = {0x7F, 0x09, 0x19, 0x29, 0x46};
  static const uint8_t font_s[5] = {0x46, 0x49, 0x49, 0x49, 0x31};
  static const uint8_t font_t[5] = {0x01, 0x01, 0x7F, 0x01, 0x01};
  static const uint8_t font_u[5] = {0x3F, 0x40, 0x40, 0x40, 0x3F};
  static const uint8_t font_v[5] = {0x1F, 0x20, 0x40, 0x20, 0x1F};
  static const uint8_t font_x[5] = {0x63, 0x14, 0x08, 0x14, 0x63};
  static const uint8_t font_y[5] = {0x07, 0x08, 0x70, 0x08, 0x07};
  static const uint8_t font_colon[5] = {0x00, 0x36, 0x36, 0x00, 0x00};
  static const uint8_t font_percent[5] = {0x62, 0x64, 0x08, 0x13, 0x23};
  static const uint8_t font_minus[5] = {0x08, 0x08, 0x08, 0x08, 0x08};
  static const uint8_t font_dot[5] = {0x00, 0x60, 0x60, 0x00, 0x00};

  switch (ch) {
  case '0':
    return font_0;
  case '1':
    return font_1;
  case '2':
    return font_2;
  case '3':
    return font_3;
  case '4':
    return font_4;
  case '5':
    return font_5;
  case '6':
    return font_6;
  case '7':
    return font_7;
  case '8':
    return font_8;
  case '9':
    return font_9;
  case 'A':
    return font_a;
  case 'B':
    return font_b;
  case 'C':
    return font_c;
  case 'D':
    return font_d;
  case 'E':
    return font_e;
  case 'F':
    return font_f;
  case 'G':
    return font_g;
  case 'H':
    return font_h;
  case 'I':
    return font_i;
  case 'L':
    return font_l;
  case 'M':
    return font_m;
  case 'N':
    return font_n;
  case 'O':
    return font_o;
  case 'P':
    return font_p;
  case 'R':
    return font_r;
  case 'S':
    return font_s;
  case 'T':
    return font_t;
  case 'U':
    return font_u;
  case 'V':
    return font_v;
  case 'X':
    return font_x;
  case 'Y':
    return font_y;
  case ':':
    return font_colon;
  case '%':
    return font_percent;
  case '-':
    return font_minus;
  case '.':
    return font_dot;
  default:
    return s_font_space;
  }
}

static void st7735_write_cmd(uint8_t cmd) { bsp_lcd_write_command(cmd); }

static void st7735_write_data8(uint8_t data) { bsp_lcd_write_data8(data); }

static void st7735_write_data16(uint16_t data) { bsp_lcd_write_data16(data); }

/**
 * @brief 设置 LCD 显存写入窗口。
 *
 * @param x1 起始 X 坐标。
 * @param y1 起始 Y 坐标。
 * @param x2 结束 X 坐标。
 * @param y2 结束 Y 坐标。
 */
static void st7735_set_window(uint16_t x1, uint16_t y1, uint16_t x2,
                              uint16_t y2) {
  st7735_write_cmd(0x2Au);
  st7735_write_data16((uint16_t)(x1 + ST7735_X_OFFSET));
  st7735_write_data16((uint16_t)(x2 + ST7735_X_OFFSET));

  st7735_write_cmd(0x2Bu);
  st7735_write_data16((uint16_t)(y1 + ST7735_Y_OFFSET));
  st7735_write_data16((uint16_t)(y2 + ST7735_Y_OFFSET));

  st7735_write_cmd(0x2Cu);
}

/**
 * @brief 写入一组 ST7735 初始化数据。
 *
 * @param cmd 命令。
 * @param data 数据数组。
 * @param len 数据长度。
 */
static void st7735_write_command_data(uint8_t cmd, const uint8_t *data,
                                      uint8_t len) {
  uint8_t i;

  st7735_write_cmd(cmd);
  for (i = 0u; i < len; i++) {
    st7735_write_data8(data[i]);
  }
}

app_status_t st7735_init(void) {
  static const uint8_t frmctr[] = {0x05, 0x3C, 0x3C};
  static const uint8_t invctr[] = {0x03};
  static const uint8_t pwctr1[] = {0x28, 0x08, 0x04};
  static const uint8_t pwctr2[] = {0xC0};
  static const uint8_t pwctr3[] = {0x0D, 0x00};
  static const uint8_t pwctr4[] = {0x8D, 0x2A};
  static const uint8_t pwctr5[] = {0x8D, 0xEE};
  static const uint8_t vmctr1[] = {0x1A};
  static const uint8_t madctl[] = {0xC0};
  static const uint8_t colmod[] = {0x05};

  if (bsp_lcd_init() != APP_STATUS_OK) {
    return APP_STATUS_IO_ERROR;
  }

  bsp_lcd_reset(1u);
  bsp_time_delay_ms(100u);
  bsp_lcd_reset(0u);
  bsp_time_delay_ms(100u);
  bsp_lcd_backlight(1u);

  st7735_write_cmd(0x11u);
  bsp_time_delay_ms(120u);

  st7735_write_command_data(0xB1u, frmctr, sizeof(frmctr));
  st7735_write_command_data(0xB2u, frmctr, sizeof(frmctr));
  st7735_write_cmd(0xB3u);
  st7735_write_data8(0x05u);
  st7735_write_data8(0x3Cu);
  st7735_write_data8(0x3Cu);
  st7735_write_data8(0x05u);
  st7735_write_data8(0x3Cu);
  st7735_write_data8(0x3Cu);
  st7735_write_command_data(0xB4u, invctr, sizeof(invctr));
  st7735_write_command_data(0xC0u, pwctr1, sizeof(pwctr1));
  st7735_write_command_data(0xC1u, pwctr2, sizeof(pwctr2));
  st7735_write_command_data(0xC2u, pwctr3, sizeof(pwctr3));
  st7735_write_command_data(0xC3u, pwctr4, sizeof(pwctr4));
  st7735_write_command_data(0xC4u, pwctr5, sizeof(pwctr5));
  st7735_write_command_data(0xC5u, vmctr1, sizeof(vmctr1));
  st7735_write_command_data(0x36u, madctl, sizeof(madctl));
  st7735_write_command_data(0x3Au, colmod, sizeof(colmod));
  st7735_write_cmd(0x29u);
  bsp_time_delay_ms(20u);
  st7735_clear(ST7735_COLOR_BLACK);

  return APP_STATUS_OK;
}

void st7735_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                      uint16_t color) {
  uint32_t count;

  if ((x >= ST7735_WIDTH) || (y >= ST7735_HEIGHT) || (w == 0u) ||
      (h == 0u)) {
    return;
  }

  if ((x + w) > ST7735_WIDTH) {
    w = (uint16_t)(ST7735_WIDTH - x);
  }
  if ((y + h) > ST7735_HEIGHT) {
    h = (uint16_t)(ST7735_HEIGHT - y);
  }

  st7735_set_window(x, y, (uint16_t)(x + w - 1u), (uint16_t)(y + h - 1u));
  count = (uint32_t)w * h;
  while (count > 0u) {
    st7735_write_data16(color);
    count--;
  }
}

void st7735_clear(uint16_t color) {
  st7735_fill_rect(0u, 0u, ST7735_WIDTH, ST7735_HEIGHT, color);
}

/**
 * @brief 绘制单个 ASCII 字符。
 *
 * @param x 起始 X 坐标。
 * @param y 起始 Y 坐标。
 * @param ch ASCII 字符。
 * @param fg 前景色。
 * @param bg 背景色。
 * @param scale 放大倍数。
 */
static void st7735_draw_char(uint16_t x, uint16_t y, char ch, uint16_t fg,
                             uint16_t bg, uint8_t scale) {
  const uint8_t *glyph = st7735_font_get(ch);
  uint8_t col;
  uint8_t row;

  if (scale == 0u) {
    scale = 1u;
  }

  for (col = 0u; col < ST7735_CHAR_W; col++) {
    for (row = 0u; row < ST7735_CHAR_H; row++) {
      uint16_t color =
          ((glyph[col] & (uint8_t)(1u << row)) != 0u) ? fg : bg;
      st7735_fill_rect((uint16_t)(x + (col * scale)),
                       (uint16_t)(y + (row * scale)), scale, scale, color);
    }
  }

  st7735_fill_rect((uint16_t)(x + (ST7735_CHAR_W * scale)), y, scale,
                   (uint16_t)(ST7735_CHAR_H * scale), bg);
}

void st7735_draw_string(uint16_t x, uint16_t y, const char *text, uint16_t fg,
                        uint16_t bg, uint8_t scale) {
  uint16_t cursor_x = x;
  uint16_t step;

  if (text == NULL) {
    return;
  }

  if (scale == 0u) {
    scale = 1u;
  }
  step = (uint16_t)((ST7735_CHAR_W + ST7735_CHAR_SPACING) * scale);

  while ((*text != '\0') && ((cursor_x + step) <= ST7735_WIDTH)) {
    st7735_draw_char(cursor_x, y, *text, fg, bg, scale);
    cursor_x = (uint16_t)(cursor_x + step);
    text++;
  }
}

void st7735_draw_u32(uint16_t x, uint16_t y, uint32_t value, uint16_t fg,
                     uint16_t bg, uint8_t scale) {
  char buffer[11];
  uint8_t pos = sizeof(buffer);

  buffer[--pos] = '\0';
  do {
    buffer[--pos] = (char)('0' + (value % 10u));
    value /= 10u;
  } while ((value > 0u) && (pos > 0u));

  st7735_draw_string(x, y, &buffer[pos], fg, bg, scale);
}
