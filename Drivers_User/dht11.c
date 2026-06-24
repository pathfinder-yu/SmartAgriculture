#include "dht11.h"

#include "bsp_time.h"
#include "main.h"

#define DHT11_RESPONSE_TIMEOUT_US 120u
#define DHT11_BIT_TIMEOUT_US 100u
#define DHT11_START_LOW_MS 20u
#define DHT11_START_RELEASE_US 30u
#define DHT11_BIT_SAMPLE_US 40u
#define DHT11_FRAME_BYTES 5u

static GPIO_PinState dht11_read_pin(void) {
  return HAL_GPIO_ReadPin(DHT11_GPIO_Port, DHT11_Pin);
}

static void dht11_drive_low(void) {
  HAL_GPIO_WritePin(DHT11_GPIO_Port, DHT11_Pin, GPIO_PIN_RESET);
}

static void dht11_release_bus(void) {
  HAL_GPIO_WritePin(DHT11_GPIO_Port, DHT11_Pin, GPIO_PIN_SET);
}

/**
 * @brief 等待指定电平结束。
 *
 * @param level 当前正在等待结束的电平。
 * @param timeout_us 超时时间，单位：微秒。
 * @return APP_STATUS_OK 表示电平已变化。
 */
static app_status_t dht11_wait_while(GPIO_PinState level, uint32_t timeout_us) {
  while (dht11_read_pin() == level) {
    if (timeout_us == 0u) {
      return APP_STATUS_TIMEOUT;
    }
    timeout_us--;
    bsp_time_delay_us(1u);
  }

  return APP_STATUS_OK;
}

/**
 * @brief 发送 DHT11 起始信号。
 */
static void dht11_send_start(void) {
  dht11_drive_low();
  bsp_time_delay_ms(DHT11_START_LOW_MS);
  dht11_release_bus();
  bsp_time_delay_us(DHT11_START_RELEASE_US);
}

/**
 * @brief 等待 DHT11 响应信号。
 *
 * @return APP_STATUS_OK 表示响应时序正常。
 */
static app_status_t dht11_wait_response(void) {
  app_status_t status;

  status = dht11_wait_while(GPIO_PIN_SET, DHT11_RESPONSE_TIMEOUT_US);
  if (status != APP_STATUS_OK) {
    return status;
  }

  status = dht11_wait_while(GPIO_PIN_RESET, DHT11_RESPONSE_TIMEOUT_US);
  if (status != APP_STATUS_OK) {
    return status;
  }

  return dht11_wait_while(GPIO_PIN_SET, DHT11_RESPONSE_TIMEOUT_US);
}

/**
 * @brief 读取 DHT11 单个 bit。
 *
 * @param bit 输出 bit 值，0 或 1。
 * @return APP_STATUS_OK 表示读取成功。
 */
static app_status_t dht11_read_bit(uint8_t *bit) {
  app_status_t status;

  status = dht11_wait_while(GPIO_PIN_RESET, DHT11_BIT_TIMEOUT_US);
  if (status != APP_STATUS_OK) {
    return status;
  }

  bsp_time_delay_us(DHT11_BIT_SAMPLE_US);

  if (dht11_read_pin() == GPIO_PIN_SET) {
    *bit = 1u;
    status = dht11_wait_while(GPIO_PIN_SET, DHT11_BIT_TIMEOUT_US);
    if (status != APP_STATUS_OK) {
      return status;
    }
  } else {
    *bit = 0u;
  }

  return APP_STATUS_OK;
}

/**
 * @brief 读取 DHT11 单字节。
 *
 * @param value 输出字节。
 * @return APP_STATUS_OK 表示读取成功。
 */
static app_status_t dht11_read_byte(uint8_t *value) {
  uint8_t i;
  uint8_t bit = 0u;
  uint8_t result = 0u;

  for (i = 0u; i < 8u; i++) {
    app_status_t status = dht11_read_bit(&bit);
    if (status != APP_STATUS_OK) {
      return status;
    }

    result = (uint8_t)((result << 1u) | bit);
  }

  *value = result;
  return APP_STATUS_OK;
}

app_status_t dht11_init(void) {
  if (bsp_time_init() != APP_STATUS_OK) {
    return APP_STATUS_NOT_READY;
  }

  dht11_release_bus();
  bsp_time_delay_ms(1000u);

  return APP_STATUS_OK;
}

app_status_t dht11_read(dht11_data_t *data) {
  uint8_t i;
  uint8_t buffer[DHT11_FRAME_BYTES] = {0};
  uint8_t checksum;
  app_status_t status;

  if (data == 0) {
    return APP_STATUS_INVALID_ARG;
  }

  if (bsp_time_init() != APP_STATUS_OK) {
    return APP_STATUS_NOT_READY;
  }

  dht11_send_start();

  status = dht11_wait_response();
  if (status != APP_STATUS_OK) {
    dht11_release_bus();
    return status;
  }

  for (i = 0u; i < DHT11_FRAME_BYTES; i++) {
    status = dht11_read_byte(&buffer[i]);
    if (status != APP_STATUS_OK) {
      dht11_release_bus();
      return status;
    }
  }

  dht11_release_bus();

  checksum = (uint8_t)(buffer[0] + buffer[1] + buffer[2] + buffer[3]);
  if (checksum != buffer[4]) {
    return APP_STATUS_CHECKSUM_ERROR;
  }

  data->humidity_pct = buffer[0];
  data->temperature_c = buffer[2];

  return APP_STATUS_OK;
}
