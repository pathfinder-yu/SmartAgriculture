#include "bsp_soft_i2c.h"

#include "bsp_time.h"
#include "main.h"

#include <stddef.h>

#define BSP_SOFT_I2C_DELAY_US 5u
#define BSP_SOFT_I2C_SCL_TIMEOUT_US 100u

#define BSP_SOFT_I2C_WRITE 0u
#define BSP_SOFT_I2C_READ 1u

typedef struct {
  GPIO_TypeDef *sda_port;
  uint16_t sda_pin;
  GPIO_TypeDef *scl_port;
  uint16_t scl_pin;
} bsp_soft_i2c_pin_t;

static const bsp_soft_i2c_pin_t s_i2c_pins[BSP_SOFT_I2C_BUS_COUNT] = {
    [BSP_SOFT_I2C_BUS_BH1750] =
        {
            .sda_port = BH1750_SDA_GPIO_Port,
            .sda_pin = BH1750_SDA_Pin,
            .scl_port = BH1750_SCL_GPIO_Port,
            .scl_pin = BH1750_SCL_Pin,
        },
    [BSP_SOFT_I2C_BUS_CCS811] =
        {
            .sda_port = CCS_SDA_GPIO_Port,
            .sda_pin = CCS_SDA_Pin,
            .scl_port = CCS_SCL_GPIO_Port,
            .scl_pin = CCS_SCL_Pin,
        },
};

static const bsp_soft_i2c_pin_t *bsp_soft_i2c_get_pin(bsp_soft_i2c_bus_t bus) {
  if (bus >= BSP_SOFT_I2C_BUS_COUNT) {
    return NULL;
  }

  return &s_i2c_pins[bus];
}

static void bsp_soft_i2c_delay(void) {
  bsp_time_delay_us(BSP_SOFT_I2C_DELAY_US);
}

static void bsp_soft_i2c_sda_high(const bsp_soft_i2c_pin_t *pin) {
  HAL_GPIO_WritePin(pin->sda_port, pin->sda_pin, GPIO_PIN_SET);
}

static void bsp_soft_i2c_sda_low(const bsp_soft_i2c_pin_t *pin) {
  HAL_GPIO_WritePin(pin->sda_port, pin->sda_pin, GPIO_PIN_RESET);
}

static void bsp_soft_i2c_scl_high(const bsp_soft_i2c_pin_t *pin) {
  HAL_GPIO_WritePin(pin->scl_port, pin->scl_pin, GPIO_PIN_SET);
}

static void bsp_soft_i2c_scl_low(const bsp_soft_i2c_pin_t *pin) {
  HAL_GPIO_WritePin(pin->scl_port, pin->scl_pin, GPIO_PIN_RESET);
}

static GPIO_PinState bsp_soft_i2c_read_sda(const bsp_soft_i2c_pin_t *pin) {
  return HAL_GPIO_ReadPin(pin->sda_port, pin->sda_pin);
}

static GPIO_PinState bsp_soft_i2c_read_scl(const bsp_soft_i2c_pin_t *pin) {
  return HAL_GPIO_ReadPin(pin->scl_port, pin->scl_pin);
}

/**
 * @brief 等待 SCL 被释放为高电平。
 *
 * 软件 I2C 使用开漏输出，若从设备拉低 SCL，可在这里检测到超时。
 *
 * @param pin 总线引脚定义。
 * @return APP_STATUS_OK 表示 SCL 已为高电平。
 */
static app_status_t bsp_soft_i2c_wait_scl_high(
    const bsp_soft_i2c_pin_t *pin) {
  uint32_t timeout_us = BSP_SOFT_I2C_SCL_TIMEOUT_US;

  while (bsp_soft_i2c_read_scl(pin) == GPIO_PIN_RESET) {
    if (timeout_us == 0u) {
      return APP_STATUS_TIMEOUT;
    }
    timeout_us--;
    bsp_time_delay_us(1u);
  }

  return APP_STATUS_OK;
}

/**
 * @brief 拉高 SCL 并等待总线稳定。
 *
 * @param pin 总线引脚定义。
 * @return APP_STATUS_OK 表示 SCL 已成功拉高。
 */
