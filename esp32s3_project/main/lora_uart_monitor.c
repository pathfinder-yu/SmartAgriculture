/**
 * @file lora_uart_monitor.c
 * @brief Print LoRa UART received bytes to ESP-IDF monitor.
 */

#include "lora_uart_monitor.h"

#include <stdint.h>
#include <stdio.h>

#include "lora_protocol.h"

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LORA_UART_NUM UART_NUM_1
#define LORA_UART_BAUDRATE 115200
#define LORA_UART_RX_BUF_SIZE 512
#define LORA_UART_TASK_STACK_SIZE 3072
#define LORA_UART_TASK_PRIORITY 5

#define LORA_MD0_GPIO GPIO_NUM_15
#define LORA_AUX_GPIO GPIO_NUM_16
#define LORA_TXD_GPIO GPIO_NUM_17
#define LORA_RXD_GPIO GPIO_NUM_18

#define LORA_READ_BUF_SIZE 128
#define LORA_READ_TIMEOUT_MS 100

static const char *TAG = "lora_uart";
static TaskHandle_t s_lora_task_handle;
static lora_sensor_report_callback_t s_report_callback;
static void *s_report_callback_ctx;
static uint8_t s_tx_sequence;

/**
 * @brief Print a decoded STM32 sensor report.
 *
 * @param frame Input LoRa frame.
 */
static void lora_print_sensor_report(const lora_frame_t *frame)
{
    lora_sensor_report_t report;

    if (lora_protocol_decode_sensor_report(frame, &report) != ESP_OK) {
        ESP_LOGW(TAG, "Invalid sensor report frame: seq=%u len=%u",
                 frame->sequence, frame->length);
        return;
    }

    ESP_LOGI(TAG,
             "report seq=%u temp=%u humi=%u soil=%u light=%u eco2=%u tvoc=%u "
             "valid=0x%04X actuator=0x%02X limits={soil:%u,temp:%u,light:%u} err=%lu",
             frame->sequence,
             report.temperature_c,
             report.humidity_pct,
             report.soil_pct,
             report.light_lux,
             report.eco2_ppm,
             report.tvoc_ppb,
             report.valid_flags,
             report.actuator_bits,
             report.limit_soil_pct,
             report.limit_temp_c,
             report.limit_light_lux,
             (unsigned long)report.error_count);

    if (s_report_callback != NULL) {
        s_report_callback(&report, s_report_callback_ctx);
    }
}

/**
 * @brief Configure LoRa MD0/AUX pins.
 */
static esp_err_t lora_gpio_init(void)
{
    gpio_config_t gpio_cfg = {
        .pin_bit_mask = (1ULL << LORA_MD0_GPIO),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&gpio_cfg));

    gpio_cfg.pin_bit_mask = (1ULL << LORA_AUX_GPIO);
    gpio_cfg.mode = GPIO_MODE_INPUT;
    gpio_cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&gpio_cfg));

    /* MD0 拉低，LoRa 模块进入透传运行模式。 */
    ESP_ERROR_CHECK(gpio_set_level(LORA_MD0_GPIO, 0));

    return ESP_OK;
}

/**
 * @brief Configure UART1 for LoRa transparent serial data.
 */
