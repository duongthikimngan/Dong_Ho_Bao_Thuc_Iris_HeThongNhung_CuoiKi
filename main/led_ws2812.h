#pragma once
#include <stdint.h>
#include "esp_err.h"

#define LED_STRIP_GPIO 19
#define LED_STRIP_COUNT 8
#define LED_MAX_BRIGHT 64 /* 0..255, ~25% de tiet kiem pin */

esp_err_t led_init(void);
void led_fill(uint8_t r, uint8_t g, uint8_t b, uint8_t count); /* sang `count` LED dau */
void led_off(void);
void led_rainbow(uint8_t phase); /* cau vong tren ca dai, phase doi mau */