#include "app_tasks.h"

#include "app_context.h"
#include "bsp_gpio.h"
#include "cmsis_os.h"
#include "st7735.h"

#include <stddef.h>

#define APP_DISPLAY_KEY_SCAN_MS 50u
#define APP_DISPLAY_STATUS_REFRESH_MS 1000u
#define APP_DISPLAY_KEY_DEBOUNCE_TICKS 1u
#define APP_DISPLAY_KEY_REPEAT_START_TICKS 12u
#define APP_DISPLAY_KEY_REPEAT_INTERVAL_TICKS 3u
#define APP_DISPLAY_BG_COLOR ST7735_COLOR_BLACK
#define APP_DISPLAY_FG_COLOR ST7735_COLOR_WHITE
#define APP_DISPLAY_TITLE_COLOR ST7735_COLOR_CYAN
#define APP_DISPLAY_OK_COLOR ST7735_COLOR_GREEN
#define APP_DISPLAY_WARN_COLOR ST7735_COLOR_YELLOW
#define APP_DISPLAY_LINE_HEIGHT 12u
#define APP_DISPLAY_VALUE_X 54u
#define APP_DISPLAY_VALUE_W (ST7735_WIDTH - APP_DISPLAY_VALUE_X)
#define APP_DISPLAY_THRESHOLD_LABEL_X 16u
#define APP_DISPLAY_THRESHOLD_VALUE_X 76u
#define APP_DISPLAY_THRESHOLD_UNIT_X 110u
#define APP_DISPLAY_THRESHOLD_ROW_H 12u
#define APP_DISPLAY_THRESHOLD_ROW0_Y 34u
#define APP_DISPLAY_THRESHOLD_ROW_STEP 18u

#define APP_THRESHOLD_SOIL_STEP_PCT 1u
#define APP_THRESHOLD_TEMP_STEP_C 1u
#define APP_THRESHOLD_LIGHT_STEP_LUX 5u
#define APP_THRESHOLD_SOIL_MAX_PCT 100u
#define APP_THRESHOLD_TEMP_MAX_C 80u
#define APP_THRESHOLD_LIGHT_MAX_LUX 20000u

/**
 * @brief LCD 页面类型。
 */
typedef enum {
  APP_DISPLAY_PAGE_STATUS = 0,     /**< 传感器和执行器状态页。 */
  APP_DISPLAY_PAGE_THRESHOLD,      /**< 阈值查看和编辑页。 */
} app_display_page_t;

/**
 * @brief 可编辑阈值条目。
 */
typedef enum {
  APP_THRESHOLD_ITEM_SOIL = 0,     /**< 土壤湿度下限。 */
  APP_THRESHOLD_ITEM_TEMP,         /**< 温度上限。 */
  APP_THRESHOLD_ITEM_LIGHT,        /**< 光照下限。 */
  APP_THRESHOLD_ITEM_COUNT
} app_threshold_item_t;

/**
 * @brief LCD 状态页缓存。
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

/**
 * @brief 阈值页面缓存。
 */
typedef struct {
  uint8_t initialized;                     /**< 0 表示缓存尚未初始化。 */
  uint8_t edit_mode;                       /**< 0 浏览模式，1 编辑模式。 */
  app_threshold_item_t selected_item;      /**< 上次显示的选中条目。 */
  app_control_threshold_t threshold;       /**< 上次显示的阈值草稿。 */
} app_threshold_display_cache_t;

/**
 * @brief 按键消抖状态。
 */
typedef struct {
  uint8_t stable_pressed;      /**< 当前稳定按下状态。 */
  uint8_t last_raw_pressed;    /**< 上一次原始采样状态。 */
  uint8_t debounce_ticks;      /**< 原始状态连续稳定次数。 */
  uint8_t hold_ticks;          /**< 稳定按下后的持续计数。 */
  uint8_t repeat_ticks;        /**< 长按连发间隔计数。 */
} app_key_state_t;

/**
 * @brief 一轮扫描得到的按键事件。
 */
