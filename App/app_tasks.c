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
#include "st7735.h"
#include "usart.h"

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

#define APP_DISPLAY_REFRESH_MS 1000u
#define APP_DISPLAY_BG_COLOR ST7735_COLOR_BLACK
#define APP_DISPLAY_FG_COLOR ST7735_COLOR_WHITE
#define APP_DISPLAY_TITLE_COLOR ST7735_COLOR_CYAN
#define APP_DISPLAY_OK_COLOR ST7735_COLOR_GREEN
#define APP_DISPLAY_WARN_COLOR ST7735_COLOR_YELLOW
#define APP_DISPLAY_LINE_HEIGHT 12u
#define APP_DISPLAY_VALUE_X 54u
#define APP_DISPLAY_VALUE_W (ST7735_WIDTH - APP_DISPLAY_VALUE_X)
#define APP_DEBUG_UART_TIMEOUT_MS 10u
#define APP_DEBUG_MAX_TEXT_LEN 96u

/**
 * @brief LCD 页面缓存。
 */
typedef struct {
  uint8_t initialized;       /**< 0 表示缓存尚未初始化。 */
  uint8_t temperature_c;     /**< 上次显示的温度。 */
  uint8_t humidity_pct;      /**< 上次显示的湿度。 */
  uint8_t soil_pct;          /**< 上次显示的土壤湿度。 */
  uint16_t light_lux;        /**< 上次显示的光照。 */
  uint16_t eco2_ppm;         /**< 上次显示的 eCO2。 */
  uint16_t tvoc_ppb;         /**< 上次显示的 TVOC。 */
  uint16_t valid_flags;      /**< 上次显示的数据有效位。 */
  uint8_t pump_on;           /**< 上次显示的水泵状态。 */
  uint8_t fan_on;            /**< 上次显示的风扇状态。 */
  uint8_t light_on;          /**< 上次显示的补光灯状态。 */
  uint32_t error_count;      /**< 上次显示的错误计数。 */
} app_display_cache_t;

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
 * @brief 通过 USART1 输出短文本。
 *
 * 仅用于关键阶段调试，避免引入日志任务、互斥锁或大量阻塞输出。
 *
 * @param text 待输出字符串。
 */
static void app_debug_uart1_write(const char *text) {
  uint16_t len = 0u;

  if (text == NULL) {
    return;
  }

  while ((len < APP_DEBUG_MAX_TEXT_LEN) && (text[len] != '\0')) {
    len++;
  }

  if (len > 0u) {
    (void)HAL_UART_Transmit(&huart1, (uint8_t *)text, len,
                            APP_DEBUG_UART_TIMEOUT_MS);
  }
}

/**
 * @brief 通过 USART1 输出无符号整数。
 *
 * @param value 待输出数值。
 */
static void app_debug_uart1_write_u32(uint32_t value) {
  char buffer[11];
  uint8_t pos = sizeof(buffer);

  buffer[--pos] = '\0';
  do {
    buffer[--pos] = (char)('0' + (value % 10u));
    value /= 10u;
  } while ((value > 0u) && (pos > 0u));

  app_debug_uart1_write(&buffer[pos]);
}

/**
 * @brief 通过 USART1 输出 8 位十六进制数。
 *
 * @param value 待输出数值。
 */
static void app_debug_uart1_write_hex8(uint8_t value) {
  static const char hex[] = "0123456789ABCDEF";
  char buffer[3];

  buffer[0] = hex[(value >> 4u) & 0x0Fu];
  buffer[1] = hex[value & 0x0Fu];
  buffer[2] = '\0';

  app_debug_uart1_write(buffer);
}

/**
 * @brief 输出阶段状态。
 *
 * @param text 阶段文本。
 */
static void app_debug_stage(const char *text) {
  app_debug_uart1_write("[APP] ");
  app_debug_uart1_write(text);
  app_debug_uart1_write("\r\n");
}

/**
 * @brief 输出初始化结果。
 *
 * @param tag 模块标签。
 * @param status 初始化状态。
 */
static void app_debug_init_status(const char *tag, app_status_t status) {
  app_debug_uart1_write("[INIT] ");
  app_debug_uart1_write(tag);
  if (status == APP_STATUS_OK) {
    app_debug_uart1_write(" OK\r\n");
  } else {
    app_debug_uart1_write(" FAIL ");
    app_debug_uart1_write(app_status_to_string(status));
    app_debug_uart1_write("\r\n");
  }
}

