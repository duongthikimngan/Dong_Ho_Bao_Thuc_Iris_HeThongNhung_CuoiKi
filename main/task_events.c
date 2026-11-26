/* rtc_task   : "task xử lý ngắt" cho SQW (deferred interrupt processing)
 * event_task : quản lý báo thức / hẹn giờ / chuông, nhận mọi sự kiện bằng task notification
 * clock_task : đọc giờ DS3231, đẩy tick cho UI */
#include <stdlib.h>
#include "app.h"

void rtc_adjust(int dh, int dm) {
    rtc_time_t t;
    i2c_lock();
    if (ds3231_get_time(&t) == ESP_OK) {
        t.h = (t.h + dh + 24) % 24; t.m = (t.m + dm + 60) % 60;
        ds3231_set_time(&t);
    }
    i2c_unlock();
}

/* ---------------- rtc_task ---------------- */
void rtc_task(void *arg) {
    if (ds3231_init() == ESP_OK) {
        rtc_time_t t;
        if (ds3231_lost_power()) {                 /* mất pin CR2032: đặt giờ mặc định */
            t = (rtc_time_t){ .h = 12, .m = 0, .s = 0, .dow = 1, .day = 1, .mon = 1, .year = 2026 };
            ds3231_set_time(&t);
        }
        xEventGroupSetBits(ev_state, EV_RTC_READY);
    } else log_post("ERR: DS3231 not found");
    /* TUẦN 15: xEventGroupSync - rendezvous, tất cả task sẵn sàng rồi mới chạy tiếp */
    xEventGroupSync(ev_boot, BOOT_RTC, BOOT_ALL, portMAX_DELAY);

    for (;;) {
#if USE_NOTIFY_FOR_RTC
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(2000));         /* timeout: kiểm tra cờ phòng hờ */
#else
        xSemaphoreTake(sem_rtc, pdMS_TO_TICKS(2000));
#endif
        uint8_t fl = 0;
        i2c_lock(); ds3231_read_clear_flags(&fl); i2c_unlock();
        if (fl & 1) xTaskNotify(h_event, N_ALARM1, eSetBits);
        if (fl & 2) xTaskNotify(h_event, N_ALARM2, eSetBits);
    }
}

/* ---------------- clock_task ---------------- */
void clock_task(void *arg) {
    /* TUẦN 15: chờ NHIỀU bit (AND) trong event group */
    xEventGroupWaitBits(ev_state, EV_RTC_READY | EV_TFT_READY | EV_SENSOR_READY, pdFALSE, pdTRUE, portMAX_DELAY);
    uint8_t last = 255;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);               /* mỗi 250 ms từ t_clock */
        rtc_time_t t;
        i2c_lock(); esp_err_t e = ds3231_get_time(&t); i2c_unlock();
        if (e != ESP_OK) continue;
        portENTER_CRITICAL(&g_mux); g_time = t; portEXIT_CRITICAL(&g_mux);   /* Tuần 14 */
        if (t.s != last) { last = t.s; ui_evt_t ev = { UI_TICK, 0 }; xQueueSend(q_ui, &ev, 0); }
    }
}

/* ---------------- event_task ---------------- */
static void program_rtc(void) {
    cfg_t c; cfg_get(&c);
    i2c_lock();
    ds3231_set_alarm1(c.al_h, c.al_m, c.al_on);    /* Alarm1 = báo thức */
    ds3231_set_alarm2(c.sc_sh, c.sc_sm, c.sc_on);  /* Alarm2 = bắt đầu hẹn giờ thực tế */
    i2c_unlock();
}

static void ring_start(uint32_t bits, uint32_t timeout_ms) {
    xEventGroupSetBits(ev_state, bits);
    xTimerChangePeriod(t_ring_to, pdMS_TO_TICKS(timeout_ms), 0);   /* đổi chu kỳ + khởi động */
    ui_evt_t w = { UI_WAKE, 0 }; xQueueSend(q_ui, &w, 0);
}
static void ring_stop(void) {
    xTimerStop(t_ring_to, 0);
    xEventGroupClearBits(ev_state, RING_MASK);
}

/* Hẹn giờ THỰC TẾ: nếu hiện tại nằm trong [bắt đầu, kết thúc) thì chạy one-shot t_sched_end
 * với chu kỳ = (giờ kết thúc - giờ RTC hiện tại). Cũng dùng để phục hồi sau mất điện. */
static void sched_check(bool beep) {
    cfg_t c; cfg_get(&c);
    rtc_time_t t; i2c_lock(); esp_err_t e = ds3231_get_time(&t); i2c_unlock();
    if (e != ESP_OK) return;
    int now = t.h * 3600 + t.m * 60 + t.s, a = c.sc_sh * 3600 + c.sc_sm * 60, b = c.sc_eh * 3600 + c.sc_em * 60;
    bool in = c.sc_on && a != b && ((a < b) ? (now >= a && now < b) : (now >= a || now < b));
    if (in) {
        int rem = b - now; if (rem <= 0) rem += 86400;
        xTimerChangePeriod(t_sched_end, pdMS_TO_TICKS((uint32_t)rem * 1000u), 0);
        if (!(xEventGroupGetBits(ev_state) & EV_SCHED_ACTIVE)) {
            xEventGroupSetBits(ev_state, EV_SCHED_ACTIVE);
            if (beep) ring_start(EV_SCHED_BEEP, 1500);
            log_post("Schedule start, %d s left", rem);
        }
    } else {
        xTimerStop(t_sched_end, 0);
        xEventGroupClearBits(ev_state, EV_SCHED_ACTIVE);
    }
}

void event_task(void *arg) {
    xEventGroupSync(ev_boot, BOOT_EVENT, BOOT_ALL, portMAX_DELAY);
    program_rtc();
    sched_check(false);
    uint32_t n;
    for (;;) {
        xTaskNotifyWait(0, 0xFFFFFFFF, &n, portMAX_DELAY);    /* nhận nhiều nguồn trong 1 giá trị */
        if (n & N_CFG) { program_rtc(); sched_check(false); }
        if (n & N_ALARM1) {
            cfg_t c; cfg_get(&c);
            if (c.al_on) { xTimerStop(t_snooze, 0); ring_start(EV_ALARM_RINGING, RING_TIMEOUT_MS); log_post("ALARM!"); }
        }
        if (n & N_SNOOZE_DONE) { ring_start(EV_ALARM_RINGING, RING_TIMEOUT_MS); log_post("Snooze over"); }
        if (n & N_ALARM2) sched_check(true);
        if (n & N_CD_DONE) {
            xEventGroupClearBits(ev_state, EV_TIMER_RUNNING);
            ring_start(EV_TIMER_DONE, RING_TIMEOUT_MS); log_post("Countdown done");
        }
        if (n & N_SCHED_END) {
            xEventGroupClearBits(ev_state, EV_SCHED_ACTIVE);
            ring_start(EV_SCHED_END, 10000); log_post("Schedule end");
        }
        if (n & N_SNOOZE) {
            bool al = xEventGroupGetBits(ev_state) & EV_ALARM_RINGING;
            ring_stop();
            if (al) { xTimerChangePeriod(t_snooze, pdMS_TO_TICKS(SNOOZE_MS), 0); log_post("Snooze %d min", SNOOZE_MS / 60000); }
        }
        if (n & (N_STOP | N_RING_TO)) ring_stop();
    }
}
