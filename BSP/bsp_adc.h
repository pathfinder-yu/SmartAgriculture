#ifndef BSP_ADC_H
#define BSP_ADC_H

#include "app_error.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 板级 ADC 通道。
 */
typedef enum {
  BSP_ADC_CHANNEL_SOIL = 0,  /**< 土壤湿度模拟输入，连接 ADC1_IN0。 */
  BSP_ADC_CHANNEL_COUNT
} bsp_adc_channel_t;

/**
 * @brief 初始化板级 ADC。
 *
 * STM32F1 ADC 建议在使用前执行一次校准。
 *
 * @return APP_STATUS_OK 表示初始化成功。
 */
app_status_t bsp_adc_init(void);

/**
 * @brief 读取 ADC 原始值。
 *
 * @param channel ADC 通道。
 * @param raw 输出原始值，12 位 ADC 范围通常为 0~4095。
 * @param timeout_ms 转换超时时间。
 * @return APP_STATUS_OK 表示读取成功。
 */
app_status_t bsp_adc_read_raw(bsp_adc_channel_t channel, uint16_t *raw,
                              uint32_t timeout_ms);

/**
 * @brief 多次采样并计算平均值。
 *
 * @param channel ADC 通道。
 * @param samples 采样次数，必须大于 0。
 * @param raw_avg 输出平均原始值。
 * @param timeout_ms 单次转换超时时间。
 * @return APP_STATUS_OK 表示读取成功。
 */
app_status_t bsp_adc_read_average(bsp_adc_channel_t channel, uint8_t samples,
                                  uint16_t *raw_avg, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* BSP_ADC_H */
