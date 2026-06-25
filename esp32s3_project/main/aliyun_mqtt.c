/**
 * @file aliyun_mqtt.c
 * @brief Aliyun IoT MQTT bridge implementation.
 */

#include "aliyun_mqtt.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "mqtt_client.h"
#include "mbedtls/md.h"

#include "lora_uart_monitor.h"

#if defined(__has_include)
#if __has_include("aliyun_iot_config.h")
#include "aliyun_iot_config.h"
#define ALIYUN_IOT_CONFIG_AVAILABLE 1
#else
#define ALIYUN_IOT_CONFIG_AVAILABLE 0
#endif
#else
#define ALIYUN_IOT_CONFIG_AVAILABLE 0
#endif

#if !ALIYUN_IOT_CONFIG_AVAILABLE
#define ALIYUN_IOT_PRODUCT_KEY   ""
#define ALIYUN_IOT_DEVICE_NAME   ""
#define ALIYUN_IOT_DEVICE_SECRET ""
#define ALIYUN_IOT_REGION        "cn-shanghai"
#define ALIYUN_IOT_CLIENT_ID     "esp32s3_smart_farm_gateway"
#endif

#ifndef ALIYUN_IOT_REGION
#define ALIYUN_IOT_REGION "cn-shanghai"
#endif

#ifndef ALIYUN_IOT_CLIENT_ID
#define ALIYUN_IOT_CLIENT_ID "esp32s3_smart_farm_gateway"
#endif

static const char *TAG = "aliyun_mqtt";

#if !ALIYUN_IOT_CONFIG_AVAILABLE

esp_err_t aliyun_mqtt_start(void)
{
    ESP_LOGW(TAG,
             "Aliyun MQTT disabled. Copy main/aliyun_iot_config.example.h "
             "to main/aliyun_iot_config.h and fill device credentials.");
    return ESP_OK;
}

#else

#define ALIYUN_TIMESTAMP "2524608000000"

#define ALIYUN_HOST_MAX_LEN 96
#define ALIYUN_URI_MAX_LEN 128
#define ALIYUN_CLIENT_ID_MAX_LEN 160
#define ALIYUN_USERNAME_MAX_LEN 96
#define ALIYUN_PASSWORD_HEX_LEN 65
#define ALIYUN_SIGN_CONTENT_MAX_LEN 192
#define ALIYUN_TOPIC_MAX_LEN 160
#define ALIYUN_JSON_MAX_LEN 384

static esp_mqtt_client_handle_t s_client;
static bool s_mqtt_connected;
static lora_threshold_t s_threshold = {
    .limit_soil_pct = 30u,
    .limit_temp_c = 30u,
    .limit_light_lux = 75u,
};

static char s_property_post_topic[ALIYUN_TOPIC_MAX_LEN];
static char s_property_set_topic[ALIYUN_TOPIC_MAX_LEN];
static char s_property_set_reply_topic[ALIYUN_TOPIC_MAX_LEN];

/**
 * @brief Check whether local Aliyun credentials have been filled.
 *
 * @return true if config is usable.
 */
static bool aliyun_is_config_valid(void)
{
    if ((ALIYUN_IOT_PRODUCT_KEY[0] == '\0') ||
        (ALIYUN_IOT_DEVICE_NAME[0] == '\0') ||
        (ALIYUN_IOT_DEVICE_SECRET[0] == '\0')) {
        return false;
    }

    if ((strcmp(ALIYUN_IOT_PRODUCT_KEY, "your_product_key") == 0) ||
        (strcmp(ALIYUN_IOT_DEVICE_NAME, "your_device_name") == 0) ||
        (strcmp(ALIYUN_IOT_DEVICE_SECRET, "your_device_secret") == 0)) {
        return false;
    }

    return true;
}

/**
 * @brief Check snprintf result.
 *
 * @param ret snprintf return value.
 * @param size Output buffer size.
 * @return ESP_OK on success.
 */
static esp_err_t aliyun_check_snprintf(int ret, size_t size)
{
    if ((ret < 0) || ((size_t)ret >= size)) {
        return ESP_ERR_INVALID_SIZE;
    }

    return ESP_OK;
}

