# Desk Clock – FreeRTOS (ESP32-C3, ESP-IDF v6.0.2)

Đồng hồ để bàn: giờ (DS3231), báo thức, đếm ngược, hẹn giờ theo giờ thực, nhiệt độ/độ ẩm (DHT22),
eCO2 (MQ135), % pin, TFT ST7735 1.8" + encoder EC11, còi KY-012 + LED.

## Build
    idf.py set-target esp32c3
    idf.py build flash monitor

## Điều khiển
Xoay = đổi giá trị | Nhấn ngắn = trường kế / start-pause | Nhấn giữ = đổi chế độ
(MONITOR > ALARM > COUNTDOWN > SCHEDULE > SETTINGS). Khi chuông kêu: nhấn = tắt, giữ = snooze 5 phút.

## Đấu dây
Xem `main/app_config.h` (GPIO2 EncA, 3 DHT, 4 SDA, 5 SCL, 6 SCK, 7 MOSI, 8 EncB, 9 SW, 10 DC,
18 SQW, 19 còi+LED, ADC: GPIO0 MQ135 qua chia áp 10k/20k, GPIO1 pin qua 100k/100k).
TFT: CS nối GND, RST nối 3V3, BL nối 3V3. DS3231 + MQ135 cần 5 V (boost), chung GND.

## Bản đồ kiến thức Tuần 10-16
| Tuần | Nội dung | Vị trí trong code |
|---|---|---|
| 10 | Auto-reload / one-shot, callback dùng chung theo Timer ID, Start/Stop/Reset/ChangePeriod, Daemon task + command queue | `app_timers.c`, `sdkconfig.defaults`, `task_ui.c` (countdown, pause/resume), `task_events.c` (`sched_check`, `ring_start`) |
| 11-12 | ISR-safe API, binary semaphore, deferred processing | `app_isr.c` (`sqw_isr`), `task_events.c` (`rtc_task`) |
| 13 | Counting semaphore, queue trong ISR, centralized deferred (`xTimerPendFunctionCallFromISR`) | `app_isr.c` (`enc_isr`, `sw_isr`), `task_ui.c` (`enc_task`), `app_timers.c` (`sw_deferred`, debounce) |
| 14 | Critical section, Mutex | `drv_dht22.c`, `g_mux` (g_time, g_sensors, bộ đếm), `i2c_mutex`, `cfg_mutex` (`main.c`) |
| 15 | Gatekeeper, Event group, `xEventGroupSync`, chờ AND/OR | `task_gate.c`, `log_post`, `ev_state`, `ev_boot`, `buzzer_task`, `clock_task` |
| 16 | Task notification | `event_task`, `sensor_task`, timer callbacks, `USE_NOTIFY_FOR_RTC` |

## Thí nghiệm (app_config.h)
`USE_NOTIFY_FOR_RTC` (semaphore vs notification) | `EXP_NO_I2C_MUTEX` | `EXP_DHT_NO_CRITICAL` |
`EXP_TIMER_JITTER` | `EXP_STRESS_DAEMON`. Đổi độ ưu tiên Daemon bằng `CONFIG_FREERTOS_TIMER_TASK_PRIORITY`.

## Lưu ý
- Code CHƯA được biên dịch/chạy thử trên phần cứng. Có thể cần chỉnh nhỏ theo API của ESP-IDF v6.0.2.
- MQ135 chỉ ước tính eCO2; cần burn-in và hiệu chuẩn R0 (Settings > CAL R0 ngoài trời thoáng).
- Nếu board không lộ GPIO18/19, đổi chân trong `app_config.h`.
# Dong_Ho_Bao_Thuc_Iris_HeThongNhung_CuoiKi
