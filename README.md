# SmartAgriculture

基于 STM32F103C8T6 + FreeRTOS + LoRa + ESP32-S3 MQTT 的智慧农业环境监测与控制系统。

## 目录结构

- `stm32f103c8t6_projet/`: STM32F103C8T6 端固件工程，负责传感器采集、LCD 显示、阈值控制和 LoRa 通信。
- `esp32s3_project/`: ESP32-S3 端工程，负责 LoRa 数据接入和 MQTT/阿里云物联网平台通信。
- `docs/`: 项目文档、系统架构、任务设计、通信协议、引脚表和面试讲解要点。

## 当前状态

- STM32 端已完成 DHT11、土壤湿度 ADC、BH1750、CCS811、LCD、按键阈值配置、执行器控制和 LoRa 上下行。
- ESP32-S3 端用于承接 LoRa/MQTT 网关功能。
