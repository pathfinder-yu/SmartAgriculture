# STM32F103 智慧农业环境监测与控制系统介绍文档

## 1. 项目定位

本项目是基于 STM32F103C8Tx 的智慧农业环境监测与控制系统，使用 STM32CubeMX 生成基础工程，使用 CMake 管理构建，应用层基于 FreeRTOS 多任务运行。

项目目标不是简单堆功能，而是把一个练手项目重写成更接近真实嵌入式工程的结构：

- 硬件访问集中在 BSP 层，避免应用逻辑直接散落 HAL 调用。
- 传感器驱动独立封装，应用层只关心业务数据。
- LoRa 通信采用明确帧格式、CRC 校验和逐字节解析状态机。
- 控制逻辑基于统一系统状态和阈值模型，便于显示、上报和远程/本地修改。
- LCD 显示采用局部刷新，不使用 framebuffer，适配 STM32F103C8Tx 的 20KB RAM。
- 关键阶段通过 USART1 输出短日志，避免复杂日志任务带来的阻塞和资源风险。

## 2. 硬件与工具链

| 项目      | 说明                                | 代码位置                                  |
| --------- | ----------------------------------- | ----------------------------------------- |
| MCU       | STM32F103C8Tx，64KB Flash，20KB RAM | `stm32f103c8t6_projet/Agriculture.ioc`                       |
| RTOS      | FreeRTOS，CMSIS-RTOS v2 接口        | `stm32f103c8t6_projet/Core/Src/freertos.c`                   |
| HAL       | STM32F1 HAL，由 CubeMX 管理         | `Drivers/STM32F1xx_HAL_Driver/`         |
| 构建      | CMake + Ninja + arm-none-eabi-gcc   | `stm32f103c8t6_projet/CMakeLists.txt`, `stm32f103c8t6_projet/CMakePresets.json` |
| 调试串口  | USART1，输出关键阶段状态            | `stm32f103c8t6_projet/App/app_context.c:19`                  |
| LoRa 串口 | USART2，DMA 接收 + 串口发送         | `stm32f103c8t6_projet/BSP/bsp_lora.c`                        |

推荐构建命令：

```bash
cmake --preset Debug
cmake --build --preset Debug
```

## 3. 工程目录结构

```text
Re/
├── stm32f103c8t6_projet/App/                 # 应用层：任务、状态模型、错误码
├── stm32f103c8t6_projet/BSP/                 # 板级支持包：GPIO、ADC、LCD、LoRa、软件 I2C、时间基准
├── stm32f103c8t6_projet/Drivers_User/        # 用户驱动：DHT11、BH1750、CCS811、ST7735
├── stm32f103c8t6_projet/Protocol/            # 通信协议：LoRa 帧编解码与解析
├── stm32f103c8t6_projet/Core/                # CubeMX 生成代码：main、freertos、外设初始化
├── Drivers/             # STM32 HAL/CMSIS
├── Middlewares/         # FreeRTOS
├── cmake/               # CMake 工具链和 CubeMX 子工程
└── Docs/                # 项目文档
```

分层原则：

- `stm32f103c8t6_projet/Core/` 保持 CubeMX 管理，尽量只在 USER CODE 区域调用应用层入口。
- `stm32f103c8t6_projet/BSP/` 负责“这块板子的硬件怎么接”，例如哪个 GPIO 控制水泵。
- `stm32f103c8t6_projet/Drivers_User/` 负责“这个外设芯片怎么驱动”，例如 CCS811 的寄存器流程。
- `stm32f103c8t6_projet/Protocol/` 负责“字节流怎么变成业务帧”。
- `stm32f103c8t6_projet/App/` 负责“农业监控业务怎么运行”，包括采集、显示、控制和通信。

## 4. 系统运行架构

```mermaid
flowchart TD
  DHT11["DHT11 温湿度"] --> SensorTask["SensorTask"]
  Soil["土壤湿度 ADC"] --> SensorTask
  BH1750["BH1750 光照"] --> SensorTask
  CCS811["CCS811 eCO2/TVOC"] --> SensorTask

  SensorTask --> State["g_app_state 系统状态"]
  State --> DisplayTask["DisplayTask LCD/按键 UI"]
  State --> ControlTask["ControlTask 阈值控制"]
  State --> LoraTask["LoraTask LoRa 上报/下发"]

  DisplayTask --> Threshold["本地阈值草稿/保存"]
  LoraTask --> Threshold
  Threshold --> State

  ControlTask --> Pump["水泵"]
  ControlTask --> Fan["风扇"]
  ControlTask --> Lamp["补光灯"]

  LoraTask <--> ESP32["ESP32-S3 LoRa/MQTT"]
  ESP32 <--> Cloud["阿里云物联网平台"]
```

核心状态对象是 `g_app_state`：

- 定义位置：`stm32f103c8t6_projet/App/app_types.h:24`
- 实例位置：`stm32f103c8t6_projet/App/app_context.c:10`
- 包含内容：传感器快照、当前控制阈值、执行器状态、累计错误计数。

这种设计的好处是：显示、控制、通信都读同一份业务状态，避免每个任务维护一套互相不一致的数据。

## 5. FreeRTOS 任务设计