typedef struct {
  uint8_t pressed[BSP_GPIO_KEY_COUNT];     /**< 1 表示本轮检测到按下边沿。 */
  uint8_t repeated[BSP_GPIO_KEY_COUNT];    /**< 1 表示本轮检测到长按连发。 */
} app_key_events_t;

/**
 * @brief LCD UI 运行状态。
 */
typedef struct {
  app_display_page_t page;                 /**< 当前页面。 */
  app_threshold_item_t selected_item;      /**< 阈值页当前选中项。 */
  uint8_t edit_mode;                       /**< 阈值页编辑状态。 */
  uint8_t page_dirty;                      /**< 页面骨架需要重绘。 */
  uint8_t threshold_dirty;                 /**< 阈值页局部内容需要刷新。 */
  uint32_t last_status_refresh_tick;       /**< 状态页上次刷新 tick。 */
  app_control_threshold_t draft_threshold; /**< 阈值编辑草稿。 */
  app_display_cache_t status_cache;        /**< 状态页缓存。 */
  app_threshold_display_cache_t threshold_cache; /**< 阈值页缓存。 */
  app_key_state_t key_state[BSP_GPIO_KEY_COUNT]; /**< 按键消抖状态。 */
} app_display_context_t;

/**
 * @brief 输出本地 UI 阈值保存结果。
 *
 * @param threshold 当前阈值。
 */
