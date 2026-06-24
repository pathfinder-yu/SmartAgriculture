#include "app_tasks.h"

#include "bsp_adc.h"
#include "bsp_gpio.h"
#include "bsp_lora.h"
#include "bsp_time.h"
#include "bh1750.h"
#include "ccs811.h"
#include "cmsis_os.h"
#include "dht11.h"
#include "lora_frame.h"

#define APP_LORA_REPORT_INTERVAL_MS 2000u
#define APP_LORA_SEND_TIMEOUT_MS 100u
#define APP_LORA_SENSOR_REPORT_PAYLOAD_LEN 20u

#define APP_LORA_ACTUATOR_PUMP_BIT (1u << 0)
#define APP_LORA_ACTUATOR_FAN_BIT (1u << 1)
#define APP_LORA_ACTUATOR_LIGHT_BIT (1u << 2)

#define APP_CONTROL_SOIL_HYSTERESIS_PCT 5u
#define APP_CONTROL_TEMP_HYSTERESIS_C 2u
#define APP_CONTROL_LIGHT_HYSTERESIS_LUX 50u

#define APP_SENSOR_ADC_TIMEOUT_MS 20u
#define APP_SENSOR_SOIL_SAMPLE_COUNT 5u
#define APP_SENSOR_ADC_MAX_VALUE 4095u
#define APP_SENSOR_CCS811_RETRY_INTERVAL_MS 5000u
#define APP_SENSOR_CCS811_LORA_DIAG_ENABLE 0u

static app_system_state_t g_app_state = {
    .threshold =
        {
            .soil_dry_pct = APP_DEFAULT_SOIL_DRY_THRESHOLD_PCT,
            .temp_high_c = APP_DEFAULT_TEMP_HIGH_THRESHOLD_C,
            .light_dark_lux = APP_DEFAULT_LIGHT_DARK_THRESHOLD_LUX,
        },
};

static uint8_t g_lora_sequence;
static uint8_t g_ccs811_ready;
static uint32_t g_ccs811_last_retry_tick;

/**
 * @brief 采集 DHT11 温湿度并更新系统状态。
 */
static void app_sensor_update_dht11(void) {
  dht11_data_t data;
  app_status_t status;

  status = dht11_read(&data);
  if (status == APP_STATUS_OK) {
    g_app_state.sensor.temperature_c = data.temperature_c;
    g_app_state.sensor.humidity_pct = data.humidity_pct;
    g_app_state.sensor.valid_flags |=
        (APP_SENSOR_VALID_TEMPERATURE | APP_SENSOR_VALID_HUMIDITY);
  } else {
    g_app_state.sensor.valid_flags &=
        (uint16_t) ~(APP_SENSOR_VALID_TEMPERATURE | APP_SENSOR_VALID_HUMIDITY);
    g_app_state.error_count++;
  }
}

/**
 * @brief 将土壤湿度 ADC 原始值转换为百分比。
 *
 * 当前按常见模块假设：ADC 值越大越干，ADC 值越小越湿。
 *
 * @param raw ADC 原始值。
 * @return 土壤湿度百分比，范围 0~100。
 */
static uint8_t app_soil_raw_to_percent(uint16_t raw) {
  uint32_t dry_pct;

  if (raw > APP_SENSOR_ADC_MAX_VALUE) {
    raw = APP_SENSOR_ADC_MAX_VALUE;
  }

  dry_pct = ((uint32_t)raw * 100u + (APP_SENSOR_ADC_MAX_VALUE / 2u)) /
            APP_SENSOR_ADC_MAX_VALUE;

  if (dry_pct > 100u) {
    dry_pct = 100u;
  }

  return (uint8_t)(100u - dry_pct);
}

/**
 * @brief 采集土壤湿度并更新系统状态。
 */
