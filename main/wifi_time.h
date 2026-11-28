#pragma once
#include <stdbool.h>
#include "app.h"

extern volatile bool g_time_valid; /* true khi giờ đã đồng bộ (hoặc chỉnh tay) */
void wifi_time_start(void);
bool time_now(rtc_time_t *t); /* giờ địa phương, trả về g_time_valid */