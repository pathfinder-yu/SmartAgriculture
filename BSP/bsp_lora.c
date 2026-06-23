#include "bsp_lora.h"

#include "main.h"
#include "usart.h"

#include <stddef.h>

#define BSP_LORA_DMA_RX_SIZE 128u
#define BSP_LORA_RING_SIZE 256u

/* DMA 临时接收区：每次空闲中断后搬运到环形缓冲区 */
static uint8_t s_lora_dma_rx[BSP_LORA_DMA_RX_SIZE];

/* 环形缓冲区：ISR 写入，LoraTask 读取 */
static uint8_t s_lora_ring[BSP_LORA_RING_SIZE];
static volatile uint16_t s_lora_head;
static volatile uint16_t s_lora_tail;
static volatile uint32_t s_lora_overflow_count;

static uint16_t bsp_lora_next_index(uint16_t index) {
  return (uint16_t)((index + 1u) % BSP_LORA_RING_SIZE);
}

static void bsp_lora_ring_push(uint8_t data) {
  uint16_t next = bsp_lora_next_index(s_lora_head);

  if (next == s_lora_tail) {
    /* 缓冲区满：丢弃新字节并记录溢出，避免阻塞中断 */
    s_lora_overflow_count++;
    return;
  }

  s_lora_ring[s_lora_head] = data;
  s_lora_head = next;
}

app_status_t bsp_lora_init(void) {
  s_lora_head = 0u;
  s_lora_tail = 0u;
  s_lora_overflow_count = 0u;

  /* 默认进入透传运行模式：MD0 拉低 */
  HAL_GPIO_WritePin(LORA_MD0_GPIO_Port, LORA_MD0_Pin, GPIO_PIN_RESET);

  return bsp_lora_start_rx();
}

app_status_t bsp_lora_start_rx(void) {
  HAL_StatusTypeDef ret;

  ret = HAL_UARTEx_ReceiveToIdle_DMA(&huart2, s_lora_dma_rx,
                                     BSP_LORA_DMA_RX_SIZE);
  if (ret != HAL_OK) {
    return APP_STATUS_IO_ERROR;
  }

  /* 只关心空闲/完成事件，关闭半传输中断减少无用唤醒 */
  if (huart2.hdmarx != NULL) {
    __HAL_DMA_DISABLE_IT(huart2.hdmarx, DMA_IT_HT);
  }

  return APP_STATUS_OK;
}

app_status_t bsp_lora_send(const uint8_t *data, uint16_t len,
                           uint32_t timeout_ms) {
  if ((data == NULL) || (len == 0u)) {
    return APP_STATUS_INVALID_ARG;
  }

  if (HAL_UART_Transmit(&huart2, (uint8_t *)data, len, timeout_ms) != HAL_OK) {
    return APP_STATUS_IO_ERROR;
  }

  return APP_STATUS_OK;
}

uint16_t bsp_lora_read(uint8_t *data, uint16_t max_len) {
  uint16_t count = 0u;

  if ((data == NULL) || (max_len == 0u)) {
    return 0u;
  }

  while ((s_lora_tail != s_lora_head) && (count < max_len)) {
    data[count++] = s_lora_ring[s_lora_tail];
    s_lora_tail = bsp_lora_next_index(s_lora_tail);
  }

  return count;
}

void bsp_lora_on_rx_event(UART_HandleTypeDef *huart, uint16_t size) {
  uint16_t i;

  if (huart->Instance != USART2) {
    return;
  }

  if (size > BSP_LORA_DMA_RX_SIZE) {
    size = BSP_LORA_DMA_RX_SIZE;
  }

  for (i = 0u; i < size; i++) {
    bsp_lora_ring_push(s_lora_dma_rx[i]);
  }

  (void)bsp_lora_start_rx();
}

void bsp_lora_on_uart_error(UART_HandleTypeDef *huart) {
  if (huart->Instance != USART2) {
    return;
  }

  /* 出错后 DMA 可能停止，清标志并重启接收 */
  __HAL_UART_CLEAR_OREFLAG(huart);
  __HAL_UART_CLEAR_NEFLAG(huart);
  __HAL_UART_CLEAR_FEFLAG(huart);

  (void)bsp_lora_start_rx();
}
