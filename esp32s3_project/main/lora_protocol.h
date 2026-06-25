/**
 * @file lora_protocol.h
 * @brief LoRa frame parser shared by ESP32-S3 gateway code.
 */

#ifndef LORA_PROTOCOL_H
#define LORA_PROTOCOL_H

#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief LoRa frame start byte. */
#define LORA_FRAME_SOF 0xAAu

/** @brief LoRa frame end byte. */
#define LORA_FRAME_EOF 0x55u

/** @brief Current protocol version. */
#define LORA_FRAME_VERSION 0x01u

/** @brief Maximum payload length accepted by the parser. */
#define LORA_FRAME_MAX_PAYLOAD_LEN 32u

/** @brief Payload length of STM32 sensor report frame. */
#define LORA_SENSOR_REPORT_PAYLOAD_LEN 20u

/** @brief Payload length of threshold update command. */
#define LORA_SET_THRESHOLD_PAYLOAD_LEN 4u

/** @brief Maximum encoded frame length. */
#define LORA_FRAME_MAX_ENCODED_LEN (7u + LORA_FRAME_MAX_PAYLOAD_LEN)

/**
 * @brief LoRa message type.
 */
typedef enum {
    LORA_MSG_SENSOR_REPORT = 0x01u,  /**< STM32 sensor report. */
    LORA_MSG_SET_THRESHOLD = 0x02u,  /**< Threshold update command. */
    LORA_MSG_GET_STATUS = 0x03u,     /**< Status query command. */
    LORA_MSG_ACK = 0x04u,            /**< Acknowledge frame. */
    LORA_MSG_ERROR_REPORT = 0x05u,   /**< Error report frame. */
} lora_msg_type_t;

/**
 * @brief Parser return value after feeding one byte.
 */
typedef enum {
    LORA_PARSE_IN_PROGRESS = 0,      /**< Frame is not complete yet. */
    LORA_PARSE_FRAME_READY,          /**< A valid frame is ready. */
    LORA_PARSE_FRAME_DROPPED,        /**< Current frame was dropped. */
} lora_parse_result_t;

/**
 * @brief Decoded LoRa protocol frame.
 */
typedef struct {
    uint8_t version;                              /**< Protocol version. */
    uint8_t type;                                 /**< Message type. */
    uint8_t sequence;                             /**< Frame sequence. */
    uint8_t length;                               /**< Payload length. */
    uint8_t payload[LORA_FRAME_MAX_PAYLOAD_LEN];  /**< Payload bytes. */
} lora_frame_t;

/**
 * @brief Sensor report decoded from STM32 payload.
 */
typedef struct {
    uint8_t temperature_c;      /**< Air temperature in Celsius. */
    uint8_t humidity_pct;       /**< Air humidity in percent. */
    uint8_t soil_pct;           /**< Soil moisture in percent. */
    uint16_t light_lux;         /**< Light intensity in Lux. */
    uint16_t eco2_ppm;          /**< CCS811 eCO2 in ppm. */
    uint16_t tvoc_ppb;          /**< CCS811 TVOC in ppb. */
    uint16_t valid_flags;       /**< Sensor valid flags from STM32. */
    uint8_t actuator_bits;      /**< Bit0 pump, bit1 fan, bit2 light. */
    uint8_t limit_soil_pct;     /**< Soil dry threshold. */
    uint8_t limit_temp_c;       /**< High temperature threshold. */
    uint16_t limit_light_lux;   /**< Dark light threshold. */
    uint32_t error_count;       /**< STM32 accumulated error count. */
} lora_sensor_report_t;

/**
 * @brief Threshold values sent from ESP32-S3 to STM32.
 */
typedef struct {
    uint8_t limit_soil_pct;     /**< Soil dry threshold. */
    uint8_t limit_temp_c;       /**< High temperature threshold. */
    uint16_t limit_light_lux;   /**< Dark light threshold. */
} lora_threshold_t;

/**
 * @brief LoRa byte-by-byte parser state.
 */
typedef struct {
    uint8_t state;             /**< Internal parser state. */
    uint8_t index;             /**< Current payload index. */
    uint8_t crc;               /**< Running CRC value. */
    lora_frame_t frame;        /**< Frame being parsed. */
} lora_parser_t;

/**
 * @brief Initialize a LoRa parser instance.
 *
 * @param parser Parser object.
 */
void lora_protocol_parser_init(lora_parser_t *parser);

/**
 * @brief Feed one byte into the parser.
 *
 * @param parser Parser object.
 * @param byte New byte from UART.
 * @param out_frame Output frame when return value is LORA_PARSE_FRAME_READY.
 * @return Parse result.
 */
lora_parse_result_t lora_protocol_parse_byte(lora_parser_t *parser,
                                             uint8_t byte,
                                             lora_frame_t *out_frame);

/**
 * @brief Decode a sensor report payload into fields.
 *
 * @param frame Input LoRa frame.
 * @param report Output sensor report.
 * @return ESP_OK on success.
 */
esp_err_t lora_protocol_decode_sensor_report(const lora_frame_t *frame,
                                             lora_sensor_report_t *report);

/**
 * @brief Encode a generic LoRa frame.
 *
 * @param type Message type.
 * @param sequence Frame sequence.
 * @param payload Payload pointer, can be NULL when payload_len is 0.
 * @param payload_len Payload length.
 * @param out_buf Output encoded bytes.
 * @param out_buf_size Output buffer size.
 * @param out_len Encoded byte count.
 * @return ESP_OK on success.
 */
esp_err_t lora_protocol_encode_frame(uint8_t type,
                                     uint8_t sequence,
                                     const uint8_t *payload,
                                     uint8_t payload_len,
                                     uint8_t *out_buf,
                                     uint8_t out_buf_size,
                                     uint8_t *out_len);

/**
 * @brief Build a SET_THRESHOLD frame.
 *
 * Payload format:
 * - byte0: soil threshold percent
 * - byte1: temperature threshold Celsius
 * - byte2..3: light threshold Lux, big-endian
 *
 * @param sequence Frame sequence.
 * @param threshold Threshold values.
 * @param out_buf Output encoded bytes.
 * @param out_buf_size Output buffer size.
 * @param out_len Encoded byte count.
 * @return ESP_OK on success.
 */
esp_err_t lora_protocol_build_set_threshold(uint8_t sequence,
                                            const lora_threshold_t *threshold,
                                            uint8_t *out_buf,
                                            uint8_t out_buf_size,
                                            uint8_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* LORA_PROTOCOL_H */
