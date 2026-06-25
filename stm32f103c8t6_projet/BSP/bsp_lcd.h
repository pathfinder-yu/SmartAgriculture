#ifndef BSP_LCD_H
#define BSP_LCD_H

#include "app_error.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化 LCD 板级接口。
 *
 * CubeMX 已完成 GPIO 模式配置，本函数只设置空闲电平。
 *
 * @return APP_STATUS_OK 表示初始化成功。
 */
app_status_t bsp_lcd_init(void);

/**
 * @brief 控制 LCD 硬件复位引脚。
 *
 * @param active 0 表示释放复位，非 0 表示进入复位。
 */
void bsp_lcd_reset(uint8_t active);

/**
 * @brief 控制 LCD 背光。
 *
 * @param on 0 表示关闭，非 0 表示打开。
 */
void bsp_lcd_backlight(uint8_t on);

/**
 * @brief 写 LCD 命令字节。
 *
 * @param command 命令字节。
 */
void bsp_lcd_write_command(uint8_t command);

/**
 * @brief 写 LCD 8 位数据。
 *
 * @param data 数据字节。
 */
void bsp_lcd_write_data8(uint8_t data);

/**
 * @brief 写 LCD 16 位 RGB565 数据。
 *
 * @param data RGB565 数据，高字节先发。
 */
void bsp_lcd_write_data16(uint16_t data);

#ifdef __cplusplus
}
#endif

#endif /* BSP_LCD_H */
