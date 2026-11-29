/* rtc_task   : khởi động Wi-Fi + SNTP (thay DS3231), xong thì tự xoá
 * event_task : quản lý báo thức / hẹn giờ / chuông, nhận mọi sự kiện bằng task notification
 * clock_task : đọc giờ hệ thống mỗi 250 ms, so báo thức mỗi phút, đẩy tick cho UI */
#include <stdlib.h>
#include <time.h>
#include <sys/time.h>
#include "app.h"
#include "wifi_time.h"

/* Chỉnh giờ tay (dùng khi offline). Lần đồng bộ SNTP kế tiếp sẽ ghi đè. */
void rtc_adjust(int dh, int dm)
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    tm.tm_hour = (tm.tm_hour + dh + 24) % 24;
    tm.tm_min = (tm.tm_min + dm + 60) % 60;
    struct timeval tv = {.tv_sec = mktime(&tm), .tv_usec = 0};
    settimeofday(&tv, NULL);
    g_time_valid = true;
}

/* ---------------- rtc_task (giờ chỉ còn là khởi động Wi-Fi) ---------------- */
void rtc_task(void *arg)
{
    wifi_time_start();
    xEventGroupSetBits(ev_state, EV_RTC_READY); /* không chờ Wi-Fi để UI không bị treo lúc khởi động */
    xEventGroupSync(ev_boot, BOOT_RTC, BOOT_ALL, portMAX_DELAY);
    vTaskDelete(NULL);
}

/* ---------------- clock_task ---------------- */
static void check_alarms(const rtc_time_t *t)
{
    cfg_t c;
    cfg_get(&c);
    if (c.al_on && t->h == c.al_h && t->m == c.al_m)
        xTaskNotify(h_event, N_ALARM1, eSetBits);
    if (c.sc_on && t->h == c.sc_sh && t->m == c.sc_sm)
        xTaskNotify(h_event, N_ALARM2, eSetBits);
}

void clock_task(void *arg)
{
    xEventGroupWaitBits(ev_state, EV_TFT_READY | EV_SENSOR_READY, pdFALSE, pdTRUE, portMAX_DELAY);
    uint8_t last = 255;
    for (;;)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        time_t now;
        time(&now);
        struct tm tm;
        localtime_r(&now, &tm);
        rtc_time_t t = {.h = tm.tm_hour, .m = tm.tm_min, .s = tm.tm_sec, .day = tm.tm_mday, .mon = tm.tm_mon + 1, .year = tm.tm_year + 1900};
        portENTER_CRITICAL(&g_mux);
        g_time = t;
        portEXIT_CRITICAL(&g_mux);
        if (t.s != last)
        {
            last = t.s;
            if (g_time_valid && t.s == 0)
                check_alarms(&t);
            ui_evt_t ev = {UI_TICK, 0};
            xQueueSend(q_ui, &ev, 0);
        }
    }
}

/* ---------------- event_task ---------------- */
static void ring_start(uint32_t bits, uint32_t timeout_ms)
{
    xEventGroupSetBits(ev_state, bits);
    xTimerChangePeriod(t_ring_to, pdMS_TO_TICKS(timeout_ms), 0);
    ui_evt_t w = {UI_WAKE, 0};
    xQueueSend(q_ui, &w, 0);
}
static void ring_stop(void)
{
    xTimerStop(t_ring_to, 0);
    xEventGroupClearBits(ev_state, RING_MASK);
}

static void sched_check(bool beep)
{
    cfg_t c;
    cfg_get(&c);
    rtc_time_t t;
    if (!time_now(&t))
        return; /* chưa có giờ đúng thì chưa xét */
    int now = t.h * 3600 + t.m * 60 + t.s, a = c.sc_sh * 3600 + c.sc_sm * 60, b = c.sc_eh * 3600 + c.sc_em * 60;
    bool in = c.sc_on && a != b && ((a < b) ? (now >= a && now < b) : (now >= a || now < b));
    if (in)
    {
        int rem = b - now;
        if (rem <= 0)
            rem += 86400;
        xTimerChangePeriod(t_sched_end, pdMS_TO_TICKS((uint32_t)rem * 1000u), 0);
        if (!(xEventGroupGetBits(ev_state) & EV_SCHED_ACTIVE))
        {
            xEventGroupSetBits(ev_state, EV_SCHED_ACTIVE);
            if (beep)
                ring_start(EV_SCHED_BEEP, 1500);
            log_post("Schedule start, %d s left", rem);
        }
    }
    else
    {
        xTimerStop(t_sched_end, 0);
        xEventGroupClearBits(ev_state, EV_SCHED_ACTIVE);
    }
}

void event_task(void *arg)
{
    xEventGroupSync(ev_boot, BOOT_EVENT, BOOT_ALL, portMAX_DELAY);
    sched_check(false);
    uint32_t n;
    for (;;)
    {
        xTaskNotifyWait(0, 0xFFFFFFFF, &n, portMAX_DELAY);
        if (n & N_CFG)
            sched_check(false); /* cũng được gọi sau khi SNTP đồng bộ */
        if (n & N_ALARM1)
        {
            cfg_t c;
            cfg_get(&c);
            if (c.al_on)
            {
                xTimerStop(t_snooze, 0);
                ring_start(EV_ALARM_RINGING, RING_TIMEOUT_MS);
                log_post("ALARM!");
            }
        }
        if (n & N_SNOOZE_DONE)
        {
            ring_start(EV_ALARM_RINGING, RING_TIMEOUT_MS);
            log_post("Snooze over");
        }
        if (n & N_ALARM2)
            sched_check(true);
        if (n & N_CD_DONE)
        {
            xEventGroupClearBits(ev_state, EV_TIMER_RUNNING);
            ring_start(EV_TIMER_DONE, RING_TIMEOUT_MS);
            log_post("Countdown done");
        }
        if (n & N_SCHED_END)
        {
            xEventGroupClearBits(ev_state, EV_SCHED_ACTIVE);
            ring_start(EV_SCHED_END, 10000);
            log_post("Schedule end");
        }
        if (n & N_SNOOZE)
        {
            bool al = xEventGroupGetBits(ev_state) & EV_ALARM_RINGING;
            ring_stop();
            if (al)
            {
                xTimerChangePeriod(t_snooze, pdMS_TO_TICKS(SNOOZE_MS), 0);
                log_post("Snooze %d min", SNOOZE_MS / 60000);
            }
        }
        if (n & (N_STOP | N_RING_TO))
            ring_stop();
    }
}