static esp_err_t lora_uart_init(void)
{
    uart_config_t uart_cfg = {
        .baud_rate = LORA_UART_BAUDRATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(LORA_UART_NUM, LORA_UART_RX_BUF_SIZE,
                                        0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(LORA_UART_NUM, &uart_cfg));

    /* ESP32-S3 TX=GPIO17 接 LoRa_RXD，ESP32-S3 RX=GPIO18 接 LoRa_TXD。 */
    ESP_ERROR_CHECK(uart_set_pin(LORA_UART_NUM, LORA_TXD_GPIO, LORA_RXD_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    return ESP_OK;
}

/**
 * @brief Print a byte array in hexadecimal format.
 *
 * @param data Input byte array.
 * @param len Byte count.
 */
static void lora_print_hex(const uint8_t *data, int len)
{
    printf("LoRa RX %d bytes:", len);
    for (int i = 0; i < len; i++) {
        printf(" %02X", data[i]);
    }
    printf("\n");
}

/**
 * @brief Feed UART bytes to LoRa parser and print complete frames.
 *
 * @param parser LoRa frame parser.
 * @param data UART received bytes.
 * @param len Byte count.
 */
static void lora_parse_and_print(lora_parser_t *parser, const uint8_t *data, int len)
{
    lora_frame_t frame;

    for (int i = 0; i < len; i++) {
        lora_parse_result_t result =
            lora_protocol_parse_byte(parser, data[i], &frame);

        if (result == LORA_PARSE_FRAME_READY) {
            if (frame.type == LORA_MSG_SENSOR_REPORT) {
                lora_print_sensor_report(&frame);
            } else {
                ESP_LOGI(TAG, "frame seq=%u type=0x%02X len=%u",
                         frame.sequence, frame.type, frame.length);
            }
        } else if (result == LORA_PARSE_FRAME_DROPPED) {
            ESP_LOGW(TAG, "Dropped invalid LoRa frame");
        }
    }
}

/**
 * @brief UART receive task. It only prints received bytes.
 *
 * @param arg Unused.
 */
static void lora_uart_rx_task(void *arg)
{
    uint8_t rx_buf[LORA_READ_BUF_SIZE];
    lora_parser_t parser;

    (void)arg;
    lora_protocol_parser_init(&parser);

    ESP_LOGI(TAG, "LoRa RX monitor started");

    while (1) {
        int len = uart_read_bytes(LORA_UART_NUM, rx_buf, sizeof(rx_buf),
                                  pdMS_TO_TICKS(LORA_READ_TIMEOUT_MS));
        if (len > 0) {
            lora_print_hex(rx_buf, len);
            lora_parse_and_print(&parser, rx_buf, len);
        }
    }
}

esp_err_t lora_uart_monitor_start(void)
{
    if (s_lora_task_handle != NULL) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(lora_gpio_init(), TAG, "LoRa GPIO init failed");
    ESP_RETURN_ON_ERROR(lora_uart_init(), TAG, "LoRa UART init failed");

    BaseType_t ok = xTaskCreate(lora_uart_rx_task, "lora_uart_rx",
                                LORA_UART_TASK_STACK_SIZE, NULL,
                                LORA_UART_TASK_PRIORITY, &s_lora_task_handle);
    if (ok != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "LoRa UART configured: TX=GPIO%d RX=GPIO%d MD0=GPIO%d AUX=GPIO%d",
             LORA_TXD_GPIO, LORA_RXD_GPIO, LORA_MD0_GPIO, LORA_AUX_GPIO);

    return ESP_OK;
}

esp_err_t lora_uart_monitor_set_report_callback(lora_sensor_report_callback_t callback,
                                                void *user_ctx)
{
    s_report_callback = callback;
    s_report_callback_ctx = user_ctx;

    return ESP_OK;
}

esp_err_t lora_uart_monitor_send_threshold(const lora_threshold_t *threshold)
{
    uint8_t frame_buf[LORA_FRAME_MAX_ENCODED_LEN];
    uint8_t frame_len = 0u;
    esp_err_t ret;

    if (threshold == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_lora_task_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    ret = lora_protocol_build_set_threshold(s_tx_sequence++,
                                            threshold,
                                            frame_buf,
                                            sizeof(frame_buf),
                                            &frame_len);
    if (ret != ESP_OK) {
        return ret;
    }

    int written = uart_write_bytes(LORA_UART_NUM, frame_buf, frame_len);
    if (written != frame_len) {
        return ESP_FAIL;
    }

    ret = uart_wait_tx_done(LORA_UART_NUM, pdMS_TO_TICKS(200));
    if (ret != ESP_OK) {
        return ret;
    }

    ESP_LOGI(TAG, "sent thresholds soil=%u temp=%u light=%u",
             threshold->limit_soil_pct,
             threshold->limit_temp_c,
             threshold->limit_light_lux);

    return ESP_OK;
}
