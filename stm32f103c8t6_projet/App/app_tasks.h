#ifndef APP_TASKS_H
#define APP_TASKS_H

#include "app_error.h"
#include "app_types.h"

#ifdef __cplusplus
extern "C" {
#endif
 
void app_display_task(void *argument);
void app_sensor_task(void *argument);
void app_control_task(void *argument);
void app_lora_task(void *argument);

#ifdef __cplusplus
}
#endif

#endif /* APP_TASKS_H */
