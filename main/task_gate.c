/* ===== TUẦN 15: GATEKEEPER =====
 * display_task là chủ DUY NHẤT của TFT, log_task là chủ DUY NHẤT của UART.
 * Task khác chỉ gửi yêu cầu qua queue (view_t / chuỗi log). */
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "drv_tft.h"
#include "wifi_time.h"

#define C_BLACK RGB565(0, 0, 0)
#define C_WHITE RGB565(255, 255, 255)
#define C_CYAN RGB565(70, 255, 255)
#define C_ORANGE RGB565(255, 153, 51)
#define C_GRAY RGB565(150, 150, 150)
#define C_GREEN RGB565(100, 220, 100)
#define C_RED RGB565(255, 85, 85)
#define C_YELLOW RGB565(220, 220, 60)
#define C_HL RGB565(255, 170, 0)
#define C_RING1 RGB565(232, 100, 60)
#define C_RING2 RGB565(168, 64, 31)

enum
{
    M_MON,
    M_ALARM,
    M_CD,
    M_SCHED,
    M_SET
};

/* chữ có nền highlight khi đang chọn; trả về chiều rộng */
static int fld(int x, int y, int sc, const char *s, bool sel, uint16_t col)
{
    int w = tft_text_w(s, sc);
    if (sel)
    {
        tft_rect(x - 2, y - 2, w + 4, 7 * sc + 4, C_HL);
        tft_text(x, y, sc, C_BLACK, s);
    }
    else
        tft_text(x, y, sc, col, s);
    return w;
}
static void ctext(int cx, int y, int sc, uint16_t col, const char *s)
{
    while (sc > 1 && tft_text_w(s, sc) > 150)
        sc--;
    tft_text(cx - tft_text_w(s, sc) / 2, y, sc, col, s);
}
static void hm(char *b, int h, int m) { snprintf(b, 8, "%02d:%02d", h, m); }

static void draw_monitor(const view_t *v, bool blink)
{
    char b[24];
    tft_text(2, 2, 1, C_WHITE, "MONITOR");
    if (v->cfg.al_on)
        tft_text(136, 2, 1, C_ORANGE, "ALM");
    int hh = v->h;
    const char *ap = "";
    if (v->cfg.fmt12)
    {
        ap = hh >= 12 ? "PM" : "AM";
        hh %= 12;
        if (!hh)
            hh = 12;
    }
    snprintf(b, sizeof b, "%02d:%02d:%02d", hh, v->m, v->s);
    if (!g_time_valid)
    {
        strcpy(b, "--:--:--");
        tft_text(60, 2, 1, C_YELLOW, "SYNC...");
    }
    tft_text(8, 14, 3, C_CYAN, b);
    tft_text(2, 40, 1, C_WHITE, "AIR QUALITY:");
    if (ap[0])
        tft_text(136, 40, 1, C_GRAY, ap);
    tft_rect(2, 50, 156, 1, C_WHITE);
    tft_rect(2, 77, 156, 1, C_WHITE);
    tft_rect(2, 104, 156, 1, C_WHITE);
    tft_rect(2, 50, 1, 54, C_WHITE);
    tft_rect(157, 50, 1, 54, C_WHITE);
    tft_rect(80, 50, 1, 54, C_WHITE);
    const sensors_t *s = &v->sn;
    ctext(41, 53, 1, C_WHITE, "HUMI");
    ctext(119, 53, 1, C_WHITE, "TEMP");
    ctext(41, 80, 1, C_WHITE, "BATT");
    ctext(119, 80, 1, C_WHITE, "ECO2");
    if (s->dht_ok)
    {
        snprintf(b, sizeof b, "%d%%", (int)(s->hum + 0.5f));
    }
    else
        strcpy(b, "--");
    ctext(41, 62, 2, C_CYAN, b);
    if (s->dht_ok)
    {
        snprintf(b, sizeof b, "%d.%dC", (int)s->temp, (int)(s->temp * 10) % 10);
    }
    else
        strcpy(b, "--");
    ctext(119, 62, 2, C_ORANGE, b);
    snprintf(b, sizeof b, "%d%%", s->batt_pct);
    bool low = v->flags & EV_BAT_LOW;
    if (!(low && blink))
        ctext(41, 89, 2, low ? C_RED : C_GREEN, b);
    int lvl = s->co2 < 800 ? 0 : s->co2 < 1200 ? 1
                             : s->co2 < 2000   ? 2
                                               : 3;
    if (v->flags & EV_WARMING_UP)
    {
        strcpy(b, "WARM");
        lvl = -1;
    }
    else if (s->co2_ok)
        snprintf(b, sizeof b, "%dPPM", s->co2);
    else
    {
        strcpy(b, "--");
        lvl = -1;
    }
    ctext(119, 89, 2, lvl >= 2 ? C_RED : (lvl == 1 ? C_ORANGE : C_GREEN), b);
    static const uint16_t seg[4] = {RGB565(90, 200, 90), RGB565(220, 220, 70), RGB565(230, 150, 50), RGB565(210, 80, 80)};
    for (int i = 0; i < 4; i++)
        tft_rect(2 + i * 39, 108, 37, 6, seg[i]);
    if (lvl >= 0)
    {
        int cx = 2 + lvl * 39 + 18; /* mũi tên chỉ mức */
        for (int r = 0; r < 4; r++)
            tft_rect(cx - r, 115 + r, 1 + 2 * r, 1, C_WHITE);
    }
}

