#ifndef LORA_FRAME_H
#define LORA_FRAME_H

#include "app_error.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief LoRa 协议帧头。 */
#define LORA_FRAME_SOF 0xAAu

/** @brief LoRa 协议帧尾。 */
#define LORA_FRAME_EOF 0x55u

/** @brief 当前协议版本。 */
#define LORA_FRAME_VERSION 0x01u

/** @brief 单帧最大负载长度，控制 RAM 占用。 */
#define LORA_FRAME_MAX_PAYLOAD_LEN 32u

/** @brief 编码后单帧最大字节数。 */
#define LORA_FRAME_MAX_ENCODED_LEN (LORA_FRAME_MAX_PAYLOAD_LEN + 7u)

/**
 * @brief LoRa 消息类型。
 */
typedef enum {
  LORA_MSG_SENSOR_REPORT = 0x01u,  /**< 设备上报传感器数据。 */
  LORA_MSG_SET_THRESHOLD = 0x02u,  /**< 远程下发控制阈值。 */
  LORA_MSG_GET_STATUS = 0x03u,     /**< 远程查询设备状态。 */
  LORA_MSG_ACK = 0x04u,            /**< 应答帧。 */
  LORA_MSG_ERROR_REPORT = 0x05u,   /**< 设备上报错误。 */
} lora_msg_type_t;

/**
 * @brief 逐字节解析结果。
 */
typedef enum {
  LORA_PARSE_IN_PROGRESS = 0,      /**< 正在收集一帧。 */
  LORA_PARSE_FRAME_READY,          /**< 已解析出完整有效帧。 */
  LORA_PARSE_FRAME_DROPPED,        /**< 当前字节导致帧被丢弃。 */
} lora_parse_result_t;

/**
 * @brief 解码后的 LoRa 帧。
 */
typedef struct {
  uint8_t version;                                  /**< 协议版本。 */
  uint8_t type;                                     /**< 消息类型。 */
  uint8_t sequence;                                 /**< 帧序号。 */
  uint8_t length;                                   /**< 负载长度。 */
  uint8_t payload[LORA_FRAME_MAX_PAYLOAD_LEN];      /**< 负载数据。 */
} lora_frame_t;

/**
 * @brief LoRa 逐字节解析器状态。
 */
typedef struct {
  uint8_t state;                                    /**< 内部状态机状态。 */
  uint8_t index;                                    /**< 当前负载写入位置。 */
  uint8_t crc;                                      /**< 累计 CRC。 */
  lora_frame_t frame;                               /**< 正在解析的帧。 */
} lora_frame_parser_t;

/**
 * @brief 初始化 LoRa 帧解析器。
 *
 * @param parser 解析器对象。
 */
void lora_frame_parser_init(lora_frame_parser_t *parser);

/**
 * @brief 向解析器输入 1 个字节。
 *
 * @param parser 解析器对象。
 * @param byte 新收到的字节。
 * @param out_frame 解析成功时输出完整帧。
 * @return 解析状态，参考 lora_parse_result_t。
 */
lora_parse_result_t lora_frame_parse_byte(lora_frame_parser_t *parser,
                                          uint8_t byte,
                                          lora_frame_t *out_frame);

/**
 * @brief 编码一帧 LoRa 协议数据。
 *
 * 帧格式：
 * SOF VERSION TYPE SEQUENCE LENGTH PAYLOAD CRC EOF
 *
 * @param type 消息类型。
 * @param sequence 帧序号。
 * @param payload 负载指针，length 为 0 时可为 NULL。
 * @param length 负载长度。
 * @param out 输出缓冲区。
 * @param out_size 输出缓冲区大小。
 * @param out_len 实际编码长度。
 * @return APP_STATUS_OK 表示编码成功。
 */
app_status_t lora_frame_encode(uint8_t type, uint8_t sequence,
                               const uint8_t *payload, uint8_t length,
                               uint8_t *out, uint16_t out_size,
                               uint16_t *out_len);

/**
 * @brief 计算 LoRa 协议 CRC8。
 *
 * 当前使用多项式 0x07，初值 0x00。
 *
 * @param data 输入数据。
 * @param length 数据长度。
 * @return CRC8 结果。
 */
uint8_t lora_frame_crc8(const uint8_t *data, uint16_t length);

#ifdef __cplusplus
}
#endif

#endif /* LORA_FRAME_H */
