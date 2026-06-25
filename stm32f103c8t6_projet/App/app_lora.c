#include "app_tasks.h"

#include "app_context.h"
#include "bsp_lora.h"
#include "cmsis_os.h"
#include "lora_frame.h"

#include <stddef.h>

#define APP_LORA_REPORT_INTERVAL_MS 2000u
#define APP_LORA_SEND_TIMEOUT_MS 100u
#define APP_LORA_SENSOR_REPORT_PAYLOAD_LEN 20u

#define APP_LORA_ACTUATOR_PUMP_BIT (1u << 0)
#define APP_LORA_ACTUATOR_FAN_BIT (1u << 1)
#define APP_LORA_ACTUATOR_LIGHT_BIT (1u << 2)

static uint8_t s_lora_sequence;

/**
 * @brief 输出 LoRa 完整接收帧。
 *
 * @param frame 已通过 CRC 校验的 LoRa 帧。
 */
static void app_lora_debug_rx_frame(const lora_frame_t *frame) {
  uint8_t i;

  if (frame == NULL) {
    return;
  }

  app_debug_write("[LORA RX] type=0x");
  app_debug_write_hex8(frame->type);
  app_debug_write(" seq=");
  app_debug_write_u32(frame->sequence);
  app_debug_write(" len=");
  app_debug_write_u32(frame->length);
  app_debug_write(" payload=");

  for (i = 0u; i < frame->length; i++) {
    app_debug_write_hex8(frame->payload[i]);
    if (i < (uint8_t)(frame->length - 1u)) {
      app_debug_write(" ");
    }
  }

  app_debug_write("\r\n");
}

/**
 * @brief 输出 LoRa 阈值更新结果。
 *
 * @param threshold 当前阈值。
 */
static void app_lora_debug_threshold_updated(
    const app_control_threshold_t *threshold) {
  if (threshold == NULL) {
    return;
  }

  app_debug_write("[LORA SET] soil=");
  app_debug_write_u32(threshold->soil_dry_pct);
  app_debug_write(" temp=");
  app_debug_write_u32(threshold->temp_high_c);
  app_debug_write(" light=");
  app_debug_write_u32(threshold->light_dark_lux);
  app_debug_write("\r\n");
}

/**
 * @brief 写入 16 位大端数据。
 *
 * @param buffer 目标缓冲区。
 * @param value 待写入数据。
 */
static void app_write_u16_be(uint8_t *buffer, uint16_t value) {
  buffer[0] = (uint8_t)((value >> 8) & 0xFFu);
  buffer[1] = (uint8_t)(value & 0xFFu);
}

/**
 * @brief 写入 32 位大端数据。
 *
 * @param buffer 目标缓冲区。
 * @param value 待写入数据。
 */
static void app_write_u32_be(uint8_t *buffer, uint32_t value) {
  buffer[0] = (uint8_t)((value >> 24) & 0xFFu);
  buffer[1] = (uint8_t)((value >> 16) & 0xFFu);
  buffer[2] = (uint8_t)((value >> 8) & 0xFFu);
  buffer[3] = (uint8_t)(value & 0xFFu);
}

/**
 * @brief 打包传感器上报负载。
 *
 * Payload 格式：
 * temp, humi, soil, light_h, light_l, eco2_h, eco2_l,
 * tvoc_h, tvoc_l, valid_h, valid_l, actuator,
 * limit_soil, limit_temp, limit_light_h, limit_light_l, error_count[4]。
 *
 * @param state 当前系统状态。
 * @param payload 输出负载缓冲区，长度至少 APP_LORA_SENSOR_REPORT_PAYLOAD_LEN。
 */
static void app_lora_build_sensor_report_payload(
    const app_system_state_t *state, uint8_t *payload) {
  uint8_t actuator_bits = 0u;

  if (state->actuator.pump_on != 0u) {
    actuator_bits |= APP_LORA_ACTUATOR_PUMP_BIT;
  }
  if (state->actuator.fan_on != 0u) {
    actuator_bits |= APP_LORA_ACTUATOR_FAN_BIT;
  }
  if (state->actuator.light_on != 0u) {
    actuator_bits |= APP_LORA_ACTUATOR_LIGHT_BIT;
  }

  payload[0] = state->sensor.temperature_c;
  payload[1] = state->sensor.humidity_pct;
  payload[2] = state->sensor.soil_moisture_pct;
  app_write_u16_be(&payload[3], state->sensor.light_lux);
  app_write_u16_be(&payload[5], state->sensor.eco2_ppm);
  app_write_u16_be(&payload[7], state->sensor.tvoc_ppb);
  app_write_u16_be(&payload[9], state->sensor.valid_flags);
  payload[11] = actuator_bits;
  payload[12] = state->threshold.soil_dry_pct;
  payload[13] = state->threshold.temp_high_c;
  app_write_u16_be(&payload[14], state->threshold.light_dark_lux);
  app_write_u32_be(&payload[16], state->error_count);
}

