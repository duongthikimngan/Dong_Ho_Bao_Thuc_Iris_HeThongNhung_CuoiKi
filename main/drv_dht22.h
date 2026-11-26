#pragma once
#include "esp_err.h"
esp_err_t dht22_init(void);
esp_err_t dht22_read(float *temp_c, float *hum_pct);