/**
 * @brief Calculate lowercase HMAC-SHA256 hex string.
 *
 * @param message Signed content.
 * @param secret DeviceSecret.
 * @param out_hex Output hex string.
 * @param out_hex_size Output buffer size.
 * @return ESP_OK on success.
 */
static esp_err_t aliyun_hmac_sha256_hex(const char *message,
                                        const char *secret,
                                        char *out_hex,
                                        size_t out_hex_size)
{
    uint8_t digest[32];
    const mbedtls_md_info_t *md_info;

    if ((message == NULL) || (secret == NULL) || (out_hex == NULL) ||
        (out_hex_size < ALIYUN_PASSWORD_HEX_LEN)) {
        return ESP_ERR_INVALID_ARG;
    }

    md_info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (md_info == NULL) {
        return ESP_FAIL;
    }

    int ret = mbedtls_md_hmac(md_info,
                              (const uint8_t *)secret,
                              strlen(secret),
                              (const uint8_t *)message,
                              strlen(message),
                              digest);
    if (ret != 0) {
        return ESP_FAIL;
    }

    for (size_t i = 0; i < sizeof(digest); i++) {
        int n = snprintf(&out_hex[i * 2u], 3u, "%02x", digest[i]);
        if (n != 2) {
            return ESP_FAIL;
        }
    }
    out_hex[64] = '\0';

    return ESP_OK;
}

/**
 * @brief Build Aliyun MQTT connection strings.
 *
 * @param uri MQTT URI.
 * @param uri_size URI buffer size.
 * @param client_id MQTT client id.
 * @param client_id_size Client id buffer size.
 * @param username MQTT username.
 * @param username_size Username buffer size.
 * @param password MQTT password.
 * @param password_size Password buffer size.
 * @return ESP_OK on success.
 */
static esp_err_t aliyun_build_login(char *uri,
                                    size_t uri_size,
                                    char *client_id,
                                    size_t client_id_size,
                                    char *username,
                                    size_t username_size,
                                    char *password,
                                    size_t password_size)
{
    char host[ALIYUN_HOST_MAX_LEN];
    char sign_content[ALIYUN_SIGN_CONTENT_MAX_LEN];
    int ret;

    ret = snprintf(host, sizeof(host), "%s.iot-as-mqtt.%s.aliyuncs.com",
                   ALIYUN_IOT_PRODUCT_KEY, ALIYUN_IOT_REGION);
    ESP_RETURN_ON_ERROR(aliyun_check_snprintf(ret, sizeof(host)), TAG,
                        "Aliyun host too long");

    ret = snprintf(uri, uri_size, "mqtt://%s:1883", host);
    ESP_RETURN_ON_ERROR(aliyun_check_snprintf(ret, uri_size), TAG,
                        "Aliyun URI too long");

    ret = snprintf(client_id, client_id_size,
                   "%s|securemode=3,signmethod=hmacsha256,timestamp=%s|",
                   ALIYUN_IOT_CLIENT_ID, ALIYUN_TIMESTAMP);
    ESP_RETURN_ON_ERROR(aliyun_check_snprintf(ret, client_id_size), TAG,
                        "Aliyun client id too long");

    ret = snprintf(username, username_size, "%s&%s",
                   ALIYUN_IOT_DEVICE_NAME, ALIYUN_IOT_PRODUCT_KEY);
    ESP_RETURN_ON_ERROR(aliyun_check_snprintf(ret, username_size), TAG,
                        "Aliyun username too long");

    ret = snprintf(sign_content, sizeof(sign_content),
                   "clientId%sdeviceName%sproductKey%stimestamp%s",
                   ALIYUN_IOT_CLIENT_ID,
                   ALIYUN_IOT_DEVICE_NAME,
                   ALIYUN_IOT_PRODUCT_KEY,
                   ALIYUN_TIMESTAMP);
    ESP_RETURN_ON_ERROR(aliyun_check_snprintf(ret, sizeof(sign_content)), TAG,
                        "Aliyun sign content too long");

    return aliyun_hmac_sha256_hex(sign_content,
                                  ALIYUN_IOT_DEVICE_SECRET,
                                  password,
                                  password_size);
}