static void draw_alarm(const view_t *v)
{
    char b[8];
    tft_text(2, 2, 1, C_ORANGE, "ALARM");
    snprintf(b, sizeof b, "%02d", v->cfg.al_h);
    int x = 5;
    x += fld(x, 28, 5, b, v->sel == 0, C_WHITE);
    tft_text(x + 3, 28, 5, C_WHITE, ":");
    x += 30;
    snprintf(b, sizeof b, "%02d", v->cfg.al_m);
    fld(x + 3, 28, 5, b, v->sel == 1, C_WHITE);
    tft_text(8, 80, 2, C_WHITE, "ALARM:");
    fld(8 + 6 * 12 + 6, 80, 2, v->cfg.al_on ? "ON" : "OFF", v->sel == 2, v->cfg.al_on ? C_GREEN : C_RED);
    tft_text(2, 118, 1, C_GRAY, "TURN:CHANGE PRESS:NEXT");
}

static void draw_cd(const view_t *v)
{
    char b[8];
    tft_text(2, 2, 1, C_ORANGE, "COUNTDOWN");
    bool idle = v->cd_state == 0;
    snprintf(b, sizeof b, "%02d", v->cd_m);
    int x = 5;
    x += fld(x, 28, 5, b, idle && v->sel == 0, C_WHITE);
    tft_text(x + 3, 28, 5, C_WHITE, ":");
    x += 30;
    snprintf(b, sizeof b, "%02d", v->cd_s);
    fld(x + 3, 28, 5, b, idle && v->sel == 1, C_WHITE);
    if (idle)
        fld(52, 80, 2, "START", v->sel == 2, C_WHITE);
    else if (v->cd_state == 1)
        ctext(80, 80, 2, C_GREEN, "RUNNING");
    else
    {
        ctext(80, 80, 2, C_YELLOW, "PAUSED");
        tft_text(2, 118, 1, C_GRAY, "TURN:RESET PRESS:RESUME");
    }
    if (v->cd_state == 1)
        tft_text(2, 118, 1, C_GRAY, "PRESS:PAUSE");
}

static void draw_sched(const view_t *v)
{
    char b[8];
    tft_text(2, 2, 1, C_ORANGE, "SCHEDULE");
    tft_text(4, 20, 2, C_WHITE, "START");
    snprintf(b, sizeof b, "%02d", v->cfg.sc_sh);
    int x = 84;
    x += fld(x, 20, 2, b, v->sel == 0, C_WHITE) + 2;
    tft_text(x, 20, 2, C_WHITE, ":");
    x += 14;
    snprintf(b, sizeof b, "%02d", v->cfg.sc_sm);
    fld(x, 20, 2, b, v->sel == 1, C_WHITE);
    tft_text(4, 44, 2, C_WHITE, "END");
    snprintf(b, sizeof b, "%02d", v->cfg.sc_eh);
    x = 84;
    x += fld(x, 44, 2, b, v->sel == 2, C_WHITE) + 2;
    tft_text(x, 44, 2, C_WHITE, ":");
    x += 14;
    snprintf(b, sizeof b, "%02d", v->cfg.sc_em);
    fld(x, 44, 2, b, v->sel == 3, C_WHITE);
    tft_text(4, 68, 2, C_WHITE, "ENABLE");
    fld(100, 68, 2, v->cfg.sc_on ? "ON" : "OFF", v->sel == 4, v->cfg.sc_on ? C_GREEN : C_RED);
    char st[32];
    uint16_t col = C_GRAY;
    if (!v->cfg.sc_on)
        strcpy(st, "DISABLED");
    else if (v->flags & EV_SCHED_ACTIVE)
    {
        snprintf(st, sizeof st, "ACTIVE %02u:%02u:%02u LEFT", (unsigned)(v->sched_rem_s / 3600),
                 (unsigned)(v->sched_rem_s / 60 % 60), (unsigned)(v->sched_rem_s % 60));
        col = C_GREEN;
    }
    else
        snprintf(st, sizeof st, "WAITING FOR %02d:%02d", v->cfg.sc_sh, v->cfg.sc_sm);
    tft_text(4, 100, 1, col, st);
}

