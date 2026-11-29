/* ===== TUẦN 10: SOFTWARE TIMER =====
 * - Một callback dùng chung cho mọi timer, phân biệt bằng Timer ID (Ví dụ 14, 15)
 * - Auto-reload: clock, dht, mq, bat, blink, beep
 * - One-shot: countdown, snooze, ring timeout, dim, off, menu, debounce, longpress, warmup, sched_end
 * - Callback chạy trong Daemon (Timer Service) task => KHÔNG chặn, KHÔNG I2C, KHÔNG vẽ TFT.
 *   Callback chỉ notify / đẩy queue. */
#include "app.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"

TimerHandle_t t_clock, t_dht, t_mq, t_bat, t_blink, t_beep, t_cd, t_snooze, t_ring_to,
    t_dim, t_off, t_menu, t_debounce, t_long, t_warmup, t_sched_end;

static bool s_pressed, s_long_fired;

static void post_ui(ui_type_t t)
{
    ui_evt_t e = {t, 0};
    xQueueSend(q_ui, &e, 0);
}

static void timer_cb(TimerHandle_t t)
{
    switch ((intptr_t)pvTimerGetTimerID(t))
    {
    case T_CLOCK:
#if EXP_TIMER_JITTER
    {
        static TickType_t last;
        TickType_t n = xTaskGetTickCount();
        if (last && (n - last) > 255)
        {
            log_post("clock jitter: %u ms", (unsigned)(n - last));
        }
        last = n;
    }
#endif
        xTaskNotifyGive(h_clock);
        break;
    case T_DHT:
        xTaskNotify(h_sensor, S_DHT, eSetBits);
        break;
    case T_MQ:
#if EXP_STRESS_DAEMON
        esp_rom_delay_us(80000); /* mô phỏng callback nặng -> các timer khác bị trễ */
#endif
        xTaskNotify(h_sensor, S_MQ, eSetBits);
        break;
    case T_BAT:
        xTaskNotify(h_sensor, S_BAT, eSetBits);
        break;
    case T_WARMUP:
        xTaskNotify(h_sensor, S_WARM_DONE, eSetBits);
        break;
    case T_BLINK:
        g_blink ^= 1;
        break; /* nhịp LED theo mức CO2 */
    case T_BEEP:
        if (h_buzzer)
            xTaskNotifyGive(h_buzzer);
        break;
    case T_CD:
        log_post("Countdown timer callback");
        xTaskNotify(h_event, N_CD_DONE, eSetBits);
        break;
    case T_SNOOZE:
        xTaskNotify(h_event, N_SNOOZE_DONE, eSetBits);
        break;
    case T_RING_TO:
        xTaskNotify(h_event, N_RING_TO, eSetBits);
        break;
    case T_SCHED_END:
        xTaskNotify(h_event, N_SCHED_END, eSetBits);
        break;
    case T_DIM:
        post_ui(UI_DIM);
        break;
    case T_OFF:
        post_ui(UI_OFF);
        break;
    case T_MENU:
        post_ui(UI_MENU_TO);
        break;
    case T_DEBOUNCE:
    { /* sau 25 ms đọc lại mức nút */
        int lvl = gpio_get_level(PIN_ENC_SW);
        log_post("SW lvl=%d pressed=%d", lvl, s_pressed);
        if (lvl == 0 && !s_pressed)
        {
            s_pressed = true;
            s_long_fired = false;
            xTimerReset(t_long, 0);
        }
        else if (lvl == 1 && s_pressed)
        {
            s_pressed = false;
            xTimerStop(t_long, 0);
            if (!s_long_fired)
                post_ui(UI_PRESS);
        }
        break;
    }
    case T_LONG:
        log_post("LONG fire");
        if (s_pressed && gpio_get_level(PIN_ENC_SW) == 0)
        {
            s_long_fired = true;
            post_ui(UI_LONG);
        }
        break;
    }
}

/* TUẦN 13 - Centralized deferred interrupt processing:
 * ISR nút chỉ pend hàm này sang Daemon task; hàm khởi động lại timer chống rung. */
void sw_deferred(void *arg, uint32_t v)
{
    (void)arg;
    (void)v;
    xTimerReset(t_debounce, 0);
}

static TimerHandle_t mk(const char *n, uint32_t ms, bool ar, timer_id_t id)
{
    return xTimerCreate(n, pdMS_TO_TICKS(ms), ar ? pdTRUE : pdFALSE, (void *)(intptr_t)id, timer_cb);
}

void app_timers_create(void)
{
    t_clock = mk("clock", 250, true, T_CLOCK); /* 250 ms để không lệch giây RTC */
    t_dht = mk("dht", 3000, true, T_DHT);
    t_mq = mk("mq", 1000, true, T_MQ);
    t_bat = mk("bat", 10000, true, T_BAT);
    t_blink = mk("blink", 600, true, T_BLINK); /* chu kỳ đổi bằng xTimerChangePeriod */
    t_beep = mk("beep", 100, true, T_BEEP);
    t_cd = mk("cd", 1000, false, T_CD); /* chu kỳ đặt lại bằng xTimerChangePeriod */
    t_snooze = mk("snooze", SNOOZE_MS, false, T_SNOOZE);
    t_ring_to = mk("ringto", RING_TIMEOUT_MS, false, T_RING_TO);
    t_dim = mk("dim", DIM_MS, false, T_DIM);
    t_off = mk("off", OFF_MS, false, T_OFF);
    t_menu = mk("menu", MENU_MS, false, T_MENU);
    t_debounce = mk("deb", DEBOUNCE_MS, false, T_DEBOUNCE);
    t_long = mk("long", LONGPRESS_MS, false, T_LONG);
    t_warmup = mk("warm", MQ_WARMUP_S * 1000, false, T_WARMUP);
    t_sched_end = mk("sched", 1000, false, T_SCHED_END);
}

void app_timers_start(void)
{
    xTimerStart(t_clock, 0);
    xTimerStart(t_dht, 0);
    xTimerStart(t_mq, 0);
    xTimerStart(t_bat, 0);
    // xTimerStart(t_dim, 0);
    // xTimerStart(t_off, 0);
}
