# ESP32-S3 LoRa/MQTT 网关说明

本目录是智慧农业项目的 ESP32-S3 端工程，负责通过 LoRa UART 接收 STM32 上报的数据，并通过 MQTT 对接阿里云物联网平台。

## 主要功能

- 接收 STM32 的 LoRa `SENSOR_REPORT` 帧。
- 解析温湿度、土壤湿度、光照、eCO2/TVOC、执行器状态和阈值。
- 通过阿里云 MQTT `property/post` 上报最新状态。
- 接收阿里云 `property/set`，转换成 LoRa `SET_THRESHOLD` 帧下发给 STM32。

## 硬件连接

- [ESP32-S3 引脚表](ESP32_PINOUT.md)

## 配置 Wi-Fi

使用 ESP-IDF menuconfig 配置 Wi-Fi：

```powershell
cd D:\Embedded_Project\SmartAgriculture\esp32s3_project
idf.py menuconfig
```

在 `Example Configuration` 中填写：

- `WiFi SSID`
- `WiFi Password`

## 配置阿里云三元组

复制示例配置文件：

```powershell
cd D:\Embedded_Project\SmartAgriculture\esp32s3_project\main
Copy-Item .\aliyun_iot_config.example.h .\aliyun_iot_config.h
```

然后编辑 `main/aliyun_iot_config.h`，填写自己的设备信息：

```c
#define ALIYUN_IOT_PRODUCT_KEY   "your_product_key"
#define ALIYUN_IOT_DEVICE_NAME   "your_device_name"
#define ALIYUN_IOT_DEVICE_SECRET "your_device_secret"
#define ALIYUN_IOT_REGION        "cn-shanghai"
```

`aliyun_iot_config.h` 包含真实设备密钥，只能保留在本地，不要提交到 Git。

## 构建和烧录

```powershell
cd D:\Embedded_Project\SmartAgriculture\esp32s3_project
idf.py set-target esp32s3
idf.py build flash monitor
```

如果项目目录移动过，或新建了 `aliyun_iot_config.h` 后日志仍提示 MQTT 被禁用，建议清理后重新构建：

```powershell
idf.py fullclean
idf.py build flash monitor
```

原因是 `aliyun_mqtt.c` 使用 `__has_include("aliyun_iot_config.h")` 在编译期判断是否启用阿里云 MQTT。如果第一次编译时配置文件还不存在，可能会生成禁用 MQTT 的旧固件；新建配置文件后需要重新配置或清理构建缓存。

## 常见日志

如果看到：

```text
Aliyun MQTT disabled. Copy main/aliyun_iot_config.example.h to main/aliyun_iot_config.h and fill device credentials.
```

说明编译时没有找到 `aliyun_iot_config.h`，需要确认文件路径并重新构建烧录。

如果看到：

```text
Aliyun MQTT disabled. Fill ProductKey, DeviceName and DeviceSecret in main/aliyun_iot_config.h.
```

说明配置文件已参与编译，但三元组仍为空或还是占位符。

如果看到：

```text
esp-tls: select() timeout
mqtt_client: Error transport connect
```

说明代码已经进入 MQTT 连接流程，但网络连接超时。优先检查 Wi-Fi 是否拿到 IP、阿里云地域是否正确、当前网络是否允许连接 MQTT TLS 端口。