/**
 * @brief Build Aliyun topic strings.
 *
 * @return ESP_OK on success.
 */
static esp_err_t aliyun_build_topics(void)
{
    int ret;

    ret = snprintf(s_property_post_topic, sizeof(s_property_post_topic),
                   "/sys/%s/%s/thing/event/property/post",
                   ALIYUN_IOT_PRODUCT_KEY, ALIYUN_IOT_DEVICE_NAME);
    ESP_RETURN_ON_ERROR(aliyun_check_snprintf(ret, sizeof(s_property_post_topic)),
                        TAG, "Property post topic too long");

    ret = snprintf(s_property_set_topic, sizeof(s_property_set_topic),
                   "/sys/%s/%s/thing/service/property/set",
                   ALIYUN_IOT_PRODUCT_KEY, ALIYUN_IOT_DEVICE_NAME);
    ESP_RETURN_ON_ERROR(aliyun_check_snprintf(ret, sizeof(s_property_set_topic)),
                        TAG, "Property set topic too long");

    ret = snprintf(s_property_set_reply_topic, sizeof(s_property_set_reply_topic),
                   "/sys/%s/%s/thing/service/property/set_reply",
                   ALIYUN_IOT_PRODUCT_KEY, ALIYUN_IOT_DEVICE_NAME);
    ESP_RETURN_ON_ERROR(aliyun_check_snprintf(ret, sizeof(s_property_set_reply_topic)),
                        TAG, "Property set reply topic too long");

    return ESP_OK;
}

/**
 * @brief Publish reply for property set request.
 *
 * @param id Request id.
 * @param code Reply code.
 * @param message Reply message.
 */
static void aliyun_publish_property_set_reply(const char *id,
                                              int code,
                                              const char *message)
{
    char json[160];
    int ret;

    if ((s_client == NULL) || !s_mqtt_connected) {
        return;
    }

    ret = snprintf(json, sizeof(json),
                   "{\"id\":\"%s\",\"code\":%d,\"data\":{},\"message\":\"%s\"}",
                   (id != NULL) ? id : "0",
                   code,
                   (message != NULL) ? message : "");
    if (aliyun_check_snprintf(ret, sizeof(json)) != ESP_OK) {
        return;
    }

    (void)esp_mqtt_client_publish(s_client,
                                  s_property_set_reply_topic,
                                  json,
                                  0,
                                  1,
                                  0);
}

/**
 * @brief Publish one sensor report to Aliyun property post topic.
 *
 * @param report Decoded STM32 sensor report.
 */
static void aliyun_publish_sensor_report(const lora_sensor_report_t *report)
{
    char json[ALIYUN_JSON_MAX_LEN];
    int ret;
    int msg_id;

    if ((report == NULL) || (s_client == NULL) || !s_mqtt_connected) {
        return;
    }

    ret = snprintf(json, sizeof(json),
                   "{\"id\":\"%lu\",\"version\":\"1.0\",\"params\":{"
                   "\"CurrentTemp\":%u,"
                   "\"CurrentHumi\":%u,"
                   "\"SoilMoisture\":%u,"
                   "\"CurrentLux\":%u,"
                   "\"CurrentCO2\":%u,"
                   "\"CurrentTVOC\":%u,"
                   "\"LimitSoil\":%u,"
                   "\"LimitTemp\":%u,"
                   "\"LimitLux\":%u,"
                   "\"PumpStatus\":%u,"
                   "\"FanStatus\":%u,"
                   "\"LightStatus\":%u,"
                   "\"ValidFlags\":%u,"
                   "\"ErrorCount\":%lu},"
                   "\"method\":\"thing.event.property.post\"}",
                   (unsigned long)report->error_count + 1u,
                   report->temperature_c,
                   report->humidity_pct,
                   report->soil_pct,
                   report->light_lux,
                   report->eco2_ppm,
                   report->tvoc_ppb,
                   report->limit_soil_pct,
                   report->limit_temp_c,
                   report->limit_light_lux,
                   (report->actuator_bits & 0x01u) ? 1u : 0u,
                   (report->actuator_bits & 0x02u) ? 1u : 0u,
                   (report->actuator_bits & 0x04u) ? 1u : 0u,
                   report->valid_flags,
                   (unsigned long)report->error_count);
    if (aliyun_check_snprintf(ret, sizeof(json)) != ESP_OK) {
        ESP_LOGW(TAG, "Property post JSON too long");
        return;
    }

    msg_id = esp_mqtt_client_publish(s_client,
                                     s_property_post_topic,
                                     json,
                                     0,
                                     1,
                                     0);
    if (msg_id < 0) {
        ESP_LOGW(TAG, "Publish property post failed");
    }
}