任务创建由 CubeMX 生成，应用逻辑通过函数转发进入 `App` 层。

| 任务        | 创建位置                    | 应用入口                                        | 周期                        | 职责                                     |
| ----------- | --------------------------- | ----------------------------------------------- | --------------------------- | ---------------------------------------- |
| DisplayTask | `stm32f103c8t6_projet/Core/Src/freertos.c:119` | `stm32f103c8t6_projet/App/app_display.c:776` `app_display_task()` | 50ms 扫按键，状态页 1s 刷新 | LCD 显示、按键 UI、本地阈值修改          |
| SensorTask  | `stm32f103c8t6_projet/Core/Src/freertos.c:122` | `stm32f103c8t6_projet/App/app_sensor.c:169` `app_sensor_task()`   | 1000ms                      | 采集 DHT11、土壤 ADC、BH1750、CCS811     |
| ControlTask | `stm32f103c8t6_projet/Core/Src/freertos.c:125` | `stm32f103c8t6_projet/App/app_control.c:11` `app_control_task()`  | 200ms                       | 根据传感器数据和阈值控制水泵/风扇/补光灯 |
| LoraTask    | `stm32f103c8t6_projet/Core/Src/freertos.c:128` | `stm32f103c8t6_projet/App/app_lora.c:225` `app_lora_task()`       | 100ms 轮询，2s 上报         | LoRa 收发、协议解析、阈值下发、状态上报  |

当前任务间通信采用共享状态 `g_app_state`。对于本项目体量和 8/16/32 位简单字段，这种方式资源占用低、实现直接。后续如果扩展为更严格工程，可加入互斥锁或消息队列保护跨任务读写。

## 6. 数据结构设计

| 数据结构                    | 位置                         | 说明                                                                       |
| --------------------------- | ---------------------------- | -------------------------------------------------------------------------- |
| `app_sensor_data_t`       | `stm32f103c8t6_projet/App/app_types.h:24`       | 传感器数据快照，包含温度、湿度、土壤湿度、光照、eCO2、TVOC、有效位和时间戳 |
| `app_control_threshold_t` | `stm32f103c8t6_projet/App/app_types.h:36`       | 控制阈值，包含土壤干燥阈值、温度上限、光照下限                             |
| `app_actuator_state_t`    | `stm32f103c8t6_projet/App/app_types.h:43`       | 软件认为的执行器状态，便于显示和上报                                       |
| `app_system_state_t`      | `stm32f103c8t6_projet/App/app_types.h:50`       | 应用层统一状态模型                                                         |
| `app_display_context_t`   | `stm32f103c8t6_projet/App/app_display.c:105`    | LCD UI 页面、选中项、编辑模式、按键状态和显示缓存                          |
| `lora_frame_t`            | `stm32f103c8t6_projet/Protocol/lora_frame.h:50` | LoRa 协议解析后的完整业务帧                                                |
| `lora_frame_parser_t`     | `stm32f103c8t6_projet/Protocol/lora_frame.h:61` | LoRa 逐字节解析状态机                                                      |

传感器有效位定义：

- `APP_SENSOR_VALID_TEMPERATURE`：温度有效
- `APP_SENSOR_VALID_HUMIDITY`：湿度有效
- `APP_SENSOR_VALID_SOIL`：土壤湿度有效
- `APP_SENSOR_VALID_LIGHT`：光照有效
- `APP_SENSOR_VALID_ECO2`：eCO2 有效
- `APP_SENSOR_VALID_TVOC`：TVOC 有效

定义位置：`stm32f103c8t6_projet/App/app_types.h:11`

业务意义：显示和上报不仅给出数值，还能说明这个数值是否可信。传感器读取失败时清除对应有效位，并累加 `error_count`。

## 7. 功能点说明与代码位置

### 7.1 系统初始化与任务入口

功能说明：

- CubeMX 完成 HAL、GPIO、DMA、ADC、USART、FreeRTOS 基础初始化。
- FreeRTOS 创建 4 个应用任务。
- 每个 CubeMX 任务入口只负责转发到 `App` 层，便于后续重新生成 CubeMX 代码时保留业务逻辑。

代码位置：

| 功能              | 代码位置                                           |
| ----------------- | -------------------------------------------------- |
| FreeRTOS 任务创建 | `stm32f103c8t6_projet/Core/Src/freertos.c:96` `MX_FREERTOS_Init()`  |
| DisplayTask 转发  | `stm32f103c8t6_projet/Core/Src/freertos.c:147` `StartDisplayTask()` |
| SensorTask 转发   | `stm32f103c8t6_projet/Core/Src/freertos.c:161` `StartSensorTask()`  |
| ControlTask 转发  | `stm32f103c8t6_projet/Core/Src/freertos.c:175` `StartControlTask()` |
| LoraTask 转发     | `stm32f103c8t6_projet/Core/Src/freertos.c:189` `StartLoraTask()`    |
| 应用任务声明      | `stm32f103c8t6_projet/App/app_tasks.h`                                |

### 7.2 DHT11 空气温湿度采集

功能说明：