/**
 * @brief 输出 LoRa 完整接收帧。
 *
 * @param frame 已通过 CRC 校验的 LoRa 帧。
 */
static void app_debug_lora_rx_frame(const lora_frame_t *frame) {
  uint8_t i;

  if (frame == NULL) {
    return;
  }

  app_debug_uart1_write("[LORA RX] type=0x");
  app_debug_uart1_write_hex8(frame->type);
  app_debug_uart1_write(" seq=");
  app_debug_uart1_write_u32(frame->sequence);
  app_debug_uart1_write(" len=");
  app_debug_uart1_write_u32(frame->length);
  app_debug_uart1_write(" payload=");

  for (i = 0u; i < frame->length; i++) {
    app_debug_uart1_write_hex8(frame->payload[i]);
    if (i < (uint8_t)(frame->length - 1u)) {
      app_debug_uart1_write(" ");
    }
  }

  app_debug_uart1_write("\r\n");
}

/**
 * @brief 输出 LoRa 阈值更新结果。
 *
 * @param threshold 当前阈值。
 */
static void app_debug_lora_threshold_updated(
    const app_control_threshold_t *threshold) {
  if (threshold == NULL) {
    return;
  }

  app_debug_uart1_write("[LORA SET] soil=");
  app_debug_uart1_write_u32(threshold->soil_dry_pct);
  app_debug_uart1_write(" temp=");
  app_debug_uart1_write_u32(threshold->temp_high_c);
  app_debug_uart1_write(" light=");
  app_debug_uart1_write_u32(threshold->light_dark_lux);
  app_debug_uart1_write("\r\n");
}

/**
 * @brief 清除 LCD 数值区域。
 *
 * @param y 行起始 Y 坐标。
 */
static void app_display_clear_value_area(uint16_t y) {
  st7735_fill_rect(APP_DISPLAY_VALUE_X, y, APP_DISPLAY_VALUE_W,
                   APP_DISPLAY_LINE_HEIGHT, APP_DISPLAY_BG_COLOR);
}

/**
 * @brief 绘制传感器数值区域。
 *
 * @param y 行起始 Y 坐标。
 * @param value 数值。
 * @param valid 0 表示无效，非 0 表示有效。
 * @param unit 单位字符串。
 */
static void app_display_draw_value(uint16_t y, uint32_t value, uint8_t valid,
                                   const char *unit) {
  app_display_clear_value_area(y);

  if (valid != 0u) {
    st7735_draw_u32(APP_DISPLAY_VALUE_X, y, value, APP_DISPLAY_OK_COLOR,
                    APP_DISPLAY_BG_COLOR, 1u);
    st7735_draw_string(92u, y, unit, APP_DISPLAY_FG_COLOR,
                       APP_DISPLAY_BG_COLOR, 1u);
  } else {
    st7735_draw_string(APP_DISPLAY_VALUE_X, y, "--", APP_DISPLAY_WARN_COLOR,
                       APP_DISPLAY_BG_COLOR, 1u);
  }
}

/**
 * @brief 绘制执行器状态区域。
 *
 * @param y 行起始 Y 坐标。
 * @param on 0 表示关闭，非 0 表示打开。
 */
static void app_display_draw_switch(uint16_t y, uint8_t on) {
  app_display_clear_value_area(y);
  st7735_draw_string(APP_DISPLAY_VALUE_X, y, (on != 0u) ? "ON" : "OFF",
                     (on != 0u) ? APP_DISPLAY_OK_COLOR : ST7735_COLOR_GRAY,
                     APP_DISPLAY_BG_COLOR, 1u);
}

/**
 * @brief 绘制 LCD 静态页面骨架。
 */
