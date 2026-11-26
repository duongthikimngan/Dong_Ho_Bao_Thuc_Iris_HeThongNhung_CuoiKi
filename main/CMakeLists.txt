idf_component_register(
    SRCS "main.c" "app_timers.c" "app_isr.c"
         "task_events.c" "task_ui.c" "task_sensor.c" "task_gate.c"
         "drv_ds3231.c" "drv_dht22.c" "drv_tft.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_gpio esp_driver_spi esp_driver_i2c esp_adc
             nvs_flash esp_timer esp_rom freertos)
