#include "bsp_gpio.h"

#include "main.h"

typedef struct {
  GPIO_TypeDef *port;
  uint16_t pin;
  GPIO_PinState active_state;
} bsp_gpio_output_map_t;

typedef struct {
  GPIO_TypeDef *port;
  uint16_t pin;
} bsp_gpio_key_map_t;

/* 输出通道映射：当前板子执行器均为高电平有效 */
static const bsp_gpio_output_map_t s_output_map[BSP_GPIO_OUTPUT_COUNT] = {
    [BSP_GPIO_OUTPUT_BEEP] = {BEEP_GPIO_Port, BEEP_Pin, GPIO_PIN_SET},
    [BSP_GPIO_OUTPUT_FAN] = {FAN_GPIO_Port, FAN_Pin, GPIO_PIN_SET},
    [BSP_GPIO_OUTPUT_PUMP] = {PUMP_GPIO_Port, PUMP_Pin, GPIO_PIN_SET},
    [BSP_GPIO_OUTPUT_LIGHT] = {LED_GPIO_Port, LED_Pin, GPIO_PIN_SET},
    [BSP_GPIO_OUTPUT_LCD_BACKLIGHT] = {LCD_BL_GPIO_Port, LCD_BL_Pin,
                                       GPIO_PIN_SET},
};

/* 按键通道映射：CubeMX 已配置为上拉输入 */
static const bsp_gpio_key_map_t s_key_map[BSP_GPIO_KEY_COUNT] = {
    [BSP_GPIO_KEY_1] = {KEY1_GPIO_Port, KEY1_Pin},
    [BSP_GPIO_KEY_2] = {KEY2_GPIO_Port, KEY2_Pin},
    [BSP_GPIO_KEY_3] = {KEY3_GPIO_Port, KEY3_Pin},
    [BSP_GPIO_KEY_4] = {KEY4_GPIO_Port, KEY4_Pin},
    [BSP_GPIO_KEY_5] = {KEY5_GPIO_Port, KEY5_Pin},
};

static GPIO_PinState bsp_gpio_inactive_state(GPIO_PinState active_state) {
  return (active_state == GPIO_PIN_SET) ? GPIO_PIN_RESET : GPIO_PIN_SET;
}

void bsp_gpio_init_safe_state(void) {
  (void)bsp_gpio_output_write(BSP_GPIO_OUTPUT_BEEP, 0u);
  (void)bsp_gpio_output_write(BSP_GPIO_OUTPUT_FAN, 0u);
  (void)bsp_gpio_output_write(BSP_GPIO_OUTPUT_PUMP, 0u);
  (void)bsp_gpio_output_write(BSP_GPIO_OUTPUT_LIGHT, 0u);
  (void)bsp_gpio_output_write(BSP_GPIO_OUTPUT_LCD_BACKLIGHT, 0u);
}

app_status_t bsp_gpio_output_write(bsp_gpio_output_t output, uint8_t on) {
  const bsp_gpio_output_map_t *item;
  GPIO_PinState state;

  if (output >= BSP_GPIO_OUTPUT_COUNT) {
    return APP_STATUS_INVALID_ARG;
  }

  item = &s_output_map[output];
  state = (on != 0u) ? item->active_state
                     : bsp_gpio_inactive_state(item->active_state);

  HAL_GPIO_WritePin(item->port, item->pin, state);
  return APP_STATUS_OK;
}

uint8_t bsp_gpio_key_is_pressed(bsp_gpio_key_t key) {
  const bsp_gpio_key_map_t *item;

  if (key >= BSP_GPIO_KEY_COUNT) {
    return 0u;
  }

  item = &s_key_map[key];

  return (HAL_GPIO_ReadPin(item->port, item->pin) == GPIO_PIN_RESET) ? 1u : 0u;
}

app_status_t bsp_gpio_ccs811_wake(uint8_t awake) {
  GPIO_PinState state = (awake != 0u) ? GPIO_PIN_RESET : GPIO_PIN_SET;

  HAL_GPIO_WritePin(CCS_WAKE_GPIO_Port, CCS_WAKE_Pin, state);
  return APP_STATUS_OK;
}