static void app_sensor_update_soil(void) {
  uint16_t raw = 0u;
  app_status_t status;

  status = bsp_adc_read_average(BSP_ADC_CHANNEL_SOIL,
                                APP_SENSOR_SOIL_SAMPLE_COUNT, &raw,
                                APP_SENSOR_ADC_TIMEOUT_MS);
  if (status == APP_STATUS_OK) {
    g_app_state.sensor.soil_moisture_pct = app_soil_raw_to_percent(raw);
    g_app_state.sensor.valid_flags |= APP_SENSOR_VALID_SOIL;
  } else {
    g_app_state.sensor.valid_flags &= (uint16_t)~APP_SENSOR_VALID_SOIL;
    g_app_state.error_count++;
  }
}

/**
 * @brief 采集 BH1750 光照强度并更新系统状态。
 */
static void app_sensor_update_bh1750(void) {
  uint16_t lux = 0u;
  app_status_t status;

  status = bh1750_read_lux(&lux);
  if (status == APP_STATUS_OK) {
    g_app_state.sensor.light_lux = lux;
    g_app_state.sensor.valid_flags |= APP_SENSOR_VALID_LIGHT;
  } else {
    g_app_state.sensor.valid_flags &= (uint16_t)~APP_SENSOR_VALID_LIGHT;
    g_app_state.error_count++;
  }
}

/**
 * @brief 采集 CCS811 空气质量数据并更新系统状态。
 */
static void app_sensor_update_ccs811(uint32_t now_tick) {
  ccs811_data_t data;
  app_status_t status;

  if (g_ccs811_ready == 0u) {
    if ((now_tick - g_ccs811_last_retry_tick) <
        APP_SENSOR_CCS811_RETRY_INTERVAL_MS) {
      return;
    }

    g_ccs811_last_retry_tick = now_tick;
    status = ccs811_init();
    if (status != APP_STATUS_OK) {
      g_app_state.sensor.valid_flags &=
          (uint16_t) ~(APP_SENSOR_VALID_ECO2 | APP_SENSOR_VALID_TVOC);
      g_app_state.error_count++;
      return;
    }

    g_ccs811_ready = 1u;
  }

  status = ccs811_read_data(&data);
  if (status == APP_STATUS_OK) {
    g_app_state.sensor.eco2_ppm = data.eco2_ppm;
    g_app_state.sensor.tvoc_ppb = data.tvoc_ppb;
    g_app_state.sensor.valid_flags |=
        (APP_SENSOR_VALID_ECO2 | APP_SENSOR_VALID_TVOC);
  } else if (status != APP_STATUS_NOT_READY) {
    g_app_state.sensor.valid_flags &=
        (uint16_t) ~(APP_SENSOR_VALID_ECO2 | APP_SENSOR_VALID_TVOC);
    g_ccs811_ready = 0u;
    g_app_state.error_count++;
  }
}

/**
 * @brief 将 CCS811 诊断信息临时映射到传感器字段。
 *
 * 仅在调试阶段使用：当 CCS811 数据无效时，LoRa 日志里的 eco2/tvoc
 * 不再代表真实空气质量，而是用于定位初始化失败阶段。
 */
static void app_sensor_set_ccs811_diag_fields(void) {
#if APP_SENSOR_CCS811_LORA_DIAG_ENABLE
  ccs811_diag_t diag;

  if ((g_app_state.sensor.valid_flags &
       (APP_SENSOR_VALID_ECO2 | APP_SENSOR_VALID_TVOC)) !=
      (APP_SENSOR_VALID_ECO2 | APP_SENSOR_VALID_TVOC)) {
    if (ccs811_get_diag(&diag) == APP_STATUS_OK) {
      g_app_state.sensor.eco2_ppm =
          (uint16_t)(((uint16_t)diag.stage << 8u) |
                     ((uint16_t)diag.status & 0xFFu));
      g_app_state.sensor.tvoc_ppb =
          (uint16_t)(((uint16_t)diag.hw_id << 8u) | diag.status_reg);
    }
  }
#endif
}

