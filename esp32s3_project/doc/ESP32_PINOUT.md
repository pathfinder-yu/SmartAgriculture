# ESP32-S3 引脚表

本文档记录 ESP32-S3 网关工程当前使用的外设引脚。以代码中的定义为准，主要位置：

- `main/lora_uart_monitor.c`
- `main/lora_uart_monitor.h`

## LoRa 模块连接

| 功能 | ESP32-S3 引脚 | 方向 | 连接到 LoRa 模块 | 说明 |
| ---- | ------------- | ---- | ---------------- | ---- |
| MD0 | GPIO15 | 输出 | MD0 | 模式控制脚，当前拉低进入透传运行模式 |
| AUX | GPIO16 | 输入 | AUX | 模块状态脚，当前配置为输入上拉 |
| UART1 TXD | GPIO17 | 输出 | LoRa RXD | ESP32-S3 发送数据到 LoRa 模块 |
| UART1 RXD | GPIO18 | 输入 | LoRa TXD | ESP32-S3 接收 LoRa 模块数据 |

## 串口参数

| 项目 | 配置 |
| ---- | ---- |
| UART 外设 | UART1 |
| 波特率 | 115200 |
| 数据位 | 8 bit |
| 校验位 | 无 |
| 停止位 | 1 bit |
| 硬件流控 | 无 |
| RX 缓冲区 | 512 字节 |

## 接线注意事项

- ESP32-S3 `TXD(GPIO17)` 需要连接 LoRa 模块 `RXD`。
- ESP32-S3 `RXD(GPIO18)` 需要连接 LoRa 模块 `TXD`。
- ESP32-S3 与 LoRa 模块必须共地。
- 当前代码未使用 RTS/CTS 硬件流控，对应引脚保持未连接。
- 若更换开发板或模块接线，需要同步修改 `main/lora_uart_monitor.c` 中的 `LORA_MD0_GPIO`、`LORA_AUX_GPIO`、`LORA_TXD_GPIO` 和 `LORA_RXD_GPIO`。

