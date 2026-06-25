#ifndef BSP_LORA_H
#define BSP_LORA_H

#include "app_error.h"
#include "stm32f1xx_hal.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化 LoRa 串口 BSP。
 *
 * @return APP_STATUS_OK 表示初始化成功。
 */
app_status_t bsp_lora_init(void);

/**
 * @brief 启动 USART2 空闲中断 DMA 接收。
 *
 * @return APP_STATUS_OK 表示启动成功。
 */
app_status_t bsp_lora_start_rx(void);

/**
 * @brief 通过 LoRa 串口发送原始字节。
 *
 * @param data 待发送数据。
 * @param len 待发送长度。
 * @param timeout_ms HAL 发送超时时间。
 * @return APP_STATUS_OK 表示发送成功。
 */
app_status_t bsp_lora_send(const uint8_t *data, uint16_t len,
                           uint32_t timeout_ms);

/**
 * @brief 从 LoRa 接收环形缓冲区读取字节。
 *
 * @param data 输出缓冲区。
 * @param max_len 最多读取长度。
 * @return 实际读取字节数。
 */
uint16_t bsp_lora_read(uint8_t *data, uint16_t max_len);

/**
 * @brief 处理 HAL UART 空闲接收事件。
 *
 * @param huart UART 句柄。
 * @param size DMA 本次接收字节数。
 */
void bsp_lora_on_rx_event(UART_HandleTypeDef *huart, uint16_t size);

/**
 * @brief 处理 HAL UART 错误事件。
 *
 * @param huart UART 句柄。
 */
void bsp_lora_on_uart_error(UART_HandleTypeDef *huart);

#ifdef __cplusplus
}
#endif

#endif /* BSP_LORA_H */
