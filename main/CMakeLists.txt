idf_component_register(SRCS "station_example_main.c"
                            "lora_uart_monitor.c"
                            "lora_protocol.c"
                            "aliyun_mqtt.c"
                    PRIV_REQUIRES esp_wifi nvs_flash esp_driver_gpio esp_driver_uart mqtt json mbedtls
                    INCLUDE_DIRS ".")
