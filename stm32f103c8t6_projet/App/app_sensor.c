#include "app_tasks.h"

#include "app_context.h"
#include "bh1750.h"
#include "bsp_adc.h"
#include "bsp_time.h"
#include "ccs811.h"
#include "cmsis_os.h"
#include "dht11.h"

#define APP_SENSOR_ADC_TIMEOUT_MS 20u
#define APP_SENSOR_SOIL_SAMPLE_COUNT 5u
#define APP_SENSOR_ADC_MAX_VALUE 4095u
#define APP_SENSOR_CCS811_RETRY_INTERVAL_MS 5000u
#define APP_SENSOR_CCS811_LORA_DIAG_ENABLE 0u

static uint8_t s_ccs811_ready;
static uint32_t s_ccs811_last_retry_tick;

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
 *
 * @param now_tick 当前系统 tick。
 */
static void app_sensor_update_ccs811(uint32_t now_tick) {
  ccs811_data_t data;
  app_status_t status;

  if (s_ccs811_ready == 0u) {
    if ((now_tick - s_ccs811_last_retry_tick) <
        APP_SENSOR_CCS811_RETRY_INTERVAL_MS) {
      return;
    }

    s_ccs811_last_retry_tick = now_tick;
    status = ccs811_init();
    if (status != APP_STATUS_OK) {
      g_app_state.sensor.valid_flags &=
          (uint16_t) ~(APP_SENSOR_VALID_ECO2 | APP_SENSOR_VALID_TVOC);
      g_app_state.error_count++;
      app_debug_write("[CCS811] retry FAIL ");
      app_debug_write(app_status_to_string(status));
      app_debug_write("\r\n");
      return;
    }

    s_ccs811_ready = 1u;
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
    s_ccs811_ready = 0u;
    g_app_state.error_count++;
  }
}

/**
 * @brief 将 CCS811 诊断信息临时映射到传感器字段。
 *
 * 仅在调试阶段使用，正式上报时保持关闭。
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
    s_ccs811_ready = 0u;
    s_ccs811_last_retry_tick = osKernelGetTickCount();
  } else {
    s_ccs811_ready = 1u;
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
