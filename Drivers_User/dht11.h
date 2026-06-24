#ifndef DHT11_H
#define DHT11_H

#include "app_error.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief DHT11 温湿度数据。
 */
typedef struct {
  uint8_t temperature_c;  /**< 空气温度，单位：摄氏度。 */
  uint8_t humidity_pct;   /**< 空气湿度，单位：百分比。 */
} dht11_data_t;

/**
 * @brief 初始化 DHT11。
 *
 * 当前硬件使用开漏输出并外部/内部上拉，初始化只释放总线并等待稳定。
 *
 * @return APP_STATUS_OK 表示初始化成功。
 */
app_status_t dht11_init(void);

/**
 * @brief 读取 DHT11 温湿度。
 *
 * 该函数包含毫秒和微秒级等待，应在任务上下文调用，不要在中断中调用。
 *
 * @param data 输出温湿度数据。
 * @return APP_STATUS_OK 表示读取成功且校验通过。
 */
app_status_t dht11_read(dht11_data_t *data);

#ifdef __cplusplus
}
#endif

#endif /* DHT11_H */
