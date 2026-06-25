/**
 * @file lora_protocol.c
 * @brief LoRa frame parser implementation for ESP32-S3 gateway.
 */

#include "lora_protocol.h"

#include <stddef.h>
#include <string.h>

typedef enum {
    LORA_STATE_WAIT_SOF = 0,
    LORA_STATE_VERSION,
    LORA_STATE_TYPE,
    LORA_STATE_SEQUENCE,
    LORA_STATE_LENGTH,
    LORA_STATE_PAYLOAD,
    LORA_STATE_CRC,
    LORA_STATE_EOF,
} lora_parser_state_t;

/**
 * @brief Update CRC8 with one byte.
 *
 * @param crc CRC accumulator.
 * @param byte Input byte.
 */
static void lora_crc8_update(uint8_t *crc, uint8_t byte)
{
    *crc ^= byte;
    for (uint8_t i = 0; i < 8u; i++) {
        if ((*crc & 0x80u) != 0u) {
            *crc = (uint8_t)((*crc << 1u) ^ 0x07u);
        } else {
            *crc = (uint8_t)(*crc << 1u);
        }
    }
}

/**
 * @brief Reset parser to waiting-for-SOF state.
 *
 * @param parser Parser object.
 */
static void lora_parser_reset(lora_parser_t *parser)
{
    memset(parser, 0, sizeof(*parser));
    parser->state = (uint8_t)LORA_STATE_WAIT_SOF;
}

/**
 * @brief Read big-endian uint16.
 *
 * @param data Input byte pointer.
 * @return uint16 value.
 */
static uint16_t lora_read_u16_be(const uint8_t *data)
{
    return ((uint16_t)data[0] << 8) | data[1];
}

/**
 * @brief Read big-endian uint32.
 *
 * @param data Input byte pointer.
 * @return uint32 value.
 */
static uint32_t lora_read_u32_be(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24) |
           ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) |
           data[3];
}

/**
 * @brief Write big-endian uint16.
 *
 * @param data Output byte pointer.
 * @param value uint16 value.
 */
static void lora_write_u16_be(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value >> 8);
    data[1] = (uint8_t)value;
}

/**
 * @brief Calculate CRC8 over a byte array.
 *
 * @param data Input byte pointer.
 * @param len Byte count.
 * @return CRC8 value.
 */
static uint8_t lora_crc8_calculate(const uint8_t *data, uint8_t len)
{
    uint8_t crc = 0u;

    for (uint8_t i = 0; i < len; i++) {
        lora_crc8_update(&crc, data[i]);
    }

    return crc;
}

void lora_protocol_parser_init(lora_parser_t *parser)
{
    if (parser == NULL) {
        return;
    }

    lora_parser_reset(parser);
}

lora_parse_result_t lora_protocol_parse_byte(lora_parser_t *parser,
                                             uint8_t byte,
                                             lora_frame_t *out_frame)
{
    if ((parser == NULL) || (out_frame == NULL)) {
        return LORA_PARSE_FRAME_DROPPED;
    }

    switch ((lora_parser_state_t)parser->state) {
    case LORA_STATE_WAIT_SOF:
        if (byte == LORA_FRAME_SOF) {
            parser->crc = 0u;
            parser->index = 0u;
            parser->state = (uint8_t)LORA_STATE_VERSION;
        }
        break;

    case LORA_STATE_VERSION:
        if (byte != LORA_FRAME_VERSION) {
            lora_parser_reset(parser);
            return LORA_PARSE_FRAME_DROPPED;
        }
        parser->frame.version = byte;
        lora_crc8_update(&parser->crc, byte);
        parser->state = (uint8_t)LORA_STATE_TYPE;
        break;

    case LORA_STATE_TYPE:
        parser->frame.type = byte;
        lora_crc8_update(&parser->crc, byte);
        parser->state = (uint8_t)LORA_STATE_SEQUENCE;
        break;

    case LORA_STATE_SEQUENCE:
        parser->frame.sequence = byte;
        lora_crc8_update(&parser->crc, byte);
        parser->state = (uint8_t)LORA_STATE_LENGTH;
        break;

    case LORA_STATE_LENGTH:
        if (byte > LORA_FRAME_MAX_PAYLOAD_LEN) {
            lora_parser_reset(parser);
            return LORA_PARSE_FRAME_DROPPED;
        }
        parser->frame.length = byte;
        lora_crc8_update(&parser->crc, byte);
        parser->state = (byte == 0u) ? (uint8_t)LORA_STATE_CRC
                                     : (uint8_t)LORA_STATE_PAYLOAD;
        break;

    case LORA_STATE_PAYLOAD:
        parser->frame.payload[parser->index++] = byte;
        lora_crc8_update(&parser->crc, byte);
        if (parser->index >= parser->frame.length) {
            parser->state = (uint8_t)LORA_STATE_CRC;
        }
        break;

    case LORA_STATE_CRC:
        if (byte != parser->crc) {
            lora_parser_reset(parser);
            return LORA_PARSE_FRAME_DROPPED;
        }
        parser->state = (uint8_t)LORA_STATE_EOF;
        break;

    case LORA_STATE_EOF:
        if (byte != LORA_FRAME_EOF) {
            lora_parser_reset(parser);
            return LORA_PARSE_FRAME_DROPPED;
        }
        *out_frame = parser->frame;
        lora_parser_reset(parser);
        return LORA_PARSE_FRAME_READY;

    default:
        lora_parser_reset(parser);
        return LORA_PARSE_FRAME_DROPPED;
    }

    return LORA_PARSE_IN_PROGRESS;
}

