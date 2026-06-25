#include "ccs811.h"

#include "bsp_gpio.h"
#include "bsp_soft_i2c.h"
#include "bsp_time.h"

#include <stddef.h>

#define CCS811_I2C_BUS BSP_SOFT_I2C_BUS_CCS811
#define CCS811_ADDR_7BIT 0x5Au

#define CCS811_REG_STATUS 0x00u
#define CCS811_REG_MEAS_MODE 0x01u
#define CCS811_REG_ALG_RESULT_DATA 0x02u
#define CCS811_REG_HW_ID 0x20u
#define CCS811_REG_ERROR_ID 0xE0u
#define CCS811_REG_APP_START 0xF4u

#define CCS811_HW_ID_VALUE 0x81u

#define CCS811_STATUS_ERROR (1u << 0)
#define CCS811_STATUS_DATA_READY (1u << 3)
#define CCS811_STATUS_APP_VALID (1u << 4)
#define CCS811_STATUS_FW_MODE (1u << 7)

#define CCS811_MEAS_MODE_1S 0x10u
#define CCS811_WAKE_DELAY_US 1000u
#define CCS811_APP_START_DELAY_MS 100u
#define CCS811_BOOT_DELAY_MS 100u

static ccs811_diag_t s_ccs811_diag;

/**
 * @brief 记录 CCS811 诊断信息。
 *
 * @param stage 当前阶段。
 * @param status 当前状态码。
 */
static void ccs811_set_diag(ccs811_diag_stage_t stage, app_status_t status) {
  s_ccs811_diag.stage = stage;
  s_ccs811_diag.status = status;
}

/**
 * @brief 拉低 WAKE 并等待芯片可通信。
 *
 * 当前板级项目优先保证通信稳定，因此 CCS811 初始化成功后保持唤醒。
 */
static void ccs811_select(void) {
  (void)bsp_gpio_ccs811_wake(1u);
  bsp_time_delay_us(CCS811_WAKE_DELAY_US);
}

/**
 * @brief 保持 CCS811 唤醒。
 *
 * 部分 CCS811 模块在连续事务间频繁释放 WAKE 后会 NACK，故此处不拉高。
 */
static void ccs811_deselect(void) {
  (void)bsp_gpio_ccs811_wake(1u);
}

/**
 * @brief 读取 CCS811 寄存器。
 *
 * @param reg 寄存器地址。
 * @param data 接收缓冲区。
 * @param len 读取长度。
 * @return APP_STATUS_OK 表示读取成功。
 */
static app_status_t ccs811_read_reg(uint8_t reg, uint8_t *data, uint16_t len) {
  app_status_t status;

  ccs811_select();
  status = bsp_soft_i2c_write_read(CCS811_I2C_BUS, CCS811_ADDR_7BIT, &reg, 1u,
                                   data, len);
  ccs811_deselect();

  return status;
}

/**
 * @brief 写入 CCS811 单字节寄存器。
 *
 * @param reg 寄存器地址。
 * @param value 待写入值。
 * @return APP_STATUS_OK 表示写入成功。
 */
static app_status_t ccs811_write_reg_u8(uint8_t reg, uint8_t value) {
  uint8_t buffer[2];
  app_status_t status;

  buffer[0] = reg;
  buffer[1] = value;

  ccs811_select();
  status = bsp_soft_i2c_write(CCS811_I2C_BUS, CCS811_ADDR_7BIT, buffer,
                              sizeof(buffer));
  ccs811_deselect();

  return status;
}

/**
 * @brief 写入 CCS811 命令寄存器。
 *
 * @param command 命令寄存器地址。
 * @return APP_STATUS_OK 表示命令发送成功。
 */
static app_status_t ccs811_write_command(uint8_t command) {
  app_status_t status;

  ccs811_select();
  status = bsp_soft_i2c_write(CCS811_I2C_BUS, CCS811_ADDR_7BIT, &command, 1u);
  ccs811_deselect();

  return status;
}

/**
 * @brief 读取状态寄存器。
 *
 * @param status 输出状态寄存器值。
 * @return APP_STATUS_OK 表示读取成功。
 */
static app_status_t ccs811_read_status(uint8_t *status) {
  return ccs811_read_reg(CCS811_REG_STATUS, status, 1u);
}

/**
 * @brief 将 CCS811 错误状态映射为应用错误。
 *
 * @return APP_STATUS_PROTOCOL_ERROR 表示芯片报告内部错误。
 */
static app_status_t ccs811_get_error_status(void) {
  uint8_t error_id = 0u;

  (void)ccs811_read_reg(CCS811_REG_ERROR_ID, &error_id, 1u);
  s_ccs811_diag.error_id = error_id;

  return APP_STATUS_PROTOCOL_ERROR;
}