static void app_display_draw_static_page(void) {
  uint16_t y = 22u;

  st7735_clear(APP_DISPLAY_BG_COLOR);
  st7735_fill_rect(0u, 0u, ST7735_WIDTH, 18u, ST7735_COLOR_DARK);
  st7735_draw_string(4u, 3u, "AGRI MONITOR", APP_DISPLAY_TITLE_COLOR,
                     ST7735_COLOR_DARK, 1u);

  st7735_draw_string(4u, y, "TEMP", APP_DISPLAY_FG_COLOR,
                     APP_DISPLAY_BG_COLOR, 1u);
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  st7735_draw_string(4u, y, "HUM", APP_DISPLAY_FG_COLOR,
                     APP_DISPLAY_BG_COLOR, 1u);
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  st7735_draw_string(4u, y, "SOIL", APP_DISPLAY_FG_COLOR,
                     APP_DISPLAY_BG_COLOR, 1u);
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  st7735_draw_string(4u, y, "LIGHT", APP_DISPLAY_FG_COLOR,
                     APP_DISPLAY_BG_COLOR, 1u);
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  st7735_draw_string(4u, y, "ECO2", APP_DISPLAY_FG_COLOR,
                     APP_DISPLAY_BG_COLOR, 1u);
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  st7735_draw_string(4u, y, "TVOC", APP_DISPLAY_FG_COLOR,
                     APP_DISPLAY_BG_COLOR, 1u);

  y = 104u;
  st7735_draw_string(4u, y, "PUMP", APP_DISPLAY_FG_COLOR,
                     APP_DISPLAY_BG_COLOR, 1u);
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  st7735_draw_string(4u, y, "FAN", APP_DISPLAY_FG_COLOR, APP_DISPLAY_BG_COLOR,
                     1u);
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  st7735_draw_string(4u, y, "LAMP", APP_DISPLAY_FG_COLOR,
                     APP_DISPLAY_BG_COLOR, 1u);
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  st7735_draw_string(4u, y, "ERR", APP_DISPLAY_FG_COLOR, APP_DISPLAY_BG_COLOR,
                     1u);
}

/**
 * @brief 需要时刷新数值区域。
 *
 * @param cache LCD 页面缓存。
 * @param y 行起始 Y 坐标。
 * @param value 当前值。
 * @param last_value 上次显示值。
 * @param valid 当前有效状态。
 * @param last_valid 上次有效状态。
 * @param unit 单位字符串。
 */
static void app_display_update_value_if_changed(
    app_display_cache_t *cache, uint16_t y, uint32_t value,
    uint32_t last_value, uint8_t valid, uint8_t last_valid, const char *unit) {
  if ((cache->initialized == 0u) || (value != last_value) ||
      (valid != last_valid)) {
    app_display_draw_value(y, value, valid, unit);
  }
}

/**
 * @brief 需要时刷新开关状态区域。
 *
 * @param cache LCD 页面缓存。
 * @param y 行起始 Y 坐标。
 * @param on 当前状态。
 * @param last_on 上次显示状态。
 */
static void app_display_update_switch_if_changed(app_display_cache_t *cache,
                                                 uint16_t y, uint8_t on,
                                                 uint8_t last_on) {
  if ((cache->initialized == 0u) || (on != last_on)) {
    app_display_draw_switch(y, on);
  }
}

/**
 * @brief 按变化刷新 LCD 状态页。
 *
 * @param cache LCD 页面缓存。
 */