/**
 * @brief 限制 8 位阈值加法结果。
 *
 * @param value 原始值。
 * @param delta 增量。
 * @param max 最大允许值。
 * @return 饱和后的结果。
 */
static uint8_t app_u8_saturating_add(uint8_t value, uint8_t delta,
                                     uint8_t max) {
  if (delta > max) {
    return max;
  }

  if (value > (uint8_t)(max - delta)) {
    return max;
  }

  return (uint8_t)(value + delta);
}

/**
 * @brief 限制 8 位阈值减法结果。
 *
 * @param value 原始值。
 * @param delta 减量。
 * @return 饱和后的结果。
 */
static uint8_t app_u8_saturating_sub(uint8_t value, uint8_t delta) {
  if (value < delta) {
    return 0u;
  }

  return (uint8_t)(value - delta);
}

/**
 * @brief 限制 16 位阈值加法结果。
 *
 * @param value 原始值。
 * @param delta 增量。
 * @param max 最大允许值。
 * @return 饱和后的结果。
 */
static uint16_t app_u16_saturating_add(uint16_t value, uint16_t delta,
                                       uint16_t max) {
  if (delta > max) {
    return max;
  }

  if (value > (uint16_t)(max - delta)) {
    return max;
  }

  return (uint16_t)(value + delta);
}

/**
 * @brief 检查远程下发阈值是否在合理范围内。
 *
 * @param threshold 待检查阈值。
 * @return 1 表示有效，0 表示无效。
 */
static uint8_t app_threshold_is_valid(const app_control_threshold_t *threshold) {
  if (threshold == NULL) {
    return 0u;
  }

  if (threshold->soil_dry_pct > 100u) {
    return 0u;
  }

  if (threshold->temp_high_c > 80u) {
    return 0u;
  }

  if (threshold->light_dark_lux > 20000u) {
    return 0u;
  }

  return 1u;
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

  status = lora_frame_encode((uint8_t)LORA_MSG_SENSOR_REPORT, g_lora_sequence,
                             payload, sizeof(payload), tx_buf, sizeof(tx_buf),
                             &tx_len);
  if (status != APP_STATUS_OK) {
    return status;
  }

  status = bsp_lora_send(tx_buf, tx_len, APP_LORA_SEND_TIMEOUT_MS);
  if (status == APP_STATUS_OK) {
    g_lora_sequence++;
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
    return;
  }

  new_threshold.soil_dry_pct = frame->payload[0];
  new_threshold.temp_high_c = frame->payload[1];
  new_threshold.light_dark_lux =
      ((uint16_t)frame->payload[2] << 8) | frame->payload[3];

  if (app_threshold_is_valid(&new_threshold) == 0u) {
    g_app_state.error_count++;
    return;
  }

  g_app_state.threshold = new_threshold;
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

  switch ((lora_msg_type_t)frame->type) {
  case LORA_MSG_SET_THRESHOLD:
    app_lora_handle_threshold_frame(frame);
    break;

  case LORA_MSG_GET_STATUS:
    /* 后续在这里触发一次立即状态上报 */
    break;

  default:
    g_app_state.error_count++;
    break;
  }
}

void app_display_task(void *argument) {
  (void)argument;

  for (;;) {
    /*
     * Next stage:
     * - read a snapshot from the shared app state
     * - refresh LCD page at a fixed low rate
     * - scan keys and publish UI events
     */
    osDelay(300);
  }
}

