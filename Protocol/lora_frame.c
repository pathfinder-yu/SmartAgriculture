#include "lora_frame.h"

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

static void lora_frame_crc8_update(uint8_t *crc, uint8_t byte) {
  uint8_t i;

  *crc ^= byte;
  for (i = 0u; i < 8u; i++) {
    if ((*crc & 0x80u) != 0u) {
      *crc = (uint8_t)((*crc << 1u) ^ 0x07u);
    } else {
      *crc = (uint8_t)(*crc << 1u);
    }
  }
}

uint8_t lora_frame_crc8(const uint8_t *data, uint16_t length) {
  uint16_t i;
  uint8_t crc = 0u;

  if (data == NULL) {
    return 0u;
  }

  for (i = 0u; i < length; i++) {
    lora_frame_crc8_update(&crc, data[i]);
  }

  return crc;
}

void lora_frame_parser_init(lora_frame_parser_t *parser) {
  if (parser == NULL) {
    return;
  }

  memset(parser, 0, sizeof(*parser));
  parser->state = (uint8_t)LORA_STATE_WAIT_SOF;
}

static void lora_frame_parser_reset(lora_frame_parser_t *parser) {
  uint8_t state = (uint8_t)LORA_STATE_WAIT_SOF;

  memset(parser, 0, sizeof(*parser));
  parser->state = state;
}

lora_parse_result_t lora_frame_parse_byte(lora_frame_parser_t *parser,
                                          uint8_t byte,
                                          lora_frame_t *out_frame) {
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
      lora_frame_parser_reset(parser);
      return LORA_PARSE_FRAME_DROPPED;
    }
    parser->frame.version = byte;
    lora_frame_crc8_update(&parser->crc, byte);
    parser->state = (uint8_t)LORA_STATE_TYPE;
    break;

  case LORA_STATE_TYPE:
    parser->frame.type = byte;
    lora_frame_crc8_update(&parser->crc, byte);
    parser->state = (uint8_t)LORA_STATE_SEQUENCE;
    break;

  case LORA_STATE_SEQUENCE:
    parser->frame.sequence = byte;
    lora_frame_crc8_update(&parser->crc, byte);
    parser->state = (uint8_t)LORA_STATE_LENGTH;
    break;

  case LORA_STATE_LENGTH:
    if (byte > LORA_FRAME_MAX_PAYLOAD_LEN) {
      lora_frame_parser_reset(parser);
      return LORA_PARSE_FRAME_DROPPED;
    }
    parser->frame.length = byte;
    lora_frame_crc8_update(&parser->crc, byte);
    parser->state = (byte == 0u) ? (uint8_t)LORA_STATE_CRC
                                 : (uint8_t)LORA_STATE_PAYLOAD;
    break;

  case LORA_STATE_PAYLOAD:
    parser->frame.payload[parser->index++] = byte;
    lora_frame_crc8_update(&parser->crc, byte);
    if (parser->index >= parser->frame.length) {
      parser->state = (uint8_t)LORA_STATE_CRC;
    }
    break;

  case LORA_STATE_CRC:
    if (byte != parser->crc) {
      lora_frame_parser_reset(parser);
      return LORA_PARSE_FRAME_DROPPED;
    }
    parser->state = (uint8_t)LORA_STATE_EOF;
    break;

  case LORA_STATE_EOF:
    if (byte != LORA_FRAME_EOF) {
      lora_frame_parser_reset(parser);
      return LORA_PARSE_FRAME_DROPPED;
    }
    *out_frame = parser->frame;
    lora_frame_parser_reset(parser);
    return LORA_PARSE_FRAME_READY;

  default:
    lora_frame_parser_reset(parser);
    return LORA_PARSE_FRAME_DROPPED;
  }

  return LORA_PARSE_IN_PROGRESS;
}

app_status_t lora_frame_encode(uint8_t type, uint8_t sequence,
                               const uint8_t *payload, uint8_t length,
                               uint8_t *out, uint16_t out_size,
                               uint16_t *out_len) {
  uint16_t index = 0u;
  uint8_t i;
  uint8_t crc = 0u;

  if ((out == NULL) || (out_len == NULL)) {
    return APP_STATUS_INVALID_ARG;
  }

  if ((length > 0u) && (payload == NULL)) {
    return APP_STATUS_INVALID_ARG;
  }

  if (length > LORA_FRAME_MAX_PAYLOAD_LEN) {
    return APP_STATUS_INVALID_ARG;
  }

  if (out_size < (uint16_t)(length + 7u)) {
    return APP_STATUS_NO_MEMORY;
  }

  out[index++] = LORA_FRAME_SOF;

  out[index++] = LORA_FRAME_VERSION;
  lora_frame_crc8_update(&crc, LORA_FRAME_VERSION);

  out[index++] = type;
  lora_frame_crc8_update(&crc, type);

  out[index++] = sequence;
  lora_frame_crc8_update(&crc, sequence);

  out[index++] = length;
  lora_frame_crc8_update(&crc, length);

  for (i = 0u; i < length; i++) {
    out[index++] = payload[i];
    lora_frame_crc8_update(&crc, payload[i]);
  }

  out[index++] = crc;
  out[index++] = LORA_FRAME_EOF;
  *out_len = index;

  return APP_STATUS_OK;
}