static void app_display_update_status_page(app_display_cache_t *cache) {
  uint16_t y = 22u;
  uint16_t valid = g_app_state.sensor.valid_flags;
  uint8_t temp_valid =
      (uint8_t)((valid & APP_SENSOR_VALID_TEMPERATURE) != 0u);
  uint8_t hum_valid = (uint8_t)((valid & APP_SENSOR_VALID_HUMIDITY) != 0u);
  uint8_t soil_valid = (uint8_t)((valid & APP_SENSOR_VALID_SOIL) != 0u);
  uint8_t light_valid = (uint8_t)((valid & APP_SENSOR_VALID_LIGHT) != 0u);
  uint8_t eco2_valid = (uint8_t)((valid & APP_SENSOR_VALID_ECO2) != 0u);
  uint8_t tvoc_valid = (uint8_t)((valid & APP_SENSOR_VALID_TVOC) != 0u);

  app_display_update_value_if_changed(
      cache, y, g_app_state.sensor.temperature_c, cache->temperature_c,
      temp_valid,
      (uint8_t)((cache->valid_flags & APP_SENSOR_VALID_TEMPERATURE) != 0u),
      "C");
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  app_display_update_value_if_changed(
      cache, y, g_app_state.sensor.humidity_pct, cache->humidity_pct,
      hum_valid,
      (uint8_t)((cache->valid_flags & APP_SENSOR_VALID_HUMIDITY) != 0u), "%");
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  app_display_update_value_if_changed(
      cache, y, g_app_state.sensor.soil_moisture_pct, cache->soil_pct,
      soil_valid,
      (uint8_t)((cache->valid_flags & APP_SENSOR_VALID_SOIL) != 0u), "%");
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  app_display_update_value_if_changed(
      cache, y, g_app_state.sensor.light_lux, cache->light_lux, light_valid,
      (uint8_t)((cache->valid_flags & APP_SENSOR_VALID_LIGHT) != 0u), "LX");
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  app_display_update_value_if_changed(
      cache, y, g_app_state.sensor.eco2_ppm, cache->eco2_ppm, eco2_valid,
      (uint8_t)((cache->valid_flags & APP_SENSOR_VALID_ECO2) != 0u), "PPM");
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  app_display_update_value_if_changed(
      cache, y, g_app_state.sensor.tvoc_ppb, cache->tvoc_ppb, tvoc_valid,
      (uint8_t)((cache->valid_flags & APP_SENSOR_VALID_TVOC) != 0u), "PPB");

  y = 104u;
  app_display_update_switch_if_changed(cache, y, g_app_state.actuator.pump_on,
                                       cache->pump_on);
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  app_display_update_switch_if_changed(cache, y, g_app_state.actuator.fan_on,
                                       cache->fan_on);
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  app_display_update_switch_if_changed(cache, y, g_app_state.actuator.light_on,
                                       cache->light_on);
  y = (uint16_t)(y + APP_DISPLAY_LINE_HEIGHT);
  app_display_update_value_if_changed(cache, y, g_app_state.error_count,
                                      cache->error_count, 1u, 1u, "");

  cache->temperature_c = g_app_state.sensor.temperature_c;
  cache->humidity_pct = g_app_state.sensor.humidity_pct;
  cache->soil_pct = g_app_state.sensor.soil_moisture_pct;
  cache->light_lux = g_app_state.sensor.light_lux;
  cache->eco2_ppm = g_app_state.sensor.eco2_ppm;
  cache->tvoc_ppb = g_app_state.sensor.tvoc_ppb;
  cache->valid_flags = valid;
  cache->pump_on = g_app_state.actuator.pump_on;
  cache->fan_on = g_app_state.actuator.fan_on;
  cache->light_on = g_app_state.actuator.light_on;
  cache->error_count = g_app_state.error_count;
  cache->initialized = 1u;
}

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
      app_debug_uart1_write("[CCS811] retry FAIL ");
      app_debug_uart1_write(app_status_to_string(status));
      app_debug_uart1_write("\r\n");
      return;
    }

    g_ccs811_ready = 1u;
    app_debug_stage("CCS811 retry OK");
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
  app_debug_lora_threshold_updated(&g_app_state.threshold);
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

  app_debug_lora_rx_frame(frame);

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

void app_display_task(void *argument) {
  app_display_cache_t display_cache = {0};
  uint8_t display_ready = 0u;
  app_status_t status;

  (void)argument;

  app_debug_stage("DisplayTask start");

  status = st7735_init();
  app_debug_init_status("lcd", status);
  if (status != APP_STATUS_OK) {
    g_app_state.error_count++;
  } else {
    app_display_draw_static_page();
    display_ready = 1u;
  }

  for (;;) {
    if (display_ready != 0u) {
      app_display_update_status_page(&display_cache);
    }
    osDelay(APP_DISPLAY_REFRESH_MS);
  }
}

void app_sensor_task(void *argument) {
  uint32_t now_tick;
  app_status_t status;

  (void)argument;

  app_debug_stage("SensorTask start");

  status = bsp_time_init();
  app_debug_init_status("time", status);
  if (status != APP_STATUS_OK) {
    g_app_state.error_count++;
  }

  status = bsp_adc_init();
  app_debug_init_status("adc", status);
  if (status != APP_STATUS_OK) {
    g_app_state.error_count++;
  }

  status = dht11_init();
  app_debug_init_status("dht11", status);
  if (status != APP_STATUS_OK) {
    g_app_state.error_count++;
  }

  status = bh1750_init();
  app_debug_init_status("bh1750", status);
  if (status != APP_STATUS_OK) {
    g_app_state.error_count++;
  }

  status = ccs811_init();
  app_debug_init_status("ccs811", status);
  if (status != APP_STATUS_OK) {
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

  app_debug_stage("ControlTask start");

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