static void draw_set(const view_t *v)
{
    char b[16];
    int y;
    tft_text(2, 2, 1, C_ORANGE, "SETTINGS");
    y = 14;
    tft_text(4, y, 2, C_WHITE, "CO2 LIM ");
    snprintf(b, sizeof b, "%d", v->cfg.co2_thr);
    fld(100, y, 2, b, v->sel == 0, C_WHITE);
    y = 36;
    tft_text(4, y, 2, C_WHITE, "FORMAT ");
    fld(88, y, 2, v->cfg.fmt12 ? "12H" : "24H", v->sel == 1, C_WHITE);
    y = 58;
    tft_text(4, y, 2, C_WHITE, "HOUR ");
    snprintf(b, sizeof b, "%02d", v->h);
    fld(64, y, 2, b, v->sel == 2, C_WHITE);
    y = 80;
    tft_text(4, y, 2, C_WHITE, "MIN ");
    snprintf(b, sizeof b, "%02d", v->m);
    fld(52, y, 2, b, v->sel == 3, C_WHITE);
    y = 102;
    fld(4, y, 2, "CAL R0 >", v->sel == 4, C_WHITE);
}

static void draw_ring(const view_t *v, bool blink)
{
    tft_fill(blink ? C_RING1 : C_RING2);
    const char *t = "ALARM!";
    int sc = 3;
    if (v->flags & EV_ALARM_RINGING)
        t = "ALARM!";
    else if (v->flags & EV_TIMER_DONE)
        t = "TIME UP!";
    else if (v->flags & EV_SCHED_END)
        t = "SESSION END";
    else
        t = "SESSION START";
    ctext(80, 48, sc, C_WHITE, t);
    tft_text(14, 108, 1, C_WHITE, (v->flags & EV_ALARM_RINGING) ? "PRESS:STOP  HOLD:SNOOZE" : "PRESS KNOB TO STOP");
}

void display_task(void *arg)
{
    tft_init();
    xEventGroupSetBits(ev_state, EV_TFT_READY);
    xEventGroupSync(ev_boot, BOOT_DISPLAY, BOOT_ALL, portMAX_DELAY);
    view_t cur;
    bool have = false;
    uint8_t last_dim = 0;
    uint8_t last_mode = UINT8_MAX;
    uint8_t rendered_mode = UINT8_MAX;
    for (;;)
    {
        view_t v;
        if (xQueueReceive(q_disp, &v, pdMS_TO_TICKS(250)) == pdTRUE)
        {
            cur = v;
            have = true;
            if (cur.mode != last_mode)
            {
                last_mode = cur.mode;
                log_post("TFT received mode %u", (unsigned)cur.mode);
            }
        }
        if (!have)
            continue;
        bool blink = (xTaskGetTickCount() / pdMS_TO_TICKS(400)) & 1;
        if (cur.dim == 2)
        {
            if (last_dim != 2)
                tft_display(false);
            last_dim = 2;
            continue;
        }
        if (last_dim == 2)
            tft_display(true);
        last_dim = cur.dim;
        tft_fill(C_BLACK);
        if (cur.flags & RING_MASK)
            draw_ring(&cur, blink);
        else
            switch (cur.mode)
            {
            case M_MON:
                draw_monitor(&cur, blink);
                break;
            case M_ALARM:
                draw_alarm(&cur);
                break;
            case M_CD:
                draw_cd(&cur);
                break;
            case M_SCHED:
                draw_sched(&cur);
                break;
            default:
                draw_set(&cur);
                break;
            }
        tft_flush(cur.dim == 1);
        if (cur.mode != rendered_mode)
        {
            rendered_mode = cur.mode;
            log_post("TFT frame mode=%u hash=%08lx ring=%u dim=%u",
                     (unsigned)rendered_mode, (unsigned long)tft_checksum(),
                     (unsigned)((cur.flags & RING_MASK) != 0), (unsigned)cur.dim);
            log_post("stk disp=%u", (unsigned)uxTaskGetStackHighWaterMark(NULL));
        }
    }
}

void log_task(void *arg)
{
    char m[LOG_MSG_LEN];
    for (;;)
    {
        if (xQueueReceive(q_log, m, portMAX_DELAY) == pdTRUE)
        {
            printf("[%8lu] %s\n", (unsigned long)(xTaskGetTickCount() * portTICK_PERIOD_MS), m);
            fflush(stdout);
        }
    }
}