esp_err_t lora_protocol_decode_sensor_report(const lora_frame_t *frame,
                                             lora_sensor_report_t *report)
{
    const uint8_t *payload;

    if ((frame == NULL) || (report == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    if ((frame->type != LORA_MSG_SENSOR_REPORT) ||
        (frame->length != LORA_SENSOR_REPORT_PAYLOAD_LEN)) {
        return ESP_ERR_INVALID_ARG;
    }

    payload = frame->payload;
    report->temperature_c = payload[0];
    report->humidity_pct = payload[1];
    report->soil_pct = payload[2];
    report->light_lux = lora_read_u16_be(&payload[3]);
    report->eco2_ppm = lora_read_u16_be(&payload[5]);
    report->tvoc_ppb = lora_read_u16_be(&payload[7]);
    report->valid_flags = lora_read_u16_be(&payload[9]);
    report->actuator_bits = payload[11];
    report->limit_soil_pct = payload[12];
    report->limit_temp_c = payload[13];
    report->limit_light_lux = lora_read_u16_be(&payload[14]);
    report->error_count = lora_read_u32_be(&payload[16]);

    return ESP_OK;
}

esp_err_t lora_protocol_encode_frame(uint8_t type,
                                     uint8_t sequence,
                                     const uint8_t *payload,
                                     uint8_t payload_len,
                                     uint8_t *out_buf,
                                     uint8_t out_buf_size,
                                     uint8_t *out_len)
{
    uint8_t crc_len;

    if ((out_buf == NULL) || (out_len == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    if ((payload_len > LORA_FRAME_MAX_PAYLOAD_LEN) ||
        ((payload_len > 0u) && (payload == NULL))) {
        return ESP_ERR_INVALID_ARG;
    }

    if (out_buf_size < (uint8_t)(payload_len + 7u)) {
        return ESP_ERR_INVALID_SIZE;
    }

    out_buf[0] = LORA_FRAME_SOF;
    out_buf[1] = LORA_FRAME_VERSION;
    out_buf[2] = type;
    out_buf[3] = sequence;
    out_buf[4] = payload_len;

    if (payload_len > 0u) {
        memcpy(&out_buf[5], payload, payload_len);
    }

    crc_len = (uint8_t)(4u + payload_len);
    out_buf[5u + payload_len] = lora_crc8_calculate(&out_buf[1], crc_len);
    out_buf[6u + payload_len] = LORA_FRAME_EOF;
    *out_len = (uint8_t)(7u + payload_len);

    return ESP_OK;
}

esp_err_t lora_protocol_build_set_threshold(uint8_t sequence,
                                            const lora_threshold_t *threshold,
                                            uint8_t *out_buf,
                                            uint8_t out_buf_size,
                                            uint8_t *out_len)
{
    uint8_t payload[LORA_SET_THRESHOLD_PAYLOAD_LEN];

    if (threshold == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    payload[0] = threshold->limit_soil_pct;
    payload[1] = threshold->limit_temp_c;
    lora_write_u16_be(&payload[2], threshold->limit_light_lux);

    return lora_protocol_encode_frame(LORA_MSG_SET_THRESHOLD,
                                      sequence,
                                      payload,
                                      sizeof(payload),
                                      out_buf,
                                      out_buf_size,
                                      out_len);
}
