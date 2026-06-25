#include "bsp_time.h"

#include "stm32f1xx_hal.h"

static uint8_t s_time_initialized;
static uint32_t s_cycles_per_us;

app_status_t bsp_time_init(void) {
  if (s_time_initialized != 0u) {
    return APP_STATUS_OK;
  }

  if (SystemCoreClock < 1000000u) {
    return APP_STATUS_NOT_READY;
  }

  s_cycles_per_us = SystemCoreClock / 1000000u;
  if (s_cycles_per_us == 0u) {
    return APP_STATUS_NOT_READY;
  }

  /* 使能 DWT 计数器，用于微秒级忙等延时 */
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0u;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  s_time_initialized = 1u;
  return APP_STATUS_OK;
}

uint32_t bsp_time_get_ms(void) { return HAL_GetTick(); }

void bsp_time_delay_ms(uint32_t ms) { HAL_Delay(ms); }

void bsp_time_delay_us(uint32_t us) {
  uint32_t start;
  uint32_t wait_cycles;
  uint32_t max_us_per_round;

  if (us == 0u) {
    return;
  }

  if (bsp_time_init() != APP_STATUS_OK) {
    return;
  }

  max_us_per_round = 0xFFFFFFFFu / s_cycles_per_us;

  while (us > 0u) {
    uint32_t current_us = (us > max_us_per_round) ? max_us_per_round : us;
    wait_cycles = current_us * s_cycles_per_us;
    start = DWT->CYCCNT;

    while ((uint32_t)(DWT->CYCCNT - start) < wait_cycles) {
      /* 忙等短时序 */
    }

    us -= current_us;
  }
}