- DHT11 连接在 PA11。
- 驱动使用微秒延时完成单总线时序。
- 应用层每秒读取一次温湿度。
- 读取成功后更新 `temperature_c` 和 `humidity_pct`，并置位有效位。
- 读取失败后清除温湿度有效位，并累加错误计数。

代码位置：

| 功能            | 代码位置                                              |
| --------------- | ----------------------------------------------------- |
| DHT11 引脚定义  | `stm32f103c8t6_projet/Core/Inc/main.h:92`                                |
| DHT11 初始化    | `stm32f103c8t6_projet/Drivers_User/dht11.c:128` `dht11_init()`         |
| DHT11 读取      | `stm32f103c8t6_projet/Drivers_User/dht11.c:139` `dht11_read()`         |
| 应用层更新      | `stm32f103c8t6_projet/App/app_sensor.c:23` `app_sensor_update_dht11()` |
| SensorTask 调用 | `stm32f103c8t6_projet/App/app_sensor.c:169` `app_sensor_task()`        |

设计要点：

- 驱动层只返回 `app_status_t` 和数据结构，不直接修改全局业务状态。
- 应用层负责把驱动结果转换成系统状态和有效位。

### 7.3 土壤湿度 ADC 采集

功能说明：

- 土壤湿度传感器接入 ADC1。
- BSP 层封装 ADC 初始化、单次采样和多次平均。
- 应用层将 ADC 原始值换算成百分比。
- 当前假设常见模块特性：ADC 值越大越干，ADC 值越小越湿。

代码位置：

| 功能           | 代码位置                                                   |
| -------------- | ---------------------------------------------------------- |
| ADC 初始化     | `stm32f103c8t6_projet/Core/Src/adc.c`, `stm32f103c8t6_projet/BSP/bsp_adc.c:7` `bsp_adc_init()` |
| ADC 单次读取   | `stm32f103c8t6_projet/BSP/bsp_adc.c:20` `bsp_adc_read_raw()`                |
| ADC 平均读取   | `stm32f103c8t6_projet/BSP/bsp_adc.c:49` `bsp_adc_read_average()`            |
| 原始值转百分比 | `stm32f103c8t6_projet/App/app_sensor.c:48` `app_soil_raw_to_percent()`      |
| 应用层更新     | `stm32f103c8t6_projet/App/app_sensor.c:68` `app_sensor_update_soil()`       |

设计要点：

- 平均采样降低 ADC 抖动。
- 转换逻辑放在应用层，因为“湿度百分比”属于业务定义，不是 ADC 外设本身的职责。

### 7.4 BH1750 光照采集

功能说明：

- BH1750 通过软件 I2C 连接 PB8/PB9。
- 驱动使用 one-time high resolution 模式读取光照。
- 应用层更新 `light_lux` 和光照有效位。

代码位置：

| 功能              | 代码位置                                                 |
| ----------------- | -------------------------------------------------------- |
| BH1750 引脚定义   | `stm32f103c8t6_projet/Core/Inc/main.h:106`                                  |
| 软件 I2C 总线枚举 | `stm32f103c8t6_projet/BSP/bsp_soft_i2c.h:15`                                |
| 软件 I2C 读写     | `stm32f103c8t6_projet/BSP/bsp_soft_i2c.c:249` `bsp_soft_i2c_write_read()` |
| BH1750 初始化     | `stm32f103c8t6_projet/Drivers_User/bh1750.c:27` `bh1750_init()`           |
| BH1750 读 lux     | `stm32f103c8t6_projet/Drivers_User/bh1750.c:43` `bh1750_read_lux()`       |
| 应用层更新        | `stm32f103c8t6_projet/App/app_sensor.c:87` `app_sensor_update_bh1750()`    |

设计要点：

- 软件 I2C 抽象出多条总线，BH1750 和 CCS811 可以各自使用独立引脚。
- 驱动不关心显示和控制，只提供 lux 数据。

### 7.5 CCS811 eCO2/TVOC 采集

功能说明：

- CCS811 使用软件 I2C，SCL=PB6，SDA=PB7，WAKE=PB5。
- 初始化流程包括读取 HW_ID、检查 APP_VALID、执行 APP_START、设置测量模式。
- 读取时先检查 DATA_READY，再读取 ALG_RESULT_DATA。
- 如果 CCS811 暂时未 ready，不立即计错误；如果发生真实通信/协议错误，则清除有效位并进入重试流程。

代码位置：

| 功能             | 代码位置                                                      |
| ---------------- | ------------------------------------------------------------- |
| CCS811 引脚定义  | `stm32f103c8t6_projet/Core/Inc/main.h:100`                                       |
| WAKE 控制        | `stm32f103c8t6_projet/BSP/bsp_gpio.c:75` `bsp_gpio_ccs811_wake()`              |
| CCS811 初始化    | `stm32f103c8t6_projet/Drivers_User/ccs811.c:144` `ccs811_init()`               |
| CCS811 读取      | `stm32f103c8t6_projet/Drivers_User/ccs811.c:211` `ccs811_read_data()`          |
| CCS811 诊断      | `stm32f103c8t6_projet/Drivers_User/ccs811.c:253` `ccs811_get_diag()`           |
| 应用层更新与重试 | `stm32f103c8t6_projet/App/app_sensor.c:106` `app_sensor_update_ccs811()`        |
| 诊断映射开关     | `stm32f103c8t6_projet/App/app_sensor.c:15` `APP_SENSOR_CCS811_LORA_DIAG_ENABLE` |