static app_status_t bsp_soft_i2c_release_scl(const bsp_soft_i2c_pin_t *pin) {
  bsp_soft_i2c_scl_high(pin);
  if (bsp_soft_i2c_wait_scl_high(pin) != APP_STATUS_OK) {
    return APP_STATUS_TIMEOUT;
  }
  bsp_soft_i2c_delay();

  return APP_STATUS_OK;
}

/**
 * @brief 产生 I2C 起始信号。
 *
 * @param pin 总线引脚定义。
 * @return APP_STATUS_OK 表示起始信号成功。
 */
static app_status_t bsp_soft_i2c_start(const bsp_soft_i2c_pin_t *pin) {
  bsp_soft_i2c_sda_high(pin);
  bsp_soft_i2c_scl_high(pin);
  if (bsp_soft_i2c_wait_scl_high(pin) != APP_STATUS_OK) {
    return APP_STATUS_TIMEOUT;
  }
  bsp_soft_i2c_delay();
  bsp_soft_i2c_sda_low(pin);
  bsp_soft_i2c_delay();
  bsp_soft_i2c_scl_low(pin);
  bsp_soft_i2c_delay();

  return APP_STATUS_OK;
}

/**
 * @brief 产生 I2C 停止信号。
 *
 * @param pin 总线引脚定义。
 */
static void bsp_soft_i2c_stop(const bsp_soft_i2c_pin_t *pin) {
  bsp_soft_i2c_sda_low(pin);
  bsp_soft_i2c_delay();
  (void)bsp_soft_i2c_release_scl(pin);
  bsp_soft_i2c_sda_high(pin);
  bsp_soft_i2c_delay();
}

/**
 * @brief 发送 1 个字节并读取 ACK。
 *
 * @param pin 总线引脚定义。
 * @param value 待发送字节。
 * @return APP_STATUS_OK 表示收到 ACK。
 */
static app_status_t bsp_soft_i2c_write_byte(const bsp_soft_i2c_pin_t *pin,
                                            uint8_t value) {
  uint8_t i;
  GPIO_PinState ack;

  for (i = 0u; i < 8u; i++) {
    if ((value & 0x80u) != 0u) {
      bsp_soft_i2c_sda_high(pin);
    } else {
      bsp_soft_i2c_sda_low(pin);
    }

    bsp_soft_i2c_delay();
    if (bsp_soft_i2c_release_scl(pin) != APP_STATUS_OK) {
      return APP_STATUS_TIMEOUT;
    }
    bsp_soft_i2c_scl_low(pin);
    bsp_soft_i2c_delay();
    value <<= 1u;
  }

  bsp_soft_i2c_sda_high(pin);
  bsp_soft_i2c_delay();
  if (bsp_soft_i2c_release_scl(pin) != APP_STATUS_OK) {
    return APP_STATUS_TIMEOUT;
  }
  ack = bsp_soft_i2c_read_sda(pin);
  bsp_soft_i2c_scl_low(pin);
  bsp_soft_i2c_delay();

  return (ack == GPIO_PIN_RESET) ? APP_STATUS_OK : APP_STATUS_IO_ERROR;
}

/**
 * @brief 读取 1 个字节并发送 ACK/NACK。
 *
 * @param pin 总线引脚定义。
 * @param value 输出字节。
 * @param ack 1 表示发送 ACK，0 表示发送 NACK。
 * @return APP_STATUS_OK 表示读取成功。
 */
static app_status_t bsp_soft_i2c_read_byte(const bsp_soft_i2c_pin_t *pin,
                                           uint8_t *value, uint8_t ack) {
  uint8_t i;
  uint8_t result = 0u;

  bsp_soft_i2c_sda_high(pin);

  for (i = 0u; i < 8u; i++) {
    result <<= 1u;
    if (bsp_soft_i2c_release_scl(pin) != APP_STATUS_OK) {
      return APP_STATUS_TIMEOUT;
    }
    if (bsp_soft_i2c_read_sda(pin) == GPIO_PIN_SET) {
      result |= 1u;
    }
    bsp_soft_i2c_scl_low(pin);
    bsp_soft_i2c_delay();
  }

  if (ack != 0u) {
    bsp_soft_i2c_sda_low(pin);
  } else {
    bsp_soft_i2c_sda_high(pin);
  }
  bsp_soft_i2c_delay();
  if (bsp_soft_i2c_release_scl(pin) != APP_STATUS_OK) {
    return APP_STATUS_TIMEOUT;
  }
  bsp_soft_i2c_scl_low(pin);
  bsp_soft_i2c_sda_high(pin);
  bsp_soft_i2c_delay();

  *value = result;
  return APP_STATUS_OK;
}

