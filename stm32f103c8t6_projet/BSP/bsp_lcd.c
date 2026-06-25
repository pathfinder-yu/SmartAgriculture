#include "bsp_lcd.h"

#include "main.h"

static void bsp_lcd_cs_write(GPIO_PinState state) {
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, state);
}

static void bsp_lcd_dc_write(GPIO_PinState state) {
  HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, state);
}

static void bsp_lcd_scl_write(GPIO_PinState state) {
  HAL_GPIO_WritePin(LCD_SCL_GPIO_Port, LCD_SCL_Pin, state);
}

static void bsp_lcd_sda_write(GPIO_PinState state) {
  HAL_GPIO_WritePin(LCD_SDA_GPIO_Port, LCD_SDA_Pin, state);
}

/**
 * @brief 通过模拟 SPI 写入 1 字节。
 *
 * LCD 只需要 MOSI/SCLK 单向写入，未使用 MISO。
 *
 * @param data 待发送字节。
 */
static void bsp_lcd_write_bus(uint8_t data) {
  uint8_t i;

  bsp_lcd_cs_write(GPIO_PIN_RESET);
  for (i = 0u; i < 8u; i++) {
    bsp_lcd_scl_write(GPIO_PIN_RESET);
    bsp_lcd_sda_write(((data & 0x80u) != 0u) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    bsp_lcd_scl_write(GPIO_PIN_SET);
    data <<= 1u;
  }
  bsp_lcd_cs_write(GPIO_PIN_SET);
}

app_status_t bsp_lcd_init(void) {
  bsp_lcd_cs_write(GPIO_PIN_SET);
  bsp_lcd_dc_write(GPIO_PIN_SET);
  bsp_lcd_scl_write(GPIO_PIN_SET);
  bsp_lcd_sda_write(GPIO_PIN_SET);
  bsp_lcd_reset(0u);
  bsp_lcd_backlight(0u);

  return APP_STATUS_OK;
}

void bsp_lcd_reset(uint8_t active) {
  HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin,
                    (active != 0u) ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

void bsp_lcd_backlight(uint8_t on) {
  HAL_GPIO_WritePin(LCD_BL_GPIO_Port, LCD_BL_Pin,
                    (on != 0u) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void bsp_lcd_write_command(uint8_t command) {
  bsp_lcd_dc_write(GPIO_PIN_RESET);
  bsp_lcd_write_bus(command);
  bsp_lcd_dc_write(GPIO_PIN_SET);
}

void bsp_lcd_write_data8(uint8_t data) {
  bsp_lcd_dc_write(GPIO_PIN_SET);
  bsp_lcd_write_bus(data);
}

void bsp_lcd_write_data16(uint16_t data) {
  bsp_lcd_write_data8((uint8_t)((data >> 8u) & 0xFFu));
  bsp_lcd_write_data8((uint8_t)(data & 0xFFu));
}