设计要点：

- 当前驱动保持 WAKE 有效，避免频繁释放 WAKE 导致后续事务失败。
- `APP_STATUS_NOT_READY` 与错误状态区分处理，避免传感器预热/无新数据时误判。
- 失败后周期性重新初始化，提高现场恢复能力。

### 7.6 执行器控制：水泵、风扇、补光灯

功能说明：

- 水泵：土壤湿度低于阈值时打开，超过阈值加回差后关闭。
- 风扇：温度高于阈值时打开，低于阈值减回差后关闭。
- 补光灯：光照低于阈值时打开，高于阈值加回差后关闭。
- 若对应传感器数据无效，则执行器关闭，避免盲目动作。

代码位置：

| 功能         | 代码位置                                             |
| ------------ | ---------------------------------------------------- |
| 输出通道枚举 | `stm32f103c8t6_projet/BSP/bsp_gpio.h:15`                                |
| 输出引脚映射 | `stm32f103c8t6_projet/BSP/bsp_gpio.c:20`                                |
| 安全输出状态 | `stm32f103c8t6_projet/BSP/bsp_gpio.c:39` `bsp_gpio_init_safe_state()` |
| 输出写入     | `stm32f103c8t6_projet/BSP/bsp_gpio.c:47` `bsp_gpio_output_write()`    |
| 控制任务     | `stm32f103c8t6_projet/App/app_control.c:11` `app_control_task()`       |
| 回差配置     | `stm32f103c8t6_projet/App/app_control.c:7`                              |

执行器引脚：

| 执行器 | 引脚 | 代码位置               |
| ------ | ---- | ---------------------- |
| 蜂鸣器 | PB12 | `stm32f103c8t6_projet/Core/Inc/main.h:84` |
| 风扇   | PB13 | `stm32f103c8t6_projet/Core/Inc/main.h:86` |
| 水泵   | PB14 | `stm32f103c8t6_projet/Core/Inc/main.h:88` |
| 补光灯 | PB1  | `stm32f103c8t6_projet/Core/Inc/main.h:78` |

设计要点：

- 控制逻辑使用回差，避免传感器值在阈值附近抖动时继电器频繁吸合。
- 上电先调用安全状态关闭输出，降低误动作风险。

### 7.7 LCD 状态页显示

功能说明：

- 开机默认显示第一页状态页。
- 状态页显示温度、湿度、土壤湿度、光照、eCO2、TVOC、执行器状态和错误计数。
- 使用“静态骨架 + 数值区域局部刷新”，避免整屏闪烁。
- 不使用全屏 framebuffer，节省 RAM。

代码位置：

| 功能                | 代码位置                                                     |
| ------------------- | ------------------------------------------------------------ |
| ST7735 初始化       | `stm32f103c8t6_projet/Drivers_User/st7735.c:181` `st7735_init()`              |
| ST7735 字符绘制     | `stm32f103c8t6_projet/Drivers_User/st7735.c:292` `st7735_draw_string()`       |
| ST7735 数字绘制     | `stm32f103c8t6_projet/Drivers_User/st7735.c:315` `st7735_draw_u32()`          |
| LCD BSP 写命令/数据 | `stm32f103c8t6_projet/BSP/bsp_lcd.c:62`, `stm32f103c8t6_projet/BSP/bsp_lcd.c:68`                   |
| 状态页骨架          | `stm32f103c8t6_projet/App/app_display.c:187` `app_display_draw_status_page()` |
| 状态页局部刷新      | `stm32f103c8t6_projet/App/app_display.c:255` `app_display_update_status_page()` |
| 显示任务主循环      | `stm32f103c8t6_projet/App/app_display.c:776` `app_display_task()`             |

设计要点：

- 128x160 RGB565 framebuffer 约 40KB，超过 STM32F103C8Tx 的 20KB RAM，因此采用局部刷新。
- 显示缓存 `app_display_cache_t` 记录上次显示值，只在数值变化时更新对应区域。

### 7.8 LCD 阈值页与按键本地配置

功能说明：

- `KEY1`：状态页和阈值页切换。
- 阈值页浏览模式：
  - `KEY4`：上选。
  - `KEY3`：下选。
- 阈值页编辑模式：
  - `KEY5`：进入编辑模式。
  - `KEY4`：减小当前阈值，支持长按连续减小。
  - `KEY3`：增大当前阈值，支持长按连续增大。
  - `KEY2`：保存到 `g_app_state.threshold` 并退出编辑模式。
  - 再按 `KEY5`：取消编辑，丢弃草稿并退出编辑模式。
  - 编辑模式下 `KEY1` 被忽略，避免误切页导致未保存草稿丢失。

代码位置：