/**
 * @brief 发送一次 LoRa 传感器状态上报。
 *
 * @return APP_STATUS_OK 表示发送成功。
 */
static app_status_t app_lora_send_sensor_report(void) {
  uint8_t payload[APP_LORA_SENSOR_REPORT_PAYLOAD_LEN];
  uint8_t tx_buf[LORA_FRAME_MAX_ENCODED_LEN];
  uint16_t tx_len = 0u;
  app_status_t status;

  app_lora_build_sensor_report_payload(&g_app_state, payload);

  status = lora_frame_encode((uint8_t)LORA_MSG_SENSOR_REPORT, s_lora_sequence,
                             payload, sizeof(payload), tx_buf, sizeof(tx_buf),
                             &tx_len);
  if (status != APP_STATUS_OK) {
    return status;
  }

  status = bsp_lora_send(tx_buf, tx_len, APP_LORA_SEND_TIMEOUT_MS);
  if (status == APP_STATUS_OK) {
    s_lora_sequence++;
  }

  return status;
}

/**
 * @brief 处理 LoRa 下行阈值配置帧。
 *
 * Payload 格式：soil_pct, temp_c, light_lux_h, light_lux_l。
 *
 * @param frame 已通过 CRC 校验的 LoRa 帧。
 */
static void app_lora_handle_threshold_frame(const lora_frame_t *frame) {
  app_control_threshold_t new_threshold;

  if ((frame == NULL) || (frame->length != 4u)) {
    g_app_state.error_count++;
    app_debug_stage("LoRa SET_THRESHOLD bad length");
    return;
  }

  new_threshold.soil_dry_pct = frame->payload[0];
  new_threshold.temp_high_c = frame->payload[1];
  new_threshold.light_dark_lux =
      ((uint16_t)frame->payload[2] << 8) | frame->payload[3];

  if (app_threshold_is_valid(&new_threshold) == 0u) {
    g_app_state.error_count++;
    app_debug_stage("LoRa SET_THRESHOLD invalid value");
    return;
  }

  g_app_state.threshold = new_threshold;
  app_lora_debug_threshold_updated(&g_app_state.threshold);
}

/**
 * @brief 分发 LoRa 完整帧。
 *
 * @param frame 已通过 CRC 校验的 LoRa 帧。
 */
static void app_lora_dispatch_frame(const lora_frame_t *frame) {
  if (frame == NULL) {
    return;
  }

  app_lora_debug_rx_frame(frame);

  switch ((lora_msg_type_t)frame->type) {
  case LORA_MSG_SET_THRESHOLD:
    app_lora_handle_threshold_frame(frame);
    break;

  case LORA_MSG_GET_STATUS:
    if (app_lora_send_sensor_report() != APP_STATUS_OK) {
      g_app_state.error_count++;
      app_debug_stage("LoRa GET_STATUS report FAIL");
    } else {
      app_debug_stage("LoRa GET_STATUS report OK");
    }
    break;

  default:
    g_app_state.error_count++;
    app_debug_stage("LoRa unknown frame type");
    break;
  }
}

void app_lora_task(void *argument) {
  uint8_t rx_buf[64];
  lora_frame_t frame;
  lora_frame_parser_t parser;
  uint32_t last_report_tick;

  (void)argument;

  app_debug_stage("LoraTask start");

  lora_frame_parser_init(&parser);
  last_report_tick = osKernelGetTickCount();

  if (bsp_lora_init() != APP_STATUS_OK) {
    g_app_state.error_count++;
    app_debug_stage("LoRa init FAIL");
  } else {
    app_debug_stage("LoRa init OK");
  }

  for (;;) {
    uint16_t i;
    uint32_t now_tick = osKernelGetTickCount();
    uint16_t rx_len = bsp_lora_read(rx_buf, sizeof(rx_buf));

    if (rx_len > 0u) {
      for (i = 0u; i < rx_len; i++) {
        if (lora_frame_parse_byte(&parser, rx_buf[i], &frame) ==
            LORA_PARSE_FRAME_READY) {
          app_lora_dispatch_frame(&frame);
        }
      }
    }

    if ((now_tick - last_report_tick) >= APP_LORA_REPORT_INTERVAL_MS) {
      if (app_lora_send_sensor_report() != APP_STATUS_OK) {
        g_app_state.error_count++;
      }
      last_report_tick = now_tick;
    }

    osDelay(100);
  }
}