app_status_t bsp_soft_i2c_init(bsp_soft_i2c_bus_t bus) {
  const bsp_soft_i2c_pin_t *pin = bsp_soft_i2c_get_pin(bus);

  if (pin == NULL) {
    return APP_STATUS_INVALID_ARG;
  }

  if (bsp_time_init() != APP_STATUS_OK) {
    return APP_STATUS_NOT_READY;
  }

  bsp_soft_i2c_sda_high(pin);
  bsp_soft_i2c_scl_high(pin);
  bsp_soft_i2c_delay();

  return bsp_soft_i2c_wait_scl_high(pin);
}

app_status_t bsp_soft_i2c_write_read(bsp_soft_i2c_bus_t bus, uint8_t addr_7bit,
                                     const uint8_t *tx_data, uint16_t tx_len,
                                     uint8_t *rx_data, uint16_t rx_len) {
  const bsp_soft_i2c_pin_t *pin = bsp_soft_i2c_get_pin(bus);
  uint16_t i;
  app_status_t status;

  if ((pin == NULL) || (addr_7bit > 0x7Fu)) {
    return APP_STATUS_INVALID_ARG;
  }

  if (((tx_len > 0u) && (tx_data == NULL)) ||
      ((rx_len > 0u) && (rx_data == NULL))) {
    return APP_STATUS_INVALID_ARG;
  }

  if ((tx_len == 0u) && (rx_len == 0u)) {
    return APP_STATUS_INVALID_ARG;
  }

  status = bsp_soft_i2c_start(pin);
  if (status != APP_STATUS_OK) {
    bsp_soft_i2c_stop(pin);
    return status;
  }

  if (tx_len > 0u) {
    status = bsp_soft_i2c_write_byte(
        pin, (uint8_t)((addr_7bit << 1u) | BSP_SOFT_I2C_WRITE));
    if (status != APP_STATUS_OK) {
      bsp_soft_i2c_stop(pin);
      return status;
    }

    for (i = 0u; i < tx_len; i++) {
      status = bsp_soft_i2c_write_byte(pin, tx_data[i]);
      if (status != APP_STATUS_OK) {
        bsp_soft_i2c_stop(pin);
        return status;
      }
    }
  }

  if (rx_len > 0u) {
    if (tx_len > 0u) {
      status = bsp_soft_i2c_start(pin);
      if (status != APP_STATUS_OK) {
        bsp_soft_i2c_stop(pin);
        return status;
      }
    }

    status = bsp_soft_i2c_write_byte(
        pin, (uint8_t)((addr_7bit << 1u) | BSP_SOFT_I2C_READ));
    if (status != APP_STATUS_OK) {
      bsp_soft_i2c_stop(pin);
      return status;
    }

    for (i = 0u; i < rx_len; i++) {
      uint8_t ack = (i < (uint16_t)(rx_len - 1u)) ? 1u : 0u;
      status = bsp_soft_i2c_read_byte(pin, &rx_data[i], ack);
      if (status != APP_STATUS_OK) {
        bsp_soft_i2c_stop(pin);
        return status;
      }
    }
  }

  bsp_soft_i2c_stop(pin);
  return APP_STATUS_OK;
}

app_status_t bsp_soft_i2c_write(bsp_soft_i2c_bus_t bus, uint8_t addr_7bit,
                                const uint8_t *data, uint16_t len) {
  return bsp_soft_i2c_write_read(bus, addr_7bit, data, len, NULL, 0u);
}

app_status_t bsp_soft_i2c_read(bsp_soft_i2c_bus_t bus, uint8_t addr_7bit,
                               uint8_t *data, uint16_t len) {
  return bsp_soft_i2c_write_read(bus, addr_7bit, NULL, 0u, data, len);
}
