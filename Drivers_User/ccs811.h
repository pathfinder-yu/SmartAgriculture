#ifndef CCS811_H
#define CCS811_H

#include "app_error.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief CCS811 空气质量数据。
 */
typedef struct {
  uint16_t eco2_ppm; /**< 等效 CO2，单位：ppm。 */
  uint16_t tvoc_ppb; /**< 总挥发性有机物，单位：ppb。 */
} ccs811_data_t;

/**
 * @brief 初始化 CCS811。
 *
 * 初始化流程包括硬件 ID 检查、启动应用固件、配置 1s 测量模式。
 *
 * @return APP_STATUS_OK 表示初始化成功。
 */
app_status_t ccs811_init(void);

/**
 * @brief 读取 CCS811 eCO2 和 TVOC。
 *
 * @param data 输出空气质量数据。
 * @return APP_STATUS_OK 表示读取成功。
 */
app_status_t ccs811_read_data(ccs811_data_t *data);

#ifdef __cplusplus
}
#endif

#endif /* CCS811_H */