app_status_t ccs811_init(void) {
  uint8_t value = 0u;
  app_status_t status;

  status = bsp_soft_i2c_init(CCS811_I2C_BUS);
  if (status != APP_STATUS_OK) {
    ccs811_set_diag(CCS811_DIAG_STAGE_I2C_INIT, status);
    return status;
  }

  (void)bsp_gpio_ccs811_wake(1u);
  bsp_time_delay_ms(CCS811_BOOT_DELAY_MS);

  status = ccs811_read_reg(CCS811_REG_HW_ID, &value, 1u);
  if (status != APP_STATUS_OK) {
    ccs811_set_diag(CCS811_DIAG_STAGE_HW_ID_READ, status);
    return status;
  }
  s_ccs811_diag.hw_id = value;
  if (value != CCS811_HW_ID_VALUE) {
    ccs811_set_diag(CCS811_DIAG_STAGE_HW_ID_VALUE, APP_STATUS_IO_ERROR);
    return APP_STATUS_IO_ERROR;
  }

  status = ccs811_read_status(&value);
  if (status != APP_STATUS_OK) {
    ccs811_set_diag(CCS811_DIAG_STAGE_BOOT_STATUS, status);
    return status;
  }
  s_ccs811_diag.status_reg = value;
  if ((value & CCS811_STATUS_ERROR) != 0u) {
    ccs811_set_diag(CCS811_DIAG_STAGE_BOOT_ERROR, APP_STATUS_PROTOCOL_ERROR);
    return ccs811_get_error_status();
  }
  if ((value & CCS811_STATUS_APP_VALID) == 0u) {
    ccs811_set_diag(CCS811_DIAG_STAGE_APP_VALID, APP_STATUS_NOT_READY);
    return APP_STATUS_NOT_READY;
  }

  status = ccs811_write_command(CCS811_REG_APP_START);
  if (status != APP_STATUS_OK) {
    ccs811_set_diag(CCS811_DIAG_STAGE_APP_START, status);
    return status;
  }
  bsp_time_delay_ms(CCS811_APP_START_DELAY_MS);

  status = ccs811_read_status(&value);
  if (status != APP_STATUS_OK) {
    ccs811_set_diag(CCS811_DIAG_STAGE_APP_STATUS, status);
    return status;
  }
  s_ccs811_diag.status_reg = value;
  if ((value & CCS811_STATUS_FW_MODE) == 0u) {
    ccs811_set_diag(CCS811_DIAG_STAGE_FW_MODE, APP_STATUS_NOT_READY);
    return APP_STATUS_NOT_READY;
  }

  status = ccs811_write_reg_u8(CCS811_REG_MEAS_MODE, CCS811_MEAS_MODE_1S);
  if (status != APP_STATUS_OK) {
    ccs811_set_diag(CCS811_DIAG_STAGE_MEAS_MODE, status);
    return status;
  }

  ccs811_set_diag(CCS811_DIAG_STAGE_NONE, APP_STATUS_OK);
  return APP_STATUS_OK;
}

app_status_t ccs811_read_data(ccs811_data_t *data) {
  uint8_t buffer[8];
  uint8_t status_reg = 0u;
  app_status_t status;

  if (data == NULL) {
    return APP_STATUS_INVALID_ARG;
  }

  status = ccs811_read_status(&status_reg);
  if (status != APP_STATUS_OK) {
    ccs811_set_diag(CCS811_DIAG_STAGE_READ_STATUS, status);
    return status;
  }
  s_ccs811_diag.status_reg = status_reg;
  if ((status_reg & CCS811_STATUS_ERROR) != 0u) {
    ccs811_set_diag(CCS811_DIAG_STAGE_READ_ERROR, APP_STATUS_PROTOCOL_ERROR);
    return ccs811_get_error_status();
  }
  if ((status_reg & CCS811_STATUS_DATA_READY) == 0u) {
    ccs811_set_diag(CCS811_DIAG_STAGE_DATA_NOT_READY, APP_STATUS_NOT_READY);
    return APP_STATUS_NOT_READY;
  }

  status = ccs811_read_reg(CCS811_REG_ALG_RESULT_DATA, buffer, sizeof(buffer));
  if (status != APP_STATUS_OK) {
    ccs811_set_diag(CCS811_DIAG_STAGE_READ_DATA, status);
    return status;
  }
  if ((buffer[4] & CCS811_STATUS_ERROR) != 0u) {
    ccs811_set_diag(CCS811_DIAG_STAGE_DATA_ERROR, APP_STATUS_PROTOCOL_ERROR);
    return ccs811_get_error_status();
  }
  s_ccs811_diag.status_reg = buffer[4];

  data->eco2_ppm = (uint16_t)(((uint16_t)buffer[0] << 8u) | buffer[1]);
  data->tvoc_ppb = (uint16_t)(((uint16_t)buffer[2] << 8u) | buffer[3]);

  ccs811_set_diag(CCS811_DIAG_STAGE_NONE, APP_STATUS_OK);
  return APP_STATUS_OK;
}

app_status_t ccs811_get_diag(ccs811_diag_t *diag) {
  if (diag == NULL) {
    return APP_STATUS_INVALID_ARG;
  }

  *diag = s_ccs811_diag;
  return APP_STATUS_OK;
}
