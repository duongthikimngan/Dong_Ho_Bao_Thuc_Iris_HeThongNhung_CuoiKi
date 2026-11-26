#pragma once
/* ================= CHÂN GPIO (ESP32-C3 DevKitM-1) =================
 * Đổi tại đây nếu board/module của bạn khác. Kiểm tra lại pinout thực tế! */
#define PIN_ENC_A     2     /* EC11 A   (strapping, có pull-up là an toàn) */
#define PIN_DHT       3
#define PIN_I2C_SDA   4
#define PIN_I2C_SCL   5
#define PIN_TFT_SCK   6
#define PIN_TFT_MOSI  7
#define PIN_ENC_B     8     /* EC11 B   (strapping) */
#define PIN_ENC_SW    9     /* EC11 nút (BOOT) - đừng kéo xuống lúc cấp nguồn */
#define PIN_TFT_DC    10
#define PIN_RTC_SQW   18
#define PIN_BUZZER    19    /* KY-012 qua transistor */
#define PIN_LED       19    /* dùng chung với còi; tách chân nếu còn GPIO */
/* ADC1: MQ135 AO = GPIO0 (ADC_CHANNEL_0), Pin = GPIO1 (ADC_CHANNEL_1) */

/* ================= MÀN HÌNH ST7735 1.8" ================= */
#define TFT_W 160
#define TFT_H 128
#define TFT_MADCTL 0x60   /* landscape. Thử 0xA0/0xC0/0x68 nếu bị lật/đảo màu */
#define TFT_XOFF 0
#define TFT_YOFF 0
#define TFT_INVERT 0      /* 1 nếu màu bị đảo */

/* ================= THÍ NGHIỆM (đổi 0/1 để so sánh trong báo cáo) ====== */
#define USE_NOTIFY_FOR_RTC   1  /* Tuần 11-12: 0 = binary semaphore, Tuần 16: 1 = task notification */
#define EXP_NO_I2C_MUTEX     0  /* 1 = bỏ Mutex trên I2C, quan sát lỗi */
#define EXP_DHT_NO_CRITICAL  0  /* 1 = đọc DHT22 không dùng critical section */
#define EXP_TIMER_JITTER     0  /* 1 = log độ trễ timer clock */
#define EXP_STRESS_DAEMON    0  /* 1 = callback timer chạy 80 ms, xem timer khác bị trễ */

/* ================= THAM SỐ ================= */
#define ENC_STEPS_PER_NOTCH  4      /* EC11 thường 4 (hoặc 2) chuyển trạng thái/nấc */
#define ENC_REVERSE          0
#define DEBOUNCE_MS          25
#define LONGPRESS_MS         700
#define DIM_MS               15000
#define OFF_MS               30000
#define MENU_MS              20000
#define RING_TIMEOUT_MS      60000
#define SNOOZE_MS            (5 * 60 * 1000)
#define MQ_WARMUP_S          60     /* MQ135 thật nên >= 180 s */
#define CO2_DANGER_PPM       2000
#define MQ_RL_KOHM           10.0f
#define MQ_VCC               5.0f
#define MQ_DIV_RATIO         1.5f   /* chia áp 10k+20k: Vao = Vadc * 1.5 */
#define MQ_R0_DEFAULT        30.0f
#define BAT_DIV_RATIO        2.0f   /* chia áp 100k/100k */
