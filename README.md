# Desk Clock – FreeRTOS (ESP32-C3, ESP-IDF v6.0.2)

Đồng hồ báo thức: báo thức, đếm ngược, hẹn giờ theo giờ thực, nhiệt độ/độ ẩm (DHT22),
eCO2 (MQ135), % pin, TFT ST7735 1.8" + encoder EC11, còi KY-012 + LED(WS2812)

## Build
    idf.py set-target esp32c3
    idf.py build flash monitor

## Điều khiển
Xoay = đổi giá trị | Nhấn ngắn = trường kế / start-pause | Nhấn giữ = đổi chế độ
(MONITOR > ALARM > COUNTDOWN > SCHEDULE > SETTINGS). Khi chuông kêu: nhấn = tắt, giữ = snooze 5 phút.

## Đấu dây (ESP32-C3 DevKitM-1)
| Thiết bị | Chân thiết bị | ESP32-C3 / nguồn |
|---|---|---|
| TFT ST7735 1.8 inch | SCK/SCL | GPIO6 |
|  | SDA/MOSI | GPIO7 |
|  | CS | GPIO5 |
|  | DC/A0 | GPIO10 |
|  | RST | GPIO4 |
|  | BL, VCC, GND | 3V3, 3V3, GND |
| Encoder EC11 | A, B, PUSH | GPIO2, GPIO8, GPIO9 |
|  | chân chung | GND |
| DHT22 | DATA, VCC, GND | GPIO3, 3V3, GND |
| MQ135 module | AO qua cầu chia áp 6.3k/5.8k, VCC, GND | GPIO0, 5V, GND |
| Đo pin | điểm giữa cầu chia áp 100k/100k | GPIO1 |
| KY-012 | chân SIG | GPIO18 |
| WS2812, 8 LED | DIN | GPIO19 |
|  | nguồn LED | 5V riêng và GND chung |

MQ135 cấp 5V. Nối AO qua cầu chia áp: AO -> điện trở trên 6.3 kΩ -> GPIO0 -> điện trở dưới 5.8 kΩ -> GND. Hệ số MQ_DIV_RATIO=2.09; khi AO=5V, GPIO0 nhận khoảng 2.4V. Cần để cảm biến ổn định và hiệu chuẩn R0 trước khi tin vào cảnh báo eCO2. Nếu cảm biến DHT22 là loại rời, thêm điện trở kéo lên 4.7–10k từ DATA lên 3V3. Với mạch đo pin, nối pin+ qua 100k tới GPIO1, rồi thêm 100k từ GPIO1 xuống GND; pin− nối GND. Không nối pin trực tiếp vào GPIO1.

Nối chung GND các module. Không cấp WS2812 từ chân 3V3; nên có điện trở 330–470 ohm nối tiếp DATA và bộ chuyển mức logic 3.3V sang 5V. GPIO18/19 dùng cho USB Serial/JTAG mặc định trên ESP32-C3 nên việc dùng làm còi/LED có thể ảnh hưởng USB-JTAG. GPIO2/8/9 là chân cấu hình khởi động; tránh giữ PUSH khi bật nguồn. DS3231 hiện chưa đấu; đồng hồ lấy giờ qua Wi-Fi/SNTP.

## Bản đồ kiến thức Tuần 10-16
| Tuần | Nội dung | Vị trí trong code |
|---|---|---|
| 10 | Auto-reload / one-shot, callback dùng chung theo Timer ID, Start/Stop/Reset/ChangePeriod, Daemon task + command queue | `app_timers.c`, `sdkconfig.defaults`, `task_ui.c` (countdown, pause/resume), `task_events.c` (`sched_check`, `ring_start`) |
| 11-12 | ISR-safe API, queue/semaphore và xử lý nút trì hoãn | `app_isr.c` (encoder/nút ISR), `app_timers.c` (deferred button handling) |
| 13 | Counting semaphore, queue trong ISR, centralized deferred (`xTimerPendFunctionCallFromISR`) | `app_isr.c` (`enc_isr`, `sw_isr`), `task_ui.c` (`enc_task`), `app_timers.c` (`sw_deferred`, debounce) |
| 14 | Critical section, Mutex | `drv_dht22.c`, `g_mux` (g_time, g_sensors, bộ đếm), `cfg_mutex` (`main.c`) |
| 15 | Gatekeeper, Event group, `xEventGroupSync`, chờ AND/OR | `task_gate.c`, `log_post`, `ev_state`, `ev_boot`, `buzzer_task`, `clock_task` |
| 16 | Task notification | `task_events.c`, `task_sensor.c`, `app_timers.c` (notification từ timer và task) |

## Thí nghiệm (app_config.h)
`EXP_DHT_NO_CRITICAL`, `EXP_TIMER_JITTER`, `EXP_STRESS_DAEMON`. Đổi độ ưu tiên Daemon bằng `CONFIG_FREERTOS_TIMER_TASK_PRIORITY`.

## Lưu ý
- Code CHƯA được biên dịch/chạy thử trên phần cứng. Có thể cần chỉnh nhỏ theo API của ESP-IDF v6.0.2.
- MQ135 chỉ ước tính eCO2; cần burn-in và hiệu chuẩn R0 (Settings > CAL R0 ngoài trời thoáng).
- Nếu board không lộ GPIO18/19, đổi chân trong `app_config.h`.
# Dong_Ho_Bao_Thuc_Iris_HeThongNhung_CuoiKi
