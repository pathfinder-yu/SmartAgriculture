# STM32F103 引脚表

本文档记录 STM32F103C8Tx 端当前使用的外设引脚。引脚定义以 `../Core/Inc/main.h` 和 `../BSP/bsp_gpio.c` 中的代码为准。

## 引脚分配

| 模块             | 信号 | MCU 引脚 | 说明                  |
| ---------------- | ---- | -------- | --------------------- |
| KEY3             | 输入 | PC14     | 阈值页下选 / 编辑增大 |
| KEY4             | 输入 | PC15     | 阈值页上选 / 编辑减小 |
| LoRa             | AUX  | PA1      | 模块状态输入          |
| LoRa             | TXD  | PA2      | USART2 TX             |
| LoRa             | RXD  | PA3      | USART2 RX             |
| LCD              | BL   | PA4      | 背光                  |
| LCD              | CS   | PA5      | 片选                  |
| LCD              | DC   | PA6      | 命令/数据             |
| LCD              | RST  | PA7      | 复位                  |
| KEY1             | 输入 | PA8      | 状态页/阈值页切换     |
| DHT11            | DATA | PA11     | 温湿度单总线          |
| KEY2             | 输入 | PA12     | 编辑模式保存阈值      |
| KEY5             | 输入 | PA15     | 进入/取消编辑模式     |
| 补光灯           | OUT  | PB1      | 高电平有效            |
| LoRa             | MD0  | PB3      | 模式配置              |
| CCS811           | WAKE | PB5      | 低电平唤醒            |
| CCS811           | SCL  | PB6      | 软件 I2C              |
| CCS811           | SDA  | PB7      | 软件 I2C              |
| BH1750           | SDA  | PB8      | 软件 I2C              |
| BH1750           | SCL  | PB9      | 软件 I2C              |
| LCD              | SDA  | PB10     | 模拟 SPI 数据         |
| LCD              | SCL  | PB11     | 模拟 SPI 时钟         |
| 蜂鸣器           | OUT  | PB12     | 高电平有效            |
| 风扇(继电器通电) | OUT  | PB13     | 高电平有效            |
| 水泵(继电器通电) | OUT  | PB14     | 高电平有效            |

引脚定义位置：`../Core/Inc/main.h:60`
