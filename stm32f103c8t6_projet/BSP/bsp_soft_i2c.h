#ifndef BSP_SOFT_I2C_H
#define BSP_SOFT_I2C_H

#include "app_error.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 软件 I2C 总线编号。
 */
typedef enum {
  BSP_SOFT_I2C_BUS_BH1750 = 0, /**< BH1750 光照传感器总线。 */
  BSP_SOFT_I2C_BUS_CCS811,     /**< CCS811 空气质量传感器总线。 */
  BSP_SOFT_I2C_BUS_COUNT
} bsp_soft_i2c_bus_t;

/**
 * @brief 初始化软件 I2C 总线。
 *
 * CubeMX 已将引脚配置为开漏输出和上拉，本函数负责释放总线为空闲高电平。
 *
 * @param bus 软件 I2C 总线编号。
 * @return APP_STATUS_OK 表示初始化成功。
 */
app_status_t bsp_soft_i2c_init(bsp_soft_i2c_bus_t bus);

/**
 * @brief 向 I2C 从设备写入数据。
 *
 * @param bus 软件 I2C 总线编号。
 * @param addr_7bit 从设备 7 位地址。
 * @param data 待发送数据缓冲区。
 * @param len 待发送数据长度。
 * @return APP_STATUS_OK 表示写入成功。
 */
app_status_t bsp_soft_i2c_write(bsp_soft_i2c_bus_t bus, uint8_t addr_7bit,
                                const uint8_t *data, uint16_t len);

/**
 * @brief 从 I2C 从设备读取数据。
 *
 * @param bus 软件 I2C 总线编号。
 * @param addr_7bit 从设备 7 位地址。
 * @param data 接收数据缓冲区。
 * @param len 期望读取数据长度。
 * @return APP_STATUS_OK 表示读取成功。
 */
app_status_t bsp_soft_i2c_read(bsp_soft_i2c_bus_t bus, uint8_t addr_7bit,
                               uint8_t *data, uint16_t len);

/**
 * @brief 先写后读一次 I2C 事务。
 *
 * 常用于寄存器型器件：先写寄存器地址，再重复起始读取数据。
 *
 * @param bus 软件 I2C 总线编号。
 * @param addr_7bit 从设备 7 位地址。
 * @param tx_data 待发送数据缓冲区，可为 NULL。
 * @param tx_len 待发送数据长度。
 * @param rx_data 接收数据缓冲区，可为 NULL。
 * @param rx_len 期望读取数据长度。
 * @return APP_STATUS_OK 表示事务成功。
 */
app_status_t bsp_soft_i2c_write_read(bsp_soft_i2c_bus_t bus, uint8_t addr_7bit,
                                     const uint8_t *tx_data, uint16_t tx_len,
                                     uint8_t *rx_data, uint16_t rx_len);

#ifdef __cplusplus
}
#endif

#endif /* BSP_SOFT_I2C_H */
