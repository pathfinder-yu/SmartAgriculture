#ifndef APP_TYPES_H
#define APP_TYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 传感器有效位：用于标记本次快照中哪些数据是真实更新成功的 */
#define APP_SENSOR_VALID_TEMPERATURE (1u << 0)
#define APP_SENSOR_VALID_HUMIDITY (1u << 1)
#define APP_SENSOR_VALID_SOIL (1u << 2)
#define APP_SENSOR_VALID_LIGHT (1u << 3)
#define APP_SENSOR_VALID_ECO2 (1u << 4)
#define APP_SENSOR_VALID_TVOC (1u << 5)

/* 默认控制阈值：上电后未收到远程配置时使用 */
#define APP_DEFAULT_SOIL_DRY_THRESHOLD_PCT 20u
#define APP_DEFAULT_TEMP_HIGH_THRESHOLD_C 30u
#define APP_DEFAULT_LIGHT_DARK_THRESHOLD_LUX 50u

/* 传感器数据快照：由 SensorTask 周期更新，其他任务只使用这份统一数据模型 */
typedef struct {
  uint8_t temperature_c;      /* 空气温度，单位：摄氏度 */
  uint8_t humidity_pct;       /* 空气湿度，单位：百分比 */
  uint8_t soil_moisture_pct;  /* 土壤湿度，单位：百分比 */
  uint16_t light_lux;         /* 光照强度，单位：Lux */
  uint16_t eco2_ppm;          /* CCS811 eCO2 数据，单位：ppm */
  uint16_t tvoc_ppb;          /* CCS811 TVOC 数据，单位：ppb */
  uint16_t valid_flags;       /* 数据有效位，参考 APP_SENSOR_VALID_xxx */
  uint32_t timestamp_ms;      /* 快照更新时间，单位：毫秒 tick */
} app_sensor_data_t;

/* 控制阈值：可使用默认值，也可由 LoRa 远程下发更新 */
typedef struct {
  uint8_t soil_dry_pct;      /* 土壤湿度低于该值时允许启动水泵 */
  uint8_t temp_high_c;       /* 空气温度高于该值时允许启动风扇 */
  uint16_t light_dark_lux;   /* 光照低于该值时允许启动补光灯 */
} app_control_threshold_t;

/* 执行器状态：保存软件认为的输出状态，便于显示和通信上报 */
typedef struct {
  uint8_t pump_on;   /* 水泵状态：0 关闭，1 打开 */
  uint8_t fan_on;    /* 风扇状态：0 关闭，1 打开 */
  uint8_t light_on;  /* 补光灯状态：0 关闭，1 打开 */
} app_actuator_state_t;

/* 系统状态：应用层共享的核心状态集合，后续可用互斥锁或队列保护访问 */
typedef struct {
  app_sensor_data_t sensor;               /* 最新传感器快照 */
  app_control_threshold_t threshold;      /* 当前控制阈值 */
  app_actuator_state_t actuator;          /* 当前执行器状态 */
  uint32_t error_count;                   /* 系统累计错误计数 */
} app_system_state_t;

#ifdef __cplusplus
}
#endif

#endif /* APP_TYPES_H */
