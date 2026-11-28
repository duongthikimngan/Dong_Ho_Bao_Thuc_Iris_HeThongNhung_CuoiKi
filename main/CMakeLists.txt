idf_component_register(
    SRCS "led_ws2812.c" "main.c" "app_timers.c" "app_isr.c"
         "task_events.c" "task_ui.c" "task_sensor.c" "task_gate.c"
         "wifi_time.c" "drv_dht22.c" "drv_tft.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_gpio esp_driver_spi esp_driver_i2c esp_driver_rmt esp_adc
             nvs_flash esp_timer esp_rom freertos esp_wifi esp_netif esp_event)