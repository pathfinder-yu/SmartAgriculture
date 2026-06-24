/**
 * @file aliyun_iot_config.example.h
 * @brief Example Aliyun IoT device configuration.
 *
 * Copy this file to aliyun_iot_config.h and fill your own device credentials.
 * Do not commit aliyun_iot_config.h because it contains DeviceSecret.
 */

#ifndef ALIYUN_IOT_CONFIG_H
#define ALIYUN_IOT_CONFIG_H

#define ALIYUN_IOT_PRODUCT_KEY   "your_product_key"
#define ALIYUN_IOT_DEVICE_NAME   "your_device_name"
#define ALIYUN_IOT_DEVICE_SECRET "your_device_secret"

/* Example: cn-shanghai, cn-hangzhou. Use the region shown by Aliyun console. */
#define ALIYUN_IOT_REGION        "cn-shanghai"

/* Local MQTT client id before Aliyun security suffix is appended. */
#define ALIYUN_IOT_CLIENT_ID     "esp32s3_smart_farm_gateway"

#endif /* ALIYUN_IOT_CONFIG_H */
