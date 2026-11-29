#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "freertos/timers.h"
#include "app_config.h"
#include "drv_ds3231.h"

/* ---------- Event group trạng thái (Tuần 15) ---------- */
#define EV_RTC_READY      (1u << 0)
#define EV_SENSOR_READY   (1u << 1)
#define EV_TFT_READY      (1u << 2)
#define EV_WARMING_UP     (1u << 3)
#define EV_ALARM_RINGING  (1u << 4)
#define EV_TIMER_RUNNING  (1u << 5)
#define EV_TIMER_DONE     (1u << 6)
#define EV_SCHED_ACTIVE   (1u << 7)
#define EV_SCHED_END      (1u << 8)
#define EV_SCHED_BEEP     (1u << 9)
#define EV_CO2_WARN       (1u << 10)
#define EV_CO2_DANGER     (1u << 11)
#define EV_BAT_LOW        (1u << 12)
#define RING_MASK   (EV_ALARM_RINGING | EV_TIMER_DONE | EV_SCHED_END | EV_SCHED_BEEP)
#define ALERT_MASK  (RING_MASK | EV_CO2_WARN | EV_CO2_DANGER)

/* ---------- Event group đồng bộ khởi động (xEventGroupSync) ---------- */
#define BOOT_RTC     (1u << 0)
#define BOOT_SENSOR  (1u << 1)
#define BOOT_DISPLAY (1u << 2)
#define BOOT_UI      (1u << 3)
#define BOOT_BUZZER  (1u << 4)
#define BOOT_EVENT   (1u << 5)
#define BOOT_ALL     0x3Fu

/* ---------- Task notification bits (Tuần 16) ---------- */
#define N_ALARM1      (1u << 0)   /* từ rtc_task */
#define N_ALARM2      (1u << 1)
#define N_CD_DONE     (1u << 2)   /* từ callback timer */
#define N_SNOOZE_DONE (1u << 3)
#define N_RING_TO     (1u << 4)
#define N_SCHED_END   (1u << 5)
#define N_STOP        (1u << 6)   /* từ UI */
#define N_SNOOZE      (1u << 7)
#define N_CFG         (1u << 8)
#define S_DHT         (1u << 0)   /* gửi tới sensor_task */
#define S_MQ          (1u << 1)
#define S_BAT         (1u << 2)
#define S_WARM_DONE   (1u << 3)
#define S_CAL         (1u << 4)

typedef enum { T_CLOCK = 1, T_DHT, T_MQ, T_BAT, T_BLINK, T_BEEP, T_CD, T_SNOOZE, T_RING_TO,
               T_DIM, T_OFF, T_MENU, T_DEBOUNCE, T_LONG, T_WARMUP, T_SCHED_END } timer_id_t;

typedef enum { UI_TICK, UI_ROT, UI_PRESS, UI_LONG, UI_DIM, UI_OFF, UI_MENU_TO, UI_WAKE, UI_REFRESH } ui_type_t;
typedef struct { ui_type_t type; int d; } ui_evt_t;
typedef struct { int8_t dir; int64_t t_us; } enc_evt_t;

typedef struct {
    uint8_t al_h, al_m, al_on;
    uint8_t sc_sh, sc_sm, sc_eh, sc_em, sc_on;
    uint8_t fmt12;
    uint16_t co2_thr;
    float mq_r0;
} cfg_t;

typedef struct { float temp, hum; int co2, batt_pct, batt_mv; bool dht_ok, co2_ok; } sensors_t;

typedef struct {                 /* "yêu cầu vẽ" gửi cho Display gatekeeper */
    uint8_t mode, sel, dim, cd_state;
    uint8_t h, m, s, cd_m, cd_s;
    uint32_t flags, sched_rem_s;
    cfg_t cfg;
    sensors_t sn;
} view_t;

#define LOG_MSG_LEN 96

/* ---------- đối tượng dùng chung ---------- */
extern EventGroupHandle_t ev_boot, ev_state;
extern SemaphoreHandle_t i2c_mutex, cfg_mutex, sem_rtc, sem_enc;
extern QueueHandle_t q_ui, q_enc, q_disp, q_log;
extern TaskHandle_t h_rtc, h_event, h_clock, h_sensor, h_buzzer, h_ui, h_enc, h_display, h_log;
extern TimerHandle_t t_clock, t_dht, t_mq, t_bat, t_blink, t_beep, t_cd, t_snooze, t_ring_to,
                     t_dim, t_off, t_menu, t_debounce, t_long, t_warmup, t_sched_end;
extern portMUX_TYPE g_mux;
extern sensors_t g_sensors;
extern rtc_time_t g_time;
extern volatile uint8_t g_blink;
extern volatile uint32_t g_enc_isr_cnt, g_enc_task_cnt;

static inline void i2c_lock(void)   { if (!EXP_NO_I2C_MUTEX) xSemaphoreTake(i2c_mutex, portMAX_DELAY); }
static inline void i2c_unlock(void) { if (!EXP_NO_I2C_MUTEX) xSemaphoreGive(i2c_mutex); }

/* cấu hình (bảo vệ bằng Mutex) */
cfg_t *cfg_lock(void);
void   cfg_unlock(void);
void   cfg_get(cfg_t *out);
void   cfg_save(void);
void   log_post(const char *fmt, ...);
void   rtc_adjust(int dh, int dm);

void app_timers_create(void);
void app_timers_start(void);
void sw_deferred(void *arg, uint32_t v);
void isr_install(void);

void rtc_task(void *);   void event_task(void *);  void clock_task(void *);
void enc_task(void *);   void ui_task(void *);
void sensor_task(void *); void buzzer_task(void *);
void display_task(void *); void log_task(void *);