| 功能           | 代码位置                                                         |
| -------------- | ---------------------------------------------------------------- |
| 按键通道枚举   | `stm32f103c8t6_projet/BSP/bsp_gpio.h:27`                                            |
| 按键引脚映射   | `stm32f103c8t6_projet/BSP/bsp_gpio.c:28`                                            |
| 按键读取       | `stm32f103c8t6_projet/BSP/bsp_gpio.c:62` `bsp_gpio_key_is_pressed()`              |
| UI 上下文      | `stm32f103c8t6_projet/App/app_display.c:105` `app_display_context_t`              |
| 阈值页骨架     | `stm32f103c8t6_projet/App/app_display.c:385` `app_display_draw_threshold_page()`  |
| 阈值行绘制     | `stm32f103c8t6_projet/App/app_display.c:395` `app_display_draw_threshold_row()`   |
| 阈值页刷新     | `stm32f103c8t6_projet/App/app_display.c:444` `app_display_update_threshold_page()` |
| 按键扫描与长按 | `stm32f103c8t6_projet/App/app_display.c:483` `app_key_scan_one()`                 |
| 按键事件分发   | `stm32f103c8t6_projet/App/app_display.c:724` `app_display_handle_key_events()`    |
| 保存阈值       | `stm32f103c8t6_projet/App/app_display.c:673` `app_display_save_threshold()`       |
| 取消编辑       | `stm32f103c8t6_projet/App/app_display.c:694` `app_display_cancel_threshold_edit()` |

按键引脚：

| 按键 | 引脚 | 代码位置               |
| ---- | ---- | ---------------------- |
| KEY1 | PA8  | `stm32f103c8t6_projet/Core/Inc/main.h:90` |
| KEY2 | PA12 | `stm32f103c8t6_projet/Core/Inc/main.h:94` |
| KEY3 | PC14 | `stm32f103c8t6_projet/Core/Inc/main.h:60` |
| KEY4 | PC15 | `stm32f103c8t6_projet/Core/Inc/main.h:62` |
| KEY5 | PA15 | `stm32f103c8t6_projet/Core/Inc/main.h:96` |

阈值范围与步进：

| 阈值         | 范围        | 单次步进 | 代码位置               |
| ------------ | ----------- | -------- | ---------------------- |
| 土壤湿度阈值 | 0~100%      | 1%       | `stm32f103c8t6_projet/App/app_display.c:30` |
| 温度阈值     | 0~80C       | 1C       | `stm32f103c8t6_projet/App/app_display.c:31` |
| 光照阈值     | 0~20000 lux | 5 lux    | `stm32f103c8t6_projet/App/app_display.c:32` |

长按策略：

- 扫描周期：50ms，`stm32f103c8t6_projet/App/app_display.c:10`
- 长按启动：约 600ms，`stm32f103c8t6_projet/App/app_display.c:13`
- 连发间隔：约 150ms，`stm32f103c8t6_projet/App/app_display.c:14`

设计要点：

- 使用 `draft_threshold` 保存编辑草稿，只有按 `KEY2` 才写入全局阈值。
- 取消编辑时恢复已保存阈值，避免 LCD 显示未生效数据。
- 浏览模式不使用长按连发，防止选择光标快速跳动。

### 7.9 LoRa 通信与远程阈值下发

功能说明：

- LoRa 模块通过 USART2 通信。
- STM32 每 2 秒上报一次传感器、执行器、阈值和错误计数。
- ESP32/云端可通过 `SET_THRESHOLD` 帧下发新阈值。
- ESP32/云端可通过 `GET_STATUS` 帧触发立即上报。
- 收到 LoRa 帧后通过 UART1 输出接收信息，便于现场调试。

代码位置：

| 功能              | 代码位置                                                            |
| ----------------- | ------------------------------------------------------------------- |
| LoRa 引脚定义     | `stm32f103c8t6_projet/Core/Inc/main.h:64`                                              |
| USART2/DMA 初始化 | `stm32f103c8t6_projet/Core/Src/usart.c`, `stm32f103c8t6_projet/Core/Src/dma.c`                            |
| LoRa BSP 初始化   | `stm32f103c8t6_projet/BSP/bsp_lora.c:37` `bsp_lora_init()`                           |
| LoRa 发送         | `stm32f103c8t6_projet/BSP/bsp_lora.c:65` `bsp_lora_send()`                           |
| LoRa 读取         | `stm32f103c8t6_projet/BSP/bsp_lora.c:78` `bsp_lora_read()`                           |
| 协议类型定义      | `stm32f103c8t6_projet/Protocol/lora_frame.h:30`                                        |
| 逐字节解析        | `stm32f103c8t6_projet/Protocol/lora_frame.c:61` `lora_frame_parse_byte()`            |
| 帧编码            | `stm32f103c8t6_projet/Protocol/lora_frame.c:143` `lora_frame_encode()`               |
| 上报 payload 打包 | `stm32f103c8t6_projet/App/app_lora.c:105` `app_lora_build_sensor_report_payload()` |
| 发送状态上报      | `stm32f103c8t6_projet/App/app_lora.c:138` `app_lora_send_sensor_report()`          |
| 处理阈值下发      | `stm32f103c8t6_projet/App/app_lora.c:168` `app_lora_handle_threshold_frame()`      |
| LoRa 帧分发       | `stm32f103c8t6_projet/App/app_lora.c:197` `app_lora_dispatch_frame()`              |
| LoRa 任务主循环   | `stm32f103c8t6_projet/App/app_lora.c:225` `app_lora_task()`                        |

