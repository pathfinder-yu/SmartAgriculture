#include "app_tasks.h"

#include "cmsis_os.h"

static app_system_state_t g_app_state = {
    .threshold =
        {
            .soil_dry_pct = APP_DEFAULT_SOIL_DRY_THRESHOLD_PCT,
            .temp_high_c = APP_DEFAULT_TEMP_HIGH_THRESHOLD_C,
            .light_dark_lux = APP_DEFAULT_LIGHT_DARK_THRESHOLD_LUX,
        },
};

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
  (void)argument;

  for (;;) {
    /*
     * Next stage:
     * - read DHT11, soil ADC, BH1750, and CCS811 through driver APIs
     * - update valid_flags per sensor instead of trusting stale data
     * - publish the latest snapshot for control/display/lora tasks
     */
    g_app_state.sensor.timestamp_ms = osKernelGetTickCount();
    osDelay(1000);
  }
}

void app_control_task(void *argument) {
  (void)argument;

  for (;;) {
    /*
     * Next stage:
     * - apply threshold + hysteresis rules
     * - drive pump/fan/light only through BSP GPIO APIs
     * - use safe defaults when sensor data is invalid
     */
    osDelay(200);
  }
}

void app_lora_task(void *argument) {
  (void)argument;

  for (;;) {
    /*
     * Next stage:
     * - start USART2 receive-to-idle DMA in the LoRa BSP
     * - parse frames in task context, not in UART callbacks
     * - send periodic sensor reports and apply threshold commands
     */
    osDelay(100);
  }
}
