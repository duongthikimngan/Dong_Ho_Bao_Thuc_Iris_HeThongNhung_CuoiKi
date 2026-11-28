#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "nvs_flash.h"
#include "nvs.h"
#include "app.h"
#include <stdlib.h>
#include <time.h>

EventGroupHandle_t ev_boot, ev_state;
SemaphoreHandle_t i2c_mutex, cfg_mutex, sem_rtc, sem_enc;
QueueHandle_t q_ui, q_enc, q_disp, q_log;
TaskHandle_t h_rtc, h_event, h_clock, h_sensor, h_buzzer, h_ui, h_enc, h_display, h_log;
portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;
sensors_t g_sensors;
rtc_time_t g_time;
volatile uint8_t g_blink;
volatile uint32_t g_enc_isr_cnt, g_enc_task_cnt;

static cfg_t g_cfg;
static const cfg_t CFG_DEF = {.al_h = 7, .al_m = 0, .al_on = 0, .sc_sh = 19, .sc_sm = 0, .sc_eh = 21, .sc_em = 0, .sc_on = 0, .fmt12 = 0, .co2_thr = 1000, .mq_r0 = MQ_R0_DEFAULT};

/* ---- TUẦN 14: Mutex bảo vệ cấu hình (UI ghi, Event/Sensor đọc) ---- */
cfg_t *cfg_lock(void)
{
    xSemaphoreTake(cfg_mutex, portMAX_DELAY);
    return &g_cfg;
}
void cfg_unlock(void) { xSemaphoreGive(cfg_mutex); }
void cfg_get(cfg_t *o)
{
    xSemaphoreTake(cfg_mutex, portMAX_DELAY);
    *o = g_cfg;
    xSemaphoreGive(cfg_mutex);
}

static void cfg_load(void)
{
    g_cfg = CFG_DEF;
    nvs_handle_t h;
    cfg_t t;
    size_t n = sizeof t;
    if (nvs_open("deskclk", NVS_READONLY, &h) == ESP_OK)
    {
        if (nvs_get_blob(h, "cfg", &t, &n) == ESP_OK && n == sizeof t)
            g_cfg = t;
        nvs_close(h);
    }
}
void cfg_save(void)
{
    cfg_t c;
    cfg_get(&c);
    nvs_handle_t h;
    if (nvs_open("deskclk", NVS_READWRITE, &h) == ESP_OK)
    {
        nvs_set_blob(h, "cfg", &c, sizeof c);
        nvs_commit(h);
        nvs_close(h);
    }
}

/* ---- TUẦN 15: gatekeeper log - mọi task gửi chuỗi qua queue, chỉ log_task chạm UART ---- */
void log_post(const char *fmt, ...)
{
    if (!q_log)
        return;
    char b[LOG_MSG_LEN];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    xQueueSend(q_log, b, 0);
}

void app_main(void)
{
    setenv("TZ", "ICT-7", 1);
    tzset();
    esp_err_t r = nvs_flash_init();
    if (r == ESP_ERR_NVS_NO_FREE_PAGES || r == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        nvs_flash_erase();
        nvs_flash_init();
    }

    ev_boot = xEventGroupCreate();
    ev_state = xEventGroupCreate();
    i2c_mutex = xSemaphoreCreateMutex();
    cfg_mutex = xSemaphoreCreateMutex();
    sem_rtc = xSemaphoreCreateBinary();        /* Tuần 11-12 */
    sem_enc = xSemaphoreCreateCounting(32, 0); /* Tuần 13 */
    q_ui = xQueueCreate(16, sizeof(ui_evt_t));
    q_enc = xQueueCreate(32, sizeof(enc_evt_t));
    q_disp = xQueueCreate(1, sizeof(view_t));
    q_log = xQueueCreate(16, LOG_MSG_LEN);
    cfg_load();
    app_timers_create();

    xTaskCreate(log_task, "log", 3072, NULL, 1, &h_log);
    xTaskCreate(display_task, "display", 4096, NULL, 2, &h_display);
    xTaskCreate(sensor_task, "sensor", 4096, NULL, 3, &h_sensor);
    xTaskCreate(buzzer_task, "buzzer", 3072, NULL, 3, &h_buzzer);
    xTaskCreate(ui_task, "ui", 4096, NULL, 4, &h_ui);
    xTaskCreate(clock_task, "clock", 3072, NULL, 4, &h_clock);
    xTaskCreate(event_task, "event", 4096, NULL, 5, &h_event);
    xTaskCreate(enc_task, "enc", 2560, NULL, 7, &h_enc);
    xTaskCreate(rtc_task, "rtc", 4096, NULL, 8, &h_rtc);

    isr_install(); /* sau khi task đã tồn tại (ISR cần handle) */
    app_timers_start();
    log_post("Desk clock started (FreeRTOS Tuan 10-16)");
}
