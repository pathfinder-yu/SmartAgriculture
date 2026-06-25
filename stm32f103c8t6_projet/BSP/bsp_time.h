#ifndef BSP_TIME_H
#define BSP_TIME_H

#include "app_error.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化板级时间基准。
 *
 * 当前实现使用 Cortex-M3 DWT CYCCNT 作为微秒延时计数器。
 *
 * @return APP_STATUS_OK 表示初始化成功。
 */
app_status_t bsp_time_init(void);

/**
 * @brief 获取系统毫秒 tick。
 *
 * @return HAL 系统 tick，单位：毫秒。
 */
uint32_t bsp_time_get_ms(void);

/**
 * @brief 毫秒级延时。
 *
 * 在 FreeRTOS 任务中优先使用 osDelay；该函数主要给 BSP/驱动层使用。
 *
 * @param ms 延时时间，单位：毫秒。
 */
void bsp_time_delay_ms(uint32_t ms);

/**
 * @brief 微秒级忙等延时。
 *
 * 适合 DHT11、软件 I2C 等短时序场景，不建议用于长时间等待。
 *
 * @param us 延时时间，单位：微秒。
 */
void bsp_time_delay_us(uint32_t us);

#ifdef __cplusplus
}
#endif

#endif /* BSP_TIME_H */