void app_sensor_task(void *argument) {
  uint32_t now_tick;

  (void)argument;

  if (bsp_time_init() != APP_STATUS_OK) {
    g_app_state.error_count++;
  }

  if (bsp_adc_init() != APP_STATUS_OK) {
    g_app_state.error_count++;
  }

  if (dht11_init() != APP_STATUS_OK) {
    g_app_state.error_count++;
  }

  if (bh1750_init() != APP_STATUS_OK) {
    g_app_state.error_count++;
  }

  if (ccs811_init() != APP_STATUS_OK) {
    g_app_state.error_count++;
    g_ccs811_ready = 0u;
    g_ccs811_last_retry_tick = osKernelGetTickCount();
  } else {
    g_ccs811_ready = 1u;
  }

  for (;;) {
    now_tick = osKernelGetTickCount();
    app_sensor_update_dht11();
    app_sensor_update_soil();
    app_sensor_update_bh1750();
    app_sensor_update_ccs811(now_tick);
    app_sensor_set_ccs811_diag_fields();
    g_app_state.sensor.timestamp_ms = now_tick;
    osDelay(1000);
  }
}

void app_control_task(void *argument) {
  uint8_t soil_off_threshold;
  uint8_t temp_off_threshold;
  uint16_t light_off_threshold;

  (void)argument;

  bsp_gpio_init_safe_state();

  for (;;) {
    soil_off_threshold = app_u8_saturating_add(
        g_app_state.threshold.soil_dry_pct, APP_CONTROL_SOIL_HYSTERESIS_PCT,
        100u);
    temp_off_threshold = app_u8_saturating_sub(
        g_app_state.threshold.temp_high_c, APP_CONTROL_TEMP_HYSTERESIS_C);
    light_off_threshold = app_u16_saturating_add(
        g_app_state.threshold.light_dark_lux,
        APP_CONTROL_LIGHT_HYSTERESIS_LUX, 65535u);

    if ((g_app_state.sensor.valid_flags & APP_SENSOR_VALID_SOIL) == 0u) {
      g_app_state.actuator.pump_on = 0u;
    } else if ((g_app_state.sensor.soil_moisture_pct <
                g_app_state.threshold.soil_dry_pct) &&
               (g_app_state.sensor.soil_moisture_pct > 0u)) {
      g_app_state.actuator.pump_on = 1u;
    } else if (g_app_state.sensor.soil_moisture_pct > soil_off_threshold) {
      g_app_state.actuator.pump_on = 0u;
    }

    if ((g_app_state.sensor.valid_flags & APP_SENSOR_VALID_TEMPERATURE) == 0u) {
      g_app_state.actuator.fan_on = 0u;
    } else if (g_app_state.sensor.temperature_c >
               g_app_state.threshold.temp_high_c) {
      g_app_state.actuator.fan_on = 1u;
    } else if (g_app_state.sensor.temperature_c < temp_off_threshold) {
      g_app_state.actuator.fan_on = 0u;
    }

    if ((g_app_state.sensor.valid_flags & APP_SENSOR_VALID_LIGHT) == 0u) {
      g_app_state.actuator.light_on = 0u;
    } else if (g_app_state.sensor.light_lux <
               g_app_state.threshold.light_dark_lux) {
      g_app_state.actuator.light_on = 1u;
    } else if (g_app_state.sensor.light_lux > light_off_threshold) {
      g_app_state.actuator.light_on = 0u;
    }

    (void)bsp_gpio_output_write(BSP_GPIO_OUTPUT_PUMP,
                                g_app_state.actuator.pump_on);
    (void)bsp_gpio_output_write(BSP_GPIO_OUTPUT_FAN,
                                g_app_state.actuator.fan_on);
    (void)bsp_gpio_output_write(BSP_GPIO_OUTPUT_LIGHT,
                                g_app_state.actuator.light_on);

    osDelay(200);
  }
}

void app_lora_task(void *argument) {
  uint8_t rx_buf[64];
  lora_frame_t frame;
  lora_frame_parser_t parser;
  uint32_t last_report_tick;

  (void)argument;

  lora_frame_parser_init(&parser);
  last_report_tick = osKernelGetTickCount();

  if (bsp_lora_init() != APP_STATUS_OK) {
    g_app_state.error_count++;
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
