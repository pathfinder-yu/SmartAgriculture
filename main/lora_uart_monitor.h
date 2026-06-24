/**
 * @file lora_uart_monitor.h
 * @brief LoRa UART receive monitor for ESP32-S3.
 */

#ifndef LORA_UART_MONITOR_H
#define LORA_UART_MONITOR_H

#include "esp_err.h"
#include "lora_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Sensor report callback type.
 *
 * @param report Decoded STM32 sensor report.
 * @param user_ctx User context.
 */
typedef void (*lora_sensor_report_callback_t)(const lora_sensor_report_t *report,
                                              void *user_ctx);

/**
 * @brief Initialize LoRa UART and start a task that prints received bytes.
 *
 * Wiring from ESP32-S3 view:
 * - MD0: GPIO15
 * - AUX: GPIO16
 * - TXD: GPIO17, connect to LoRa_RXD
 * - RXD: GPIO18, connect to LoRa_TXD
 *
 * @return ESP_OK on success.
 */
esp_err_t lora_uart_monitor_start(void);

/**
 * @brief Register callback invoked when a valid sensor report is received.
 *
 * @param callback Callback function, pass NULL to clear.
 * @param user_ctx User context.
 * @return ESP_OK on success.
 */
esp_err_t lora_uart_monitor_set_report_callback(lora_sensor_report_callback_t callback,
                                                void *user_ctx);

/**
 * @brief Send threshold update command to STM32 through LoRa UART.
 *
 * @param threshold Threshold values.
 * @return ESP_OK on success.
 */
esp_err_t lora_uart_monitor_send_threshold(const lora_threshold_t *threshold);

#ifdef __cplusplus
}
#endif

#endif /* LORA_UART_MONITOR_H */
