#ifndef BH1750_H
#define BH1750_H

#include "app_error.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化 BH1750 光照传感器。
 *
 * @return APP_STATUS_OK 表示初始化成功。
 */
app_status_t bh1750_init(void);

/**
 * @brief 读取一次光照强度。
 *
 * 当前使用单次高分辨率测量模式，函数内部会等待测量完成。
 *
 * @param lux 输出光照强度，单位：Lux。
 * @return APP_STATUS_OK 表示读取成功。
 */
app_status_t bh1750_read_lux(uint16_t *lux);

#ifdef __cplusplus
}
#endif

#endif /* BH1750_H */
