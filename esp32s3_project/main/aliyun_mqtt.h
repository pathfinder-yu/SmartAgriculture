/**
 * @file aliyun_mqtt.h
 * @brief Aliyun IoT MQTT bridge for smart farm gateway.
 */

#ifndef ALIYUN_MQTT_H
#define ALIYUN_MQTT_H

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start Aliyun MQTT client after Wi-Fi is connected.
 *
 * @return ESP_OK on success or when MQTT is not configured.
 */
esp_err_t aliyun_mqtt_start(void);

#ifdef __cplusplus
}
#endif

#endif /* ALIYUN_MQTT_H */
