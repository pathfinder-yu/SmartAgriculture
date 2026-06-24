#ifndef BSP_GPIO_H
#define BSP_GPIO_H

#include "app_error.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 板级数字输出通道。
 */
typedef enum {
  BSP_GPIO_OUTPUT_BEEP = 0,       /**< 有源蜂鸣器。 */
  BSP_GPIO_OUTPUT_FAN,            /**< 风扇继电器/驱动。 */
  BSP_GPIO_OUTPUT_PUMP,           /**< 水泵继电器/驱动。 */
  BSP_GPIO_OUTPUT_LIGHT,          /**< 补光灯驱动。 */
  BSP_GPIO_OUTPUT_LCD_BACKLIGHT,  /**< LCD 背光。 */
  BSP_GPIO_OUTPUT_COUNT
} bsp_gpio_output_t;

/**
 * @brief 板级按键通道。
 */
typedef enum {
  BSP_GPIO_KEY_1 = 0,  /**< KEY1，原理图连接 PA8。 */
  BSP_GPIO_KEY_2,      /**< KEY2，原理图连接 PA12。 */
  BSP_GPIO_KEY_3,      /**< KEY3，原理图连接 PC14。 */
  BSP_GPIO_KEY_4,      /**< KEY4，原理图连接 PC15。 */
  BSP_GPIO_KEY_5,      /**< KEY5，原理图连接 PA15。 */
  BSP_GPIO_KEY_COUNT
} bsp_gpio_key_t;

/**
 * @brief 初始化板级 GPIO 安全输出状态。
 *
 * 所有执行器默认关闭，避免上电误动作。
 */
void bsp_gpio_init_safe_state(void);

/**
 * @brief 设置板级输出状态。
 *
 * @param output 输出通道。
 * @param on 0 表示关闭，非 0 表示打开。
 * @return APP_STATUS_OK 表示设置成功。
 */
app_status_t bsp_gpio_output_write(bsp_gpio_output_t output, uint8_t on);

/**
 * @brief 读取按键是否按下。
 *
 * 按键硬件为上拉输入，按下为低电平。
 *
 * @param key 按键通道。
 * @return 1 表示按下，0 表示未按下或参数非法。
 */
uint8_t bsp_gpio_key_is_pressed(bsp_gpio_key_t key);

/**
 * @brief 控制 CCS811 WAKE 引脚。
 *
 * CCS811 的 WAKE 为低电平有效，通信前拉低，空闲时可拉高降低功耗。
 *
 * @param awake 0 表示休眠/释放，非 0 表示唤醒。
 * @return APP_STATUS_OK 表示设置成功。
 */
app_status_t bsp_gpio_ccs811_wake(uint8_t awake);

#ifdef __cplusplus
}
#endif

#endif /* BSP_GPIO_H */
