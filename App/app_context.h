#ifndef APP_CONTEXT_H
#define APP_CONTEXT_H

#include "app_error.h"
#include "app_types.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 应用层共享系统状态。 */
extern app_system_state_t g_app_state;

/**
 * @brief 通过 USART1 输出短文本。
 *
 * 仅用于关键阶段调试，不创建日志任务，不做周期性大输出。
 *
 * @param text 待输出字符串。
 */
void app_debug_write(const char *text);

/**
 * @brief 通过 USART1 输出无符号整数。
 *
 * @param value 待输出数值。
 */
void app_debug_write_u32(uint32_t value);

/**
 * @brief 通过 USART1 输出 8 位十六进制数。
 *
 * @param value 待输出数值。
 */
void app_debug_write_hex8(uint8_t value);

/**
 * @brief 输出应用阶段状态。
 *
 * @param text 阶段文本。
 */
void app_debug_stage(const char *text);

/**
 * @brief 输出模块初始化结果。
 *
 * @param tag 模块标签。
 * @param status 初始化状态。
 */
void app_debug_init_status(const char *tag, app_status_t status);

/**
 * @brief 限制 8 位阈值加法结果。
 *
 * @param value 原始值。
 * @param delta 增量。
 * @param max 最大允许值。
 * @return 饱和后的结果。
 */
uint8_t app_u8_saturating_add(uint8_t value, uint8_t delta, uint8_t max);

/**
 * @brief 限制 8 位阈值减法结果。
 *
 * @param value 原始值。
 * @param delta 减量。
 * @return 饱和后的结果。
 */
uint8_t app_u8_saturating_sub(uint8_t value, uint8_t delta);

/**
 * @brief 限制 16 位阈值加法结果。
 *
 * @param value 原始值。
 * @param delta 增量。
 * @param max 最大允许值。
 * @return 饱和后的结果。
 */
uint16_t app_u16_saturating_add(uint16_t value, uint16_t delta,
                                uint16_t max);

/**
 * @brief 限制 16 位阈值减法结果。
 *
 * @param value 原始值。
 * @param delta 减量。
 * @return 饱和后的结果。
 */
uint16_t app_u16_saturating_sub(uint16_t value, uint16_t delta);

/**
 * @brief 检查控制阈值是否在合理范围内。
 *
 * @param threshold 待检查阈值。
 * @return 1 表示有效，0 表示无效。
 */
uint8_t app_threshold_is_valid(const app_control_threshold_t *threshold);

/**
 * @brief 判断两组阈值是否相同。
 *
 * @param lhs 左侧阈值。
 * @param rhs 右侧阈值。
 * @return 1 表示相同，0 表示不同。
 */
uint8_t app_threshold_is_equal(const app_control_threshold_t *lhs,
                               const app_control_threshold_t *rhs);

#ifdef __cplusplus
}
#endif

#endif /* APP_CONTEXT_H */