协议帧格式：

```text
SOF VERSION TYPE SEQUENCE LENGTH PAYLOAD CRC EOF
```

字段说明：

| 字段     | 长度 | 说明                  |
| -------- | ---- | --------------------- |
| SOF      | 1    | 固定`0xAA`          |
| VERSION  | 1    | 当前`0x01`          |
| TYPE     | 1    | 消息类型              |
| SEQUENCE | 1    | 帧序号                |
| LENGTH   | 1    | Payload 长度，最大 32 |
| PAYLOAD  | 0~32 | 业务负载              |
| CRC      | 1    | CRC8，多项式`0x07`  |
| EOF      | 1    | 固定`0x55`          |

消息类型：

| 类型                       | 值       | 方向           | 说明             |
| -------------------------- | -------- | -------------- | ---------------- |
| `LORA_MSG_SENSOR_REPORT` | `0x01` | STM32 -> ESP32 | 周期上报当前状态 |
| `LORA_MSG_SET_THRESHOLD` | `0x02` | ESP32 -> STM32 | 下发阈值         |
| `LORA_MSG_GET_STATUS`    | `0x03` | ESP32 -> STM32 | 请求立即上报     |
| `LORA_MSG_ACK`           | `0x04` | 预留           | 应答帧           |
| `LORA_MSG_ERROR_REPORT`  | `0x05` | 预留           | 错误上报         |

`SENSOR_REPORT` payload，长度 20 字节：

```text
temp,
humi,
soil,
light_h, light_l,
eco2_h, eco2_l,
tvoc_h, tvoc_l,
valid_h, valid_l,
actuator,
limit_soil,
limit_temp,
limit_light_h, limit_light_l,
error_count[4]
```

`SET_THRESHOLD` payload，长度 4 字节：

```text
soil_pct, temp_c, light_lux_h, light_lux_l
```

设计要点：

- 协议层只处理帧同步、长度、CRC 和编码，不直接修改业务状态。
- 应用层负责解释 payload，并使用 `app_threshold_is_valid()` 校验范围。
- 上报中包含当前阈值，云端可以确认下发是否真正生效。

### 7.10 UART1 关键日志

功能说明：

- 使用 USART1 输出短文本日志。
- 不创建独立日志任务，不使用 printf，不输出周期性大日志。
- 只在任务启动、初始化结果、LoRa 收帧、阈值保存等关键点输出。

代码位置：

| 功能              | 代码位置                                                       |
| ----------------- | -------------------------------------------------------------- |
| UART1 短文本输出  | `stm32f103c8t6_projet/App/app_context.c:19` `app_debug_write()`                 |
| 输出整数          | `stm32f103c8t6_projet/App/app_context.c:36` `app_debug_write_u32()`             |
| 输出十六进制      | `stm32f103c8t6_projet/App/app_context.c:49` `app_debug_write_hex8()`            |
| 阶段日志          | `stm32f103c8t6_projet/App/app_context.c:60` `app_debug_stage()`                 |
| 初始化结果日志    | `stm32f103c8t6_projet/App/app_context.c:66` `app_debug_init_status()`           |
| LoRa RX 日志      | `stm32f103c8t6_projet/App/app_lora.c:25` `app_lora_debug_rx_frame()`            |
| LoRa 阈值更新日志 | `stm32f103c8t6_projet/App/app_lora.c:55` `app_lora_debug_threshold_updated()`   |
| UI 阈值保存日志   | `stm32f103c8t6_projet/App/app_display.c:124` `app_display_debug_threshold_saved()` |

设计要点：

- 日志函数限制最大输出长度，减少串口阻塞风险。
- 日志仅用于关键阶段定位，不影响实时任务主路径。

## 8. 错误处理策略

统一错误码定义在 `stm32f103c8t6_projet/App/app_error.h`：

| 错误码                        | 含义          |
| ----------------------------- | ------------- |
| `APP_STATUS_OK`             | 成功          |
| `APP_STATUS_INVALID_ARG`    | 参数非法      |
| `APP_STATUS_TIMEOUT`        | 超时          |
| `APP_STATUS_NOT_READY`      | 数据未就绪    |
| `APP_STATUS_IO_ERROR`       | IO 或总线错误 |
| `APP_STATUS_CHECKSUM_ERROR` | 校验失败      |
| `APP_STATUS_PROTOCOL_ERROR` | 协议错误      |

业务处理原则：

- 传感器读取失败：清除对应有效位，累加 `g_app_state.error_count`。
- 控制任务发现传感器数据无效：关闭对应执行器。
- LoRa 帧长度错误、阈值非法、未知消息类型：累加错误计数并输出短日志。
- CCS811 读取 `NOT_READY`：不视为真实错误，避免预热阶段误报。
- CCS811 初始化失败：周期性重试，成功后恢复读取。

关键代码位置：

| 功能                 | 代码位置                                             |
| -------------------- | ---------------------------------------------------- |
| 错误码定义           | `stm32f103c8t6_projet/App/app_error.h`                                  |
| 阈值合法性检查       | `stm32f103c8t6_projet/App/app_context.c:119` `app_threshold_is_valid()` |
| 传感器错误处理       | `stm32f103c8t6_projet/App/app_sensor.c:23`, `68`, `87`, `106`           |
| LoRa 下发错误处理    | `stm32f103c8t6_projet/App/app_lora.c:168`                               |
| 控制任务无效数据保护 | `stm32f103c8t6_projet/App/app_control.c:11`                             |

