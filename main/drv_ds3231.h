#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
typedef struct { uint8_t h, m, s, dow, day, mon; uint16_t year; } rtc_time_t;
esp_err_t ds3231_init(void);
esp_err_t ds3231_get_time(rtc_time_t *t);
esp_err_t ds3231_set_time(const rtc_time_t *t);
esp_err_t ds3231_set_alarm1(uint8_t h, uint8_t m, bool en);  /* báo thức  : khớp giờ:phút:00 */
esp_err_t ds3231_set_alarm2(uint8_t h, uint8_t m, bool en);  /* bắt đầu hẹn giờ thực tế */
esp_err_t ds3231_read_clear_flags(uint8_t *flags);           /* bit0 = A1F, bit1 = A2F */
bool      ds3231_lost_power(void);
