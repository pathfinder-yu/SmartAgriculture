#include "app_tasks.h"

#include "app_context.h"
#include "bsp_gpio.h"
#include "cmsis_os.h"

#define APP_CONTROL_SOIL_HYSTERESIS_PCT 5u
#define APP_CONTROL_TEMP_HYSTERESIS_C 2u
#define APP_CONTROL_LIGHT_HYSTERESIS_LUX 50u

void app_control_task(void *argument) {
  /* 各执行器的关闭阈值，和开启阈值拉开一定距离形成滞回，避免临界点频繁开关。 */
  uint8_t soil_off_threshold;
  uint8_t temp_off_threshold;
  uint16_t light_off_threshold;

  (void)argument;

  app_debug_stage("ControlTask start");

  bsp_gpio_init_safe_state(); // 初始化时全关，避免上电瞬间误动作。

  for (;;) {
    /* 根据用户设定阈值计算关闭阈值，并使用饱和运算防止加减法溢出。 */
    soil_off_threshold = app_u8_saturating_add(
        g_app_state.threshold.soil_dry_pct, APP_CONTROL_SOIL_HYSTERESIS_PCT,
        100u);
    temp_off_threshold = app_u8_saturating_sub(
        g_app_state.threshold.temp_high_c, APP_CONTROL_TEMP_HYSTERESIS_C);
    light_off_threshold = app_u16_saturating_add(
        g_app_state.threshold.light_dark_lux,
        APP_CONTROL_LIGHT_HYSTERESIS_LUX, 65535u);

    /* 土壤湿度无效时关闭水泵；湿度低于干燥阈值时开泵，高于关闭阈值时关泵。 */
    if ((g_app_state.sensor.valid_flags & APP_SENSOR_VALID_SOIL) == 0u) {
      g_app_state.actuator.pump_on = 0u;
    } else if ((g_app_state.sensor.soil_moisture_pct <
                g_app_state.threshold.soil_dry_pct) &&
               (g_app_state.sensor.soil_moisture_pct > 0u)) {
      g_app_state.actuator.pump_on = 1u;
    } else if (g_app_state.sensor.soil_moisture_pct > soil_off_threshold) {
      g_app_state.actuator.pump_on = 0u;
    }

    /* 温度无效时关闭风扇；温度高于高温阈值时开风扇，低于关闭阈值时关风扇。 */
    if ((g_app_state.sensor.valid_flags & APP_SENSOR_VALID_TEMPERATURE) == 0u) {
      g_app_state.actuator.fan_on = 0u;
    } else if (g_app_state.sensor.temperature_c >
               g_app_state.threshold.temp_high_c) {
      g_app_state.actuator.fan_on = 1u;
    } else if (g_app_state.sensor.temperature_c < temp_off_threshold) {
      g_app_state.actuator.fan_on = 0u;
    }

    /* 光照无效时关闭补光灯；光照低于黑暗阈值时开灯，高于关闭阈值时关灯。 */
    if ((g_app_state.sensor.valid_flags & APP_SENSOR_VALID_LIGHT) == 0u) {
      g_app_state.actuator.light_on = 0u;
    } else if (g_app_state.sensor.light_lux <
               g_app_state.threshold.light_dark_lux) {
      g_app_state.actuator.light_on = 1u;
    } else if (g_app_state.sensor.light_lux > light_off_threshold) {
      g_app_state.actuator.light_on = 0u;
    }

    /* 将计算出的执行器状态真正写到 GPIO 输出引脚。 */
    (void)bsp_gpio_output_write(BSP_GPIO_OUTPUT_PUMP,
                                g_app_state.actuator.pump_on);
    (void)bsp_gpio_output_write(BSP_GPIO_OUTPUT_FAN,
                                g_app_state.actuator.fan_on);
    (void)bsp_gpio_output_write(BSP_GPIO_OUTPUT_LIGHT,
                                g_app_state.actuator.light_on);

    /* 控制任务每 200 ms 刷新一次。 */
    osDelay(200);
  }
}
