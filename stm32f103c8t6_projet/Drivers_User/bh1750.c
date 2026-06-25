#include "bh1750.h"

#include "bsp_soft_i2c.h"
#include "bsp_time.h"

#include <stddef.h>

#define BH1750_I2C_BUS BSP_SOFT_I2C_BUS_BH1750
#define BH1750_ADDR_7BIT 0x23u

#define BH1750_CMD_POWER_ON 0x01u
#define BH1750_CMD_RESET 0x07u
#define BH1750_CMD_ONE_TIME_HIGH_RES 0x20u

#define BH1750_MEASURE_DELAY_MS 180u

/**
 * @brief 向 BH1750 写入单字节命令。
 *
 * @param command BH1750 命令字。
 * @return APP_STATUS_OK 表示发送成功。
 */
static app_status_t bh1750_write_command(uint8_t command) {
  return bsp_soft_i2c_write(BH1750_I2C_BUS, BH1750_ADDR_7BIT, &command, 1u);
}

app_status_t bh1750_init(void) {
  app_status_t status;

  status = bsp_soft_i2c_init(BH1750_I2C_BUS);
  if (status != APP_STATUS_OK) {
    return status;
  }

  status = bh1750_write_command(BH1750_CMD_POWER_ON);
  if (status != APP_STATUS_OK) {
    return status;
  }

  return bh1750_write_command(BH1750_CMD_RESET);
}

app_status_t bh1750_read_lux(uint16_t *lux) {
  uint8_t buffer[2];
  uint16_t raw;
  uint32_t lux_value;
  app_status_t status;

  if (lux == NULL) {
    return APP_STATUS_INVALID_ARG;
  }

  status = bh1750_write_command(BH1750_CMD_ONE_TIME_HIGH_RES);
  if (status != APP_STATUS_OK) {
    return status;
  }

  bsp_time_delay_ms(BH1750_MEASURE_DELAY_MS);

  status = bsp_soft_i2c_read(BH1750_I2C_BUS, BH1750_ADDR_7BIT, buffer,
                             sizeof(buffer));
  if (status != APP_STATUS_OK) {
    return status;
  }

  raw = (uint16_t)(((uint16_t)buffer[0] << 8u) | buffer[1]);
  lux_value = ((uint32_t)raw * 10u + 6u) / 12u;
  if (lux_value > 65535u) {
    lux_value = 65535u;
  }

  *lux = (uint16_t)lux_value;
  return APP_STATUS_OK;
}
