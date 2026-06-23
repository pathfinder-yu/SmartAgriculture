#ifndef APP_TYPES_H
#define APP_TYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define APP_SENSOR_VALID_TEMPERATURE (1u << 0)
#define APP_SENSOR_VALID_HUMIDITY (1u << 1)
#define APP_SENSOR_VALID_SOIL (1u << 2)
#define APP_SENSOR_VALID_LIGHT (1u << 3)
#define APP_SENSOR_VALID_ECO2 (1u << 4)
#define APP_SENSOR_VALID_TVOC (1u << 5)

#define APP_DEFAULT_SOIL_DRY_THRESHOLD_PCT 30u
#define APP_DEFAULT_TEMP_HIGH_THRESHOLD_C 30u
#define APP_DEFAULT_LIGHT_DARK_THRESHOLD_LUX 75u

typedef struct {
  uint8_t temperature_c;
  uint8_t humidity_pct;
  uint8_t soil_moisture_pct;
  uint16_t light_lux;
  uint16_t eco2_ppm;
  uint16_t tvoc_ppb;
  uint16_t valid_flags;
  uint32_t timestamp_ms;
} app_sensor_data_t;

typedef struct {
  uint8_t soil_dry_pct;
  uint8_t temp_high_c;
  uint16_t light_dark_lux;
} app_control_threshold_t;

typedef struct {
  uint8_t pump_on;
  uint8_t fan_on;
  uint8_t light_on;
} app_actuator_state_t;

typedef struct {
  app_sensor_data_t sensor;
  app_control_threshold_t threshold;
  app_actuator_state_t actuator;
  uint32_t error_count;
} app_system_state_t;

#ifdef __cplusplus
}
#endif

#endif /* APP_TYPES_H */
