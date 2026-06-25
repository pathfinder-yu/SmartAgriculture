#include "bsp_adc.h"

#include "adc.h"

static uint8_t s_adc_calibrated;

app_status_t bsp_adc_init(void) {
  if (s_adc_calibrated != 0u) {
    return APP_STATUS_OK;
  }

  if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK) {
    return APP_STATUS_IO_ERROR;
  }

  s_adc_calibrated = 1u;
  return APP_STATUS_OK;
}

app_status_t bsp_adc_read_raw(bsp_adc_channel_t channel, uint16_t *raw,
                              uint32_t timeout_ms) {
  HAL_StatusTypeDef status;

  if ((channel >= BSP_ADC_CHANNEL_COUNT) || (raw == 0)) {
    return APP_STATUS_INVALID_ARG;
  }

  if (bsp_adc_init() != APP_STATUS_OK) {
    return APP_STATUS_IO_ERROR;
  }

  status = HAL_ADC_Start(&hadc1);
  if (status != HAL_OK) {
    return APP_STATUS_IO_ERROR;
  }

  status = HAL_ADC_PollForConversion(&hadc1, timeout_ms);
  if (status != HAL_OK) {
    (void)HAL_ADC_Stop(&hadc1);
    return (status == HAL_TIMEOUT) ? APP_STATUS_TIMEOUT : APP_STATUS_IO_ERROR;
  }

  *raw = (uint16_t)HAL_ADC_GetValue(&hadc1);
  (void)HAL_ADC_Stop(&hadc1);

  return APP_STATUS_OK;
}

app_status_t bsp_adc_read_average(bsp_adc_channel_t channel, uint8_t samples,
                                  uint16_t *raw_avg, uint32_t timeout_ms) {
  uint8_t i;
  uint32_t sum = 0u;
  uint16_t raw = 0u;

  if ((samples == 0u) || (raw_avg == 0)) {
    return APP_STATUS_INVALID_ARG;
  }

  for (i = 0u; i < samples; i++) {
    app_status_t status = bsp_adc_read_raw(channel, &raw, timeout_ms);
    if (status != APP_STATUS_OK) {
      return status;
    }

    sum += raw;
  }

  *raw_avg = (uint16_t)(sum / samples);
  return APP_STATUS_OK;
}