## 9. 引脚表

| 模块   | 信号 | MCU 引脚 | 说明                  |
| ------ | ---- | -------- | --------------------- |
| KEY3   | 输入 | PC14     | 阈值页下选 / 编辑增大 |
| KEY4   | 输入 | PC15     | 阈值页上选 / 编辑减小 |
| LoRa   | AUX  | PA1      | 模块状态输入          |
| LoRa   | TXD  | PA2      | USART2 TX             |
| LoRa   | RXD  | PA3      | USART2 RX             |
| LCD    | BL   | PA4      | 背光                  |
| LCD    | CS   | PA5      | 片选                  |
| LCD    | DC   | PA6      | 命令/数据             |
| LCD    | RST  | PA7      | 复位                  |
| KEY1   | 输入 | PA8      | 状态页/阈值页切换     |
| DHT11  | DATA | PA11     | 温湿度单总线          |
| KEY2   | 输入 | PA12     | 编辑模式保存阈值      |
| KEY5   | 输入 | PA15     | 进入/取消编辑模式     |
| 补光灯 | OUT  | PB1      | 高电平有效            |
| LoRa   | MD0  | PB3      | 模式配置              |
| CCS811 | WAKE | PB5      | 低电平唤醒            |
| CCS811 | SCL  | PB6      | 软件 I2C              |
| CCS811 | SDA  | PB7      | 软件 I2C              |
| BH1750 | SDA  | PB8      | 软件 I2C              |
| BH1750 | SCL  | PB9      | 软件 I2C              |
| LCD    | SDA  | PB10     | 模拟 SPI 数据         |
| LCD    | SCL  | PB11     | 模拟 SPI 时钟         |
| 蜂鸣器 | OUT  | PB12     | 高电平有效            |
| 风扇   | OUT  | PB13     | 高电平有效            |
| 水泵   | OUT  | PB14     | 高电平有效            |

引脚定义位置：`stm32f103c8t6_projet/Core/Inc/main.h:60`

## 10. CMake 集成说明

业务源文件集中加入顶层 `stm32f103c8t6_projet/CMakeLists.txt`：

```text
stm32f103c8t6_projet/App/app_context.c
stm32f103c8t6_projet/App/app_control.c
stm32f103c8t6_projet/App/app_display.c
stm32f103c8t6_projet/App/app_lora.c
stm32f103c8t6_projet/App/app_sensor.c
stm32f103c8t6_projet/BSP/bsp_adc.c
stm32f103c8t6_projet/BSP/bsp_lcd.c
stm32f103c8t6_projet/BSP/bsp_lora.c
stm32f103c8t6_projet/BSP/bsp_gpio.c
stm32f103c8t6_projet/BSP/bsp_soft_i2c.c
stm32f103c8t6_projet/BSP/bsp_time.c
stm32f103c8t6_projet/Drivers_User/bh1750.c
stm32f103c8t6_projet/Drivers_User/ccs811.c
stm32f103c8t6_projet/Drivers_User/dht11.c
stm32f103c8t6_projet/Drivers_User/st7735.c
stm32f103c8t6_projet/Protocol/lora_frame.c
```

代码位置：`stm32f103c8t6_projet/CMakeLists.txt:46`

头文件目录：

```text
App
BSP
Drivers_User
Protocol
```

代码位置：`stm32f103c8t6_projet/CMakeLists.txt:50`

设计要点：

- CubeMX 生成代码通过 `add_subdirectory(cmake/stm32cubemx)` 接入。
- 用户业务代码放在独立目录，避免和 CubeMX 生成文件混在一起。
- `CMAKE_EXPORT_COMPILE_COMMANDS` 打开，便于 clangd/编辑器索引。

## 11. 业务数据流

### 11.1 周期采集到控制输出

```mermaid
sequenceDiagram
  participant SensorTask
  participant State as g_app_state
  participant ControlTask
  participant GPIO as BSP GPIO

  SensorTask->>SensorTask: 读取 DHT11/ADC/BH1750/CCS811
  SensorTask->>State: 更新 sensor 和 valid_flags
  ControlTask->>State: 读取 sensor + threshold
  ControlTask->>ControlTask: 判断阈值和回差
  ControlTask->>State: 更新 actuator 状态
  ControlTask->>GPIO: 输出水泵/风扇/补光灯
```

### 11.2 云端下发阈值到本地控制

```mermaid
sequenceDiagram
  participant Cloud as 阿里云
  participant ESP32
  participant LoraTask
  participant State as g_app_state
  participant ControlTask

  Cloud->>ESP32: property/set
  ESP32->>LoraTask: LoRa SET_THRESHOLD
  LoraTask->>LoraTask: 解析帧 + CRC 校验
  LoraTask->>LoraTask: 校验阈值范围
  LoraTask->>State: 更新 threshold
  ControlTask->>State: 读取新 threshold
  ControlTask->>ControlTask: 更新控制结果
  LoraTask->>ESP32: SENSOR_REPORT 包含新阈值
  ESP32->>Cloud: property/post
```

