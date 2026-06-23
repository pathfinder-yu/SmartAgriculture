#ifndef APP_ERROR_H
#define APP_ERROR_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
  APP_STATUS_OK = 0,
  APP_STATUS_ERROR,
  APP_STATUS_INVALID_ARG,
  APP_STATUS_TIMEOUT,
  APP_STATUS_NOT_READY,
  APP_STATUS_NO_MEMORY,
  APP_STATUS_IO_ERROR,
  APP_STATUS_CHECKSUM_ERROR,
  APP_STATUS_PROTOCOL_ERROR,
} app_status_t;

static inline const char *app_status_to_string(app_status_t status) {
  switch (status) {
  case APP_STATUS_OK:
    return "OK";
  case APP_STATUS_ERROR:
    return "ERROR";
  case APP_STATUS_INVALID_ARG:
    return "INVALID_ARG";
  case APP_STATUS_TIMEOUT:
    return "TIMEOUT";
  case APP_STATUS_NOT_READY:
    return "NOT_READY";
  case APP_STATUS_NO_MEMORY:
    return "NO_MEMORY";
  case APP_STATUS_IO_ERROR:
    return "IO_ERROR";
  case APP_STATUS_CHECKSUM_ERROR:
    return "CHECKSUM_ERROR";
  case APP_STATUS_PROTOCOL_ERROR:
    return "PROTOCOL_ERROR";
  default:
    return "UNKNOWN";
  }
}

#ifdef __cplusplus
}
#endif

#endif /* APP_ERROR_H */