/**
 * @brief LoRa report callback used by MQTT bridge.
 *
 * @param report Decoded STM32 sensor report.
 * @param user_ctx Unused.
 */
static void aliyun_on_lora_report(const lora_sensor_report_t *report, void *user_ctx)
{
    (void)user_ctx;

    if (report == NULL) {
        return;
    }

    s_threshold.limit_soil_pct = report->limit_soil_pct;
    s_threshold.limit_temp_c = report->limit_temp_c;
    s_threshold.limit_light_lux = report->limit_light_lux;

    aliyun_publish_sensor_report(report);
}

/**
 * @brief Read an integer property from cJSON params.
 *
 * @param params params object.
 * @param key Property key.
 * @param min_value Minimum allowed value.
 * @param max_value Maximum allowed value.
 * @param out_value Output integer.
 * @return ESP_OK if present and valid, ESP_ERR_NOT_FOUND if absent.
 */
static esp_err_t aliyun_read_int_property(cJSON *params,
                                          const char *key,
                                          int min_value,
                                          int max_value,
                                          int *out_value)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(params, key);

    if (item == NULL) {
        return ESP_ERR_NOT_FOUND;
    }

    if (!cJSON_IsNumber(item)) {
        return ESP_ERR_INVALID_ARG;
    }

    int value = item->valueint;
    if ((value < min_value) || (value > max_value)) {
        return ESP_ERR_INVALID_ARG;
    }

    *out_value = value;
    return ESP_OK;
}

/**
 * @brief Parse property set JSON and forward thresholds to STM32.
 *
 * @param data MQTT payload.
 * @param len MQTT payload length.
 */
static void aliyun_handle_property_set(const char *data, int len)
{
    char *json_buf = NULL;
    cJSON *root = NULL;
    cJSON *params;
    cJSON *id_item;
    const char *id = "0";
    bool changed = false;
    int value;
    esp_err_t ret;
    lora_threshold_t next_threshold = s_threshold;

    json_buf = calloc((size_t)len + 1u, 1u);
    if (json_buf == NULL) {
        aliyun_publish_property_set_reply(id, 500, "no memory");
        return;
    }

    memcpy(json_buf, data, (size_t)len);
    root = cJSON_Parse(json_buf);
    if (root == NULL) {
        aliyun_publish_property_set_reply(id, 400, "invalid json");
        free(json_buf);
        return;
    }

    id_item = cJSON_GetObjectItemCaseSensitive(root, "id");
    if (cJSON_IsString(id_item) && (id_item->valuestring != NULL)) {
        id = id_item->valuestring;
    }

    params = cJSON_GetObjectItemCaseSensitive(root, "params");
    if (!cJSON_IsObject(params)) {
        aliyun_publish_property_set_reply(id, 400, "missing params");
        cJSON_Delete(root);
        free(json_buf);
        return;
    }

    ret = aliyun_read_int_property(params, "LimitSoil", 0, 100, &value);
    if (ret == ESP_OK) {
        next_threshold.limit_soil_pct = (uint8_t)value;
        changed = true;
    } else if (ret != ESP_ERR_NOT_FOUND) {
        aliyun_publish_property_set_reply(id, 400, "invalid LimitSoil");
        cJSON_Delete(root);
        free(json_buf);
        return;
    }

    ret = aliyun_read_int_property(params, "LimitTemp", 0, 80, &value);
    if (ret == ESP_OK) {
        next_threshold.limit_temp_c = (uint8_t)value;
        changed = true;
    } else if (ret != ESP_ERR_NOT_FOUND) {
        aliyun_publish_property_set_reply(id, 400, "invalid LimitTemp");
        cJSON_Delete(root);
        free(json_buf);
        return;
    }

    ret = aliyun_read_int_property(params, "LimitLux", 0, 65535, &value);
    if (ret == ESP_OK) {
        next_threshold.limit_light_lux = (uint16_t)value;
        changed = true;
    } else if (ret != ESP_ERR_NOT_FOUND) {
        aliyun_publish_property_set_reply(id, 400, "invalid LimitLux");
        cJSON_Delete(root);
        free(json_buf);
        return;
    }

    if (changed) {
        ret = lora_uart_monitor_send_threshold(&next_threshold);
        if (ret == ESP_OK) {
            s_threshold = next_threshold;
            ESP_LOGI(TAG, "Forwarded threshold set: soil=%u temp=%u light=%u",
                     s_threshold.limit_soil_pct,
                     s_threshold.limit_temp_c,
                     s_threshold.limit_light_lux);
            aliyun_publish_property_set_reply(id, 200, "success");
        } else {
            ESP_LOGW(TAG, "Forward threshold set failed: %s", esp_err_to_name(ret));
            aliyun_publish_property_set_reply(id, 500, "lora send failed");
        }
    } else {
        aliyun_publish_property_set_reply(id, 200, "no threshold changed");
    }

    cJSON_Delete(root);
    free(json_buf);
}