### 11.3 LCD 本地修改阈值

```mermaid
sequenceDiagram
  participant User as 用户按键
  participant DisplayTask
  participant Draft as draft_threshold
  participant State as g_app_state
  participant ControlTask

  User->>DisplayTask: KEY1 切到阈值页
  User->>DisplayTask: KEY4/KEY3 选择阈值
  User->>DisplayTask: KEY5 进入编辑
  User->>Draft: KEY4/KEY3 修改草稿
  User->>DisplayTask: KEY2 保存
  DisplayTask->>State: 写入 threshold
  ControlTask->>State: 使用新阈值控制执行器
```

## 12. 资源约束下的设计取舍

| 问题               | 当前做法                         | 原因                             |
| ------------------ | -------------------------------- | -------------------------------- |
| LCD 全屏刷新闪烁   | 静态骨架 + 局部数值刷新          | 减少闪烁和总线占用               |
| framebuffer 占 RAM | 不使用 framebuffer               | 128x160x2 约 40KB，超过 20KB RAM |
| 日志可能阻塞       | USART1 短日志，关键阶段输出      | 保持调试能力，同时控制阻塞时间   |
| 传感器异常         | 有效位 + 错误计数 + 安全关闭输出 | 工业场景不能信任失效数据         |
| 按键抖动           | 50ms 扫描 + 消抖 + 边沿事件      | 避免一次按键触发多次             |
| 阈值误修改         | 编辑草稿，确认后保存             | 避免半编辑状态影响控制任务       |

## 13. 当前项目验收清单

### 13.1 上电基础验收

- UART1 输出任务启动和各模块初始化状态。
- LCD 背光点亮并显示状态页。
- 执行器上电默认关闭。
- LoRa 初始化成功后周期上报。

### 13.2 传感器验收

- DHT11 温湿度有效位正常置位。
- 土壤湿度数值在 0~100 之间。
- BH1750 光照随遮挡/照射变化。
- CCS811 预热后 eCO2/TVOC 有效位正常置位。

### 13.3 控制验收

- 土壤湿度低于阈值时水泵打开，超过阈值加回差后关闭。
- 温度高于阈值时风扇打开，低于阈值减回差后关闭。
- 光照低于阈值时补光灯打开，高于阈值加回差后关闭。
- 对应传感器无效时，执行器保持关闭。

### 13.4 LCD/按键验收

- 开机默认状态页。
- `KEY1` 可切换状态页和阈值页。
- 阈值页浏览模式下 `KEY4` 上选，`KEY3` 下选。
- `KEY5` 进入编辑模式。
- 编辑模式下 `KEY4` 减小，`KEY3` 增大，支持长按连发。
- `KEY2` 保存阈值，UART1 输出 `[UI SAVE]`。
- 编辑模式下 `KEY5` 取消编辑，不保存。
- 编辑模式下 `KEY1` 不切页。

### 13.5 LoRa/云端验收

- STM32 每 2 秒发送 `SENSOR_REPORT`。
- ESP32 下发 `SET_THRESHOLD` 后 STM32 更新阈值。
- UART1 输出 `[LORA RX]` 和 `[LORA SET]`。
- 下一帧 `SENSOR_REPORT` 中阈值字段变为新值。
- `GET_STATUS` 可以触发立即上报。

## 14. 面试讲解要点

可以按下面顺序介绍：

1. 先讲工程分层：CubeMX 只做初始化，BSP 管板级硬件，驱动管芯片协议，App 管业务逻辑，Protocol 管通信帧。
2. 再讲任务划分：采集、控制、显示、通信分成 4 个 FreeRTOS 任务，周期不同、职责独立。
3. 讲统一状态模型：所有业务围绕 `g_app_state`，传感器有效位让显示、控制、上报都知道数据是否可信。
4. 讲控制安全性：传感器失效时关闭执行器，阈值控制加入回差，避免输出抖动。
5. 讲通信可靠性：LoRa 帧有帧头、版本、类型、长度、CRC、帧尾，接收端逐字节状态机解析，能从错误字节流恢复。
6. 讲资源意识：F103C8 RAM 小，所以 LCD 不用 framebuffer，日志也不做复杂队列。
7. 讲本地/远程阈值统一：LoRa 下发和 LCD 按键最终都写入同一个 `g_app_state.threshold`，控制任务无需关心阈值来源。
8. 讲可维护性：新增传感器时只需增加驱动、应用采集函数、有效位和上报字段，不需要改动控制/显示框架的大结构。

## 15. 后续可扩展方向

- 为 `g_app_state` 增加互斥锁或快照复制，进一步规范跨任务访问。
- 为 LoRa 下发增加 ACK/ERROR 响应帧，便于云端确认配置结果。
- 将阈值保存到 Flash，掉电后保留本地或远程配置。
- 增加传感器校准参数，例如土壤湿度干/湿 ADC 标定值。
- 增加看门狗和任务心跳，提高长期运行可靠性。
- 为协议层增加 PC 端单元测试，验证 CRC、编码、解析和异常帧恢复。
