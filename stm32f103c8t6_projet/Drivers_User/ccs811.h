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
 * @brief CCS811 诊断阶段。
 */
typedef enum {
  CCS811_DIAG_STAGE_NONE = 0,      /**< 无错误。 */
  CCS811_DIAG_STAGE_I2C_INIT,      /**< 软件 I2C 初始化阶段。 */
  CCS811_DIAG_STAGE_HW_ID_READ,    /**< 读取硬件 ID 阶段。 */
  CCS811_DIAG_STAGE_HW_ID_VALUE,   /**< 硬件 ID 数值不匹配。 */
  CCS811_DIAG_STAGE_BOOT_STATUS,   /**< 读取启动状态阶段。 */
  CCS811_DIAG_STAGE_BOOT_ERROR,    /**< 启动状态报告错误。 */
  CCS811_DIAG_STAGE_APP_VALID,     /**< 应用固件未就绪。 */
  CCS811_DIAG_STAGE_APP_START,     /**< 发送 APP_START 阶段。 */
  CCS811_DIAG_STAGE_APP_STATUS,    /**< 读取 APP 启动状态阶段。 */
  CCS811_DIAG_STAGE_FW_MODE,       /**< 未进入 APP 固件模式。 */
  CCS811_DIAG_STAGE_MEAS_MODE,     /**< 配置测量模式阶段。 */
  CCS811_DIAG_STAGE_READ_STATUS,   /**< 读取测量状态阶段。 */
  CCS811_DIAG_STAGE_READ_ERROR,    /**< 测量状态报告错误。 */
  CCS811_DIAG_STAGE_DATA_NOT_READY,/**< 数据未就绪。 */
  CCS811_DIAG_STAGE_READ_DATA,     /**< 读取测量数据阶段。 */
  CCS811_DIAG_STAGE_DATA_ERROR     /**< 测量数据报告错误。 */
} ccs811_diag_stage_t;

/**
 * @brief CCS811 最近一次诊断信息。
 */
typedef struct {
  ccs811_diag_stage_t stage; /**< 最近一次失败或状态阶段。 */
  app_status_t status;       /**< 最近一次应用状态码。 */
  uint8_t hw_id;             /**< 最近读取到的硬件 ID。 */
  uint8_t status_reg;        /**< 最近读取到的 STATUS 寄存器。 */
  uint8_t error_id;          /**< 最近读取到的 ERROR_ID 寄存器。 */
} ccs811_diag_t;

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

/**
 * @brief 获取 CCS811 最近一次诊断信息。
 *
 * @param diag 输出诊断信息。
 * @return APP_STATUS_OK 表示获取成功。
 */
app_status_t ccs811_get_diag(ccs811_diag_t *diag);

#ifdef __cplusplus
}
#endif

#endif /* CCS811_H */
