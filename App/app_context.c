#include "app_context.h"

#include "usart.h"

#include <stddef.h>

#define APP_DEBUG_UART_TIMEOUT_MS 10u
#define APP_DEBUG_MAX_TEXT_LEN 96u

app_system_state_t g_app_state = {
    .threshold =
        {
            .soil_dry_pct = APP_DEFAULT_SOIL_DRY_THRESHOLD_PCT,
            .temp_high_c = APP_DEFAULT_TEMP_HIGH_THRESHOLD_C,
            .light_dark_lux = APP_DEFAULT_LIGHT_DARK_THRESHOLD_LUX,
        },
};

void app_debug_write(const char *text) {
  uint16_t len = 0u;

  if (text == NULL) {
    return;
  }

  while ((len < APP_DEBUG_MAX_TEXT_LEN) && (text[len] != '\0')) {
    len++;
  }

  if (len > 0u) {
    (void)HAL_UART_Transmit(&huart1, (uint8_t *)text, len,
                            APP_DEBUG_UART_TIMEOUT_MS);
  }
}

void app_debug_write_u32(uint32_t value) {
  char buffer[11];
  uint8_t pos = sizeof(buffer);

  buffer[--pos] = '\0';
  do {
    buffer[--pos] = (char)('0' + (value % 10u));
    value /= 10u;
  } while ((value > 0u) && (pos > 0u));

  app_debug_write(&buffer[pos]);
}

void app_debug_write_hex8(uint8_t value) {
  static const char hex[] = "0123456789ABCDEF";
  char buffer[3];

  buffer[0] = hex[(value >> 4u) & 0x0Fu];
  buffer[1] = hex[value & 0x0Fu];
  buffer[2] = '\0';

  app_debug_write(buffer);
}

void app_debug_stage(const char *text) {
  app_debug_write("[APP] ");
  app_debug_write(text);
  app_debug_write("\r\n");
}

void app_debug_init_status(const char *tag, app_status_t status) {
  app_debug_write("[INIT] ");
  app_debug_write(tag);
  if (status == APP_STATUS_OK) {
    app_debug_write(" OK\r\n");
  } else {
    app_debug_write(" FAIL ");
    app_debug_write(app_status_to_string(status));
    app_debug_write("\r\n");
  }
}

uint8_t app_u8_saturating_add(uint8_t value, uint8_t delta, uint8_t max) {
  if (delta > max) {
    return max;
  }

  if (value > (uint8_t)(max - delta)) {
    return max;
  }

  return (uint8_t)(value + delta);
}

uint8_t app_u8_saturating_sub(uint8_t value, uint8_t delta) {
  if (value < delta) {
    return 0u;
  }

  return (uint8_t)(value - delta);
}

uint16_t app_u16_saturating_add(uint16_t value, uint16_t delta,
                                uint16_t max) {
  if (delta > max) {
    return max;
  }

  if (value > (uint16_t)(max - delta)) {
    return max;
  }

  return (uint16_t)(value + delta);
}

uint16_t app_u16_saturating_sub(uint16_t value, uint16_t delta) {
  if (value < delta) {
    return 0u;
  }

  return (uint16_t)(value - delta);
}

uint8_t app_threshold_is_valid(const app_control_threshold_t *threshold) {
  if (threshold == NULL) {
    return 0u;
  }

  if (threshold->soil_dry_pct > 100u) {
    return 0u;
  }

  if (threshold->temp_high_c > 80u) {
    return 0u;
  }

  if (threshold->light_dark_lux > 20000u) {
    return 0u;
  }

  return 1u;
}

uint8_t app_threshold_is_equal(const app_control_threshold_t *lhs,
                               const app_control_threshold_t *rhs) {
  if ((lhs == NULL) || (rhs == NULL)) {
    return 0u;
  }

  return (uint8_t)((lhs->soil_dry_pct == rhs->soil_dry_pct) &&
                   (lhs->temp_high_c == rhs->temp_high_c) &&
                   (lhs->light_dark_lux == rhs->light_dark_lux));
}