static void app_display_debug_threshold_saved(
    const app_control_threshold_t *threshold) {
  if (threshold == NULL) {
    return;
  }

  app_debug_write("[UI SAVE] soil=");
  app_debug_write_u32(threshold->soil_dry_pct);
  app_debug_write(" temp=");
  app_debug_write_u32(threshold->temp_high_c);
  app_debug_write(" light=");
  app_debug_write_u32(threshold->light_dark_lux);
  app_debug_write("\r\n");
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
 * @brief 绘制 LCD 状态页静态骨架。
 */
static void app_display_draw_status_page(void) {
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
 * @brief 获取阈值条目显示标签。
 */
static const char *app_threshold_item_label(app_threshold_item_t item) {
  switch (item) {
  case APP_THRESHOLD_ITEM_SOIL:
    return "SOIL";
  case APP_THRESHOLD_ITEM_TEMP:
    return "TEMP";
  case APP_THRESHOLD_ITEM_LIGHT:
    return "LIGHT";
  default:
    return "";
  }
}

/**
 * @brief 获取阈值条目显示单位。
 */
static const char *app_threshold_item_unit(app_threshold_item_t item) {
  switch (item) {
  case APP_THRESHOLD_ITEM_SOIL:
    return "%";
  case APP_THRESHOLD_ITEM_TEMP:
    return "C";
  case APP_THRESHOLD_ITEM_LIGHT:
    return "LX";
  default:
    return "";
  }
}

/**
 * @brief 获取阈值条目的当前数值。
 */
static uint32_t app_threshold_item_value(
    const app_control_threshold_t *threshold, app_threshold_item_t item) {
  if (threshold == NULL) {
    return 0u;
  }

  switch (item) {
  case APP_THRESHOLD_ITEM_SOIL:
    return threshold->soil_dry_pct;
  case APP_THRESHOLD_ITEM_TEMP:
    return threshold->temp_high_c;
  case APP_THRESHOLD_ITEM_LIGHT:
    return threshold->light_dark_lux;
  default:
    return 0u;
  }
}

/**
 * @brief 获取阈值条目所在行的 Y 坐标。
 */
static uint16_t app_threshold_item_y(app_threshold_item_t item) {
  return (uint16_t)(APP_DISPLAY_THRESHOLD_ROW0_Y +
                    ((uint16_t)item * APP_DISPLAY_THRESHOLD_ROW_STEP));
}

/**
 * @brief 绘制 LCD 阈值页静态骨架。
 */
static void app_display_draw_threshold_page(void) {
  st7735_clear(APP_DISPLAY_BG_COLOR);
  st7735_fill_rect(0u, 0u, ST7735_WIDTH, 18u, ST7735_COLOR_DARK);
  st7735_draw_string(4u, 3u, "LIMIT SET", APP_DISPLAY_TITLE_COLOR,
                     ST7735_COLOR_DARK, 1u);
}

/**
 * @brief 绘制阈值页单行。
 */
static void app_display_draw_threshold_row(
    const app_control_threshold_t *threshold, app_threshold_item_t item,
    uint8_t selected, uint8_t edit_mode) {
  uint16_t y = app_threshold_item_y(item);
  uint16_t fg = APP_DISPLAY_FG_COLOR;

  if (selected != 0u) {
    fg = (edit_mode != 0u) ? APP_DISPLAY_WARN_COLOR : APP_DISPLAY_TITLE_COLOR;
  }

  st7735_fill_rect(0u, y, ST7735_WIDTH, APP_DISPLAY_THRESHOLD_ROW_H,
                   APP_DISPLAY_BG_COLOR);
  if (selected != 0u) {
    st7735_fill_rect(4u, (uint16_t)(y + 2u), 6u, 8u, fg);
  }

  st7735_draw_string(APP_DISPLAY_THRESHOLD_LABEL_X, y,
                     app_threshold_item_label(item), fg, APP_DISPLAY_BG_COLOR,
                     1u);
  st7735_draw_u32(APP_DISPLAY_THRESHOLD_VALUE_X, y,
                  app_threshold_item_value(threshold, item), fg,
                  APP_DISPLAY_BG_COLOR, 1u);
  st7735_draw_string(APP_DISPLAY_THRESHOLD_UNIT_X, y,
                     app_threshold_item_unit(item), APP_DISPLAY_FG_COLOR,
                     APP_DISPLAY_BG_COLOR, 1u);
}

/**
 * @brief 判断阈值页是否需要局部刷新。
 */
static uint8_t app_display_threshold_need_update(
    const app_threshold_display_cache_t *cache,
    const app_control_threshold_t *threshold,
    app_threshold_item_t selected_item, uint8_t edit_mode) {
  if ((cache == NULL) || (threshold == NULL) || (cache->initialized == 0u)) {
    return 1u;
  }

  if ((cache->selected_item != selected_item) ||
      (cache->edit_mode != edit_mode)) {
    return 1u;
  }

  return (uint8_t)(app_threshold_is_equal(&cache->threshold, threshold) == 0u);
}

/**
 * @brief 按变化刷新 LCD 阈值页。
 */
static void app_display_update_threshold_page(
    app_threshold_display_cache_t *cache,
    const app_control_threshold_t *threshold,
    app_threshold_item_t selected_item, uint8_t edit_mode) {
  app_threshold_item_t item;

  if ((cache == NULL) || (threshold == NULL)) {
    return;
  }

  if (app_display_threshold_need_update(cache, threshold, selected_item,
                                        edit_mode) == 0u) {
    return;
  }

  for (item = APP_THRESHOLD_ITEM_SOIL; item < APP_THRESHOLD_ITEM_COUNT;
       item = (app_threshold_item_t)(item + 1)) {
    app_display_draw_threshold_row(
        threshold, item, (uint8_t)(item == selected_item), edit_mode);
  }

  st7735_fill_rect(0u, 136u, ST7735_WIDTH, APP_DISPLAY_THRESHOLD_ROW_H,
                   APP_DISPLAY_BG_COLOR);
  st7735_draw_string(4u, 136u, "MODE", APP_DISPLAY_FG_COLOR,
                     APP_DISPLAY_BG_COLOR, 1u);
  st7735_draw_string(54u, 136u, (edit_mode != 0u) ? "EDIT" : "SEL",
                     (edit_mode != 0u) ? APP_DISPLAY_WARN_COLOR
                                       : APP_DISPLAY_OK_COLOR,
                     APP_DISPLAY_BG_COLOR, 1u);

  cache->threshold = *threshold;
  cache->selected_item = selected_item;
  cache->edit_mode = edit_mode;
  cache->initialized = 1u;
}

/**
 * @brief 扫描单个按键并返回按下边沿。
 */
static uint8_t app_key_scan_one(app_key_state_t *state, bsp_gpio_key_t key,
                                uint8_t *repeat_event) {
  uint8_t raw_pressed;
  uint8_t raw_changed = 0u;

  if ((state == NULL) || (repeat_event == NULL)) {
    return 0u;
  }

  *repeat_event = 0u;
  raw_pressed = bsp_gpio_key_is_pressed(key);
  if (raw_pressed == state->last_raw_pressed) {
    if (state->debounce_ticks < 255u) {
      state->debounce_ticks++;
    }
  } else {
    state->last_raw_pressed = raw_pressed;
    state->debounce_ticks = 0u;
    raw_changed = 1u;
  }

  if ((state->debounce_ticks >= APP_DISPLAY_KEY_DEBOUNCE_TICKS) &&
      (raw_pressed != state->stable_pressed)) {
    state->stable_pressed = raw_pressed;
    state->hold_ticks = 0u;
    state->repeat_ticks = 0u;
    if (raw_pressed != 0u) {
      return 1u;
    }
  }

  if ((raw_changed == 0u) && (state->stable_pressed != 0u)) {
    if (state->hold_ticks < 255u) {
      state->hold_ticks++;
    }

    if (state->hold_ticks == APP_DISPLAY_KEY_REPEAT_START_TICKS) {
      *repeat_event = 1u;
    } else if (state->hold_ticks > APP_DISPLAY_KEY_REPEAT_START_TICKS) {
      if (state->repeat_ticks < 255u) {
        state->repeat_ticks++;
      }

      if (state->repeat_ticks >= APP_DISPLAY_KEY_REPEAT_INTERVAL_TICKS) {
        state->repeat_ticks = 0u;
        *repeat_event = 1u;
      }
    }
  }

  return 0u;
}

/**
 * @brief 扫描全部按键。
 */
static void app_key_scan_all(app_display_context_t *context,
                             app_key_events_t *events) {
  uint8_t i;

  if ((context == NULL) || (events == NULL)) {
    return;
  }

  for (i = 0u; i < (uint8_t)BSP_GPIO_KEY_COUNT; i++) {
    events->pressed[i] =
        app_key_scan_one(&context->key_state[i], (bsp_gpio_key_t)i,
                         &events->repeated[i]);
  }
}

/**
 * @brief 进入状态页。
 */
static void app_display_enter_status_page(app_display_context_t *context) {
  if (context == NULL) {
    return;
  }

  context->page = APP_DISPLAY_PAGE_STATUS;
  context->edit_mode = 0u;
  context->page_dirty = 1u;
  context->status_cache.initialized = 0u;
  app_debug_stage("UI page STATUS");
}

/**
 * @brief 进入阈值页浏览模式。
 */
static void app_display_enter_threshold_page(app_display_context_t *context) {
  if (context == NULL) {
    return;
  }

  context->page = APP_DISPLAY_PAGE_THRESHOLD;
  context->selected_item = APP_THRESHOLD_ITEM_SOIL;
  context->edit_mode = 0u;
  context->draft_threshold = g_app_state.threshold;
  context->page_dirty = 1u;
  context->threshold_dirty = 1u;
  context->threshold_cache.initialized = 0u;
  app_debug_stage("UI page LIMIT");
}

/**
 * @brief 选择上一项阈值。
 */
static void app_display_select_prev_threshold(app_display_context_t *context) {
  if (context == NULL) {
    return;
  }

  if (context->selected_item == APP_THRESHOLD_ITEM_SOIL) {
    context->selected_item = (app_threshold_item_t)(APP_THRESHOLD_ITEM_COUNT - 1);
  } else {
    context->selected_item =
        (app_threshold_item_t)(context->selected_item - 1);
  }
  context->threshold_dirty = 1u;
}

/**
 * @brief 选择下一项阈值。
 */
static void app_display_select_next_threshold(app_display_context_t *context) {
  if (context == NULL) {
    return;
  }

  context->selected_item = (app_threshold_item_t)(context->selected_item + 1);
  if (context->selected_item >= APP_THRESHOLD_ITEM_COUNT) {
    context->selected_item = APP_THRESHOLD_ITEM_SOIL;
  }
  context->threshold_dirty = 1u;
}

/**
 * @brief 增减当前选中的阈值草稿。
 */
static void app_display_adjust_selected_threshold(app_display_context_t *context,
                                                  uint8_t increase) {
  if (context == NULL) {
    return;
  }

  switch (context->selected_item) {
  case APP_THRESHOLD_ITEM_SOIL:
    if (increase != 0u) {
      context->draft_threshold.soil_dry_pct = app_u8_saturating_add(
          context->draft_threshold.soil_dry_pct, APP_THRESHOLD_SOIL_STEP_PCT,
          APP_THRESHOLD_SOIL_MAX_PCT);
    } else {
      context->draft_threshold.soil_dry_pct = app_u8_saturating_sub(
          context->draft_threshold.soil_dry_pct, APP_THRESHOLD_SOIL_STEP_PCT);
    }
    break;

  case APP_THRESHOLD_ITEM_TEMP:
    if (increase != 0u) {
      context->draft_threshold.temp_high_c = app_u8_saturating_add(
          context->draft_threshold.temp_high_c, APP_THRESHOLD_TEMP_STEP_C,
          APP_THRESHOLD_TEMP_MAX_C);
    } else {
      context->draft_threshold.temp_high_c = app_u8_saturating_sub(
          context->draft_threshold.temp_high_c, APP_THRESHOLD_TEMP_STEP_C);
    }
    break;

  case APP_THRESHOLD_ITEM_LIGHT:
    if (increase != 0u) {
      context->draft_threshold.light_dark_lux = app_u16_saturating_add(
          context->draft_threshold.light_dark_lux,
          APP_THRESHOLD_LIGHT_STEP_LUX, APP_THRESHOLD_LIGHT_MAX_LUX);
    } else {
      context->draft_threshold.light_dark_lux = app_u16_saturating_sub(
          context->draft_threshold.light_dark_lux,
          APP_THRESHOLD_LIGHT_STEP_LUX);
    }
    break;

  default:
    break;
  }

  context->threshold_dirty = 1u;
}

/**
 * @brief 保存阈值草稿并退出编辑模式。
 */
static void app_display_save_threshold(app_display_context_t *context) {
  if (context == NULL) {
    return;
  }

  if (app_threshold_is_valid(&context->draft_threshold) != 0u) {
    g_app_state.threshold = context->draft_threshold;
    app_display_debug_threshold_saved(&g_app_state.threshold);
  } else {
    context->draft_threshold = g_app_state.threshold;
    g_app_state.error_count++;
    app_debug_stage("UI threshold invalid");
  }

  context->edit_mode = 0u;
  context->threshold_dirty = 1u;
}

/**
 * @brief 取消阈值编辑并丢弃草稿。
 */
static void app_display_cancel_threshold_edit(app_display_context_t *context) {
  if (context == NULL) {
    return;
  }

  context->draft_threshold = g_app_state.threshold;
  context->edit_mode = 0u;
  context->threshold_dirty = 1u;
  app_debug_stage("UI edit cancel");
}

/**
 * @brief 在浏览模式下同步远程下发后的最新阈值。
 */
static void app_display_sync_threshold_if_needed(
    app_display_context_t *context) {
  if ((context == NULL) || (context->edit_mode != 0u)) {
    return;
  }

  if (app_threshold_is_equal(&context->draft_threshold,
                             &g_app_state.threshold) == 0u) {
    context->draft_threshold = g_app_state.threshold;
    context->threshold_dirty = 1u;
  }
}

/**
 * @brief 根据按键事件推进 LCD UI 状态机。
 */
static void app_display_handle_key_events(app_display_context_t *context,
                                          const app_key_events_t *events) {
  if ((context == NULL) || (events == NULL)) {
    return;
  }

  if ((events->pressed[BSP_GPIO_KEY_1] != 0u) &&
      (context->edit_mode == 0u)) {
    if (context->page == APP_DISPLAY_PAGE_STATUS) {
      app_display_enter_threshold_page(context);
    } else {
      app_display_enter_status_page(context);
    }
    return;
  }

  if (context->page != APP_DISPLAY_PAGE_THRESHOLD) {
    return;
  }

  if (context->edit_mode != 0u) {
    if ((events->pressed[BSP_GPIO_KEY_4] != 0u) ||
        (events->repeated[BSP_GPIO_KEY_4] != 0u)) {
      app_display_adjust_selected_threshold(context, 0u);
    }
    if ((events->pressed[BSP_GPIO_KEY_3] != 0u) ||
        (events->repeated[BSP_GPIO_KEY_3] != 0u)) {
      app_display_adjust_selected_threshold(context, 1u);
    }
    if (events->pressed[BSP_GPIO_KEY_2] != 0u) {
      app_display_save_threshold(context);
    }
    if (events->pressed[BSP_GPIO_KEY_5] != 0u) {
      app_display_cancel_threshold_edit(context);
    }
    return;
  }

  if (events->pressed[BSP_GPIO_KEY_4] != 0u) {
    app_display_select_prev_threshold(context);
  }
  if (events->pressed[BSP_GPIO_KEY_3] != 0u) {
    app_display_select_next_threshold(context);
  }
  if (events->pressed[BSP_GPIO_KEY_5] != 0u) {
    context->draft_threshold = g_app_state.threshold;
    context->edit_mode = 1u;
    context->threshold_dirty = 1u;
    app_debug_stage("UI edit LIMIT");
  }
}

void app_display_task(void *argument) {
  app_display_context_t context = {0};
  uint8_t display_ready = 0u;
  app_status_t status;

  (void)argument;

  app_debug_stage("DisplayTask start");

  context.page = APP_DISPLAY_PAGE_STATUS;
  context.page_dirty = 1u;
  context.draft_threshold = g_app_state.threshold;

  status = st7735_init();
  app_debug_init_status("lcd", status);
  if (status != APP_STATUS_OK) {
    g_app_state.error_count++;
  } else {
    display_ready = 1u;
  }

  for (;;) {
    if (display_ready != 0u) {
      app_key_events_t key_events = {0};
      uint32_t now_tick = osKernelGetTickCount();

      app_key_scan_all(&context, &key_events);
      app_display_handle_key_events(&context, &key_events);

      if (context.page_dirty != 0u) {
        if (context.page == APP_DISPLAY_PAGE_STATUS) {
          app_display_draw_status_page();
          context.status_cache.initialized = 0u;
          context.last_status_refresh_tick = now_tick;
        } else {
          app_display_draw_threshold_page();
          context.threshold_cache.initialized = 0u;
        }
        context.page_dirty = 0u;
      }

      if (context.page == APP_DISPLAY_PAGE_STATUS) {
        if ((context.status_cache.initialized == 0u) ||
            ((now_tick - context.last_status_refresh_tick) >=
             APP_DISPLAY_STATUS_REFRESH_MS)) {
          app_display_update_status_page(&context.status_cache);
          context.last_status_refresh_tick = now_tick;
        }
      } else {
        app_display_sync_threshold_if_needed(&context);
        if ((context.threshold_dirty != 0u) ||
            (context.threshold_cache.initialized == 0u)) {
          app_display_update_threshold_page(&context.threshold_cache,
                                            &context.draft_threshold,
                                            context.selected_item,
                                            context.edit_mode);
          context.threshold_dirty = 0u;
        }
      }
    }
    osDelay(APP_DISPLAY_KEY_SCAN_MS);
  }
}