/**
 * @brief MQTT event callback.
 */
static void aliyun_mqtt_event_handler(void *handler_args,
                                      esp_event_base_t base,
                                      int32_t event_id,
                                      void *event_data)
{
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;

    (void)handler_args;
    (void)base;

    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        s_mqtt_connected = true;
        ESP_LOGI(TAG, "MQTT connected");
        (void)esp_mqtt_client_subscribe(s_client, s_property_set_topic, 1);
        break;

    case MQTT_EVENT_DISCONNECTED:
        s_mqtt_connected = false;
        ESP_LOGW(TAG, "MQTT disconnected");
        break;

    case MQTT_EVENT_DATA:
        if ((event->topic_len == (int)strlen(s_property_set_topic)) &&
            (strncmp(event->topic, s_property_set_topic, event->topic_len) == 0)) {
            aliyun_handle_property_set(event->data, event->data_len);
        }
        break;

    case MQTT_EVENT_ERROR:
        ESP_LOGW(TAG, "MQTT error");
        break;

    default:
        break;
    }
}

esp_err_t aliyun_mqtt_start(void)
{
    static char uri[ALIYUN_URI_MAX_LEN];
    static char client_id[ALIYUN_CLIENT_ID_MAX_LEN];
    static char username[ALIYUN_USERNAME_MAX_LEN];
    static char password[ALIYUN_PASSWORD_HEX_LEN];

    if (s_client != NULL) {
        return ESP_OK;
    }

    if (!aliyun_is_config_valid()) {
        ESP_LOGW(TAG,
                 "Aliyun MQTT disabled. Fill ProductKey, DeviceName and "
                 "DeviceSecret in main/aliyun_iot_config.h.");
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(aliyun_build_login(uri, sizeof(uri),
                                           client_id, sizeof(client_id),
                                           username, sizeof(username),
                                           password, sizeof(password)),
                        TAG, "Build Aliyun login failed");
    ESP_RETURN_ON_ERROR(aliyun_build_topics(), TAG, "Build Aliyun topics failed");

    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = uri,
        .credentials.client_id = client_id,
        .credentials.username = username,
        .credentials.authentication.password = password,
    };

    s_client = esp_mqtt_client_init(&mqtt_cfg);
    if (s_client == NULL) {
        return ESP_FAIL;
    }

    lora_uart_monitor_set_report_callback(aliyun_on_lora_report, NULL);

    ESP_RETURN_ON_ERROR(esp_mqtt_client_register_event(s_client,
                                                       ESP_EVENT_ANY_ID,
                                                       aliyun_mqtt_event_handler,
                                                       NULL),
                        TAG, "Register MQTT event failed");

    ESP_LOGI(TAG, "Starting Aliyun MQTT: %s", uri);
    return esp_mqtt_client_start(s_client);
}

#endif
