/* enc_task : lấy nấc xoay từ counting semaphore + queue (ISR) rồi gửi cho UI
 * ui_task  : máy trạng thái 5 chế độ, điều khiển countdown bằng software timer */
#include <stdlib.h>
#include "app.h"

enum { M_MON, M_ALARM, M_CD, M_SCHED, M_SET };
enum { CD_IDLE, CD_RUN, CD_PAUSED };
static const uint8_t NFLD[5] = { 1, 3, 3, 5, 5 };

static int mode, sel[5], cd_m = 5, cd_s = 0, cd_state = CD_IDLE;
static uint32_t cd_rem_ms;
static uint8_t dim;
static bool dirty;

void enc_task(void *arg) {
    int64_t last = 0;
    for (;;) {
        xSemaphoreTake(sem_enc, portMAX_DELAY);               /* mỗi nấc = 1 lần give */
        enc_evt_t e;
        if (xQueueReceive(q_enc, &e, 0) == pdTRUE) {
            int64_t dt = e.t_us - last; last = e.t_us;
            int step = dt < 40000 ? 5 : (dt < 90000 ? 2 : 1);  /* gia tốc khi vặn nhanh */
            ui_evt_t u = { UI_ROT, e.dir * step };
            xQueueSend(q_ui, &u, 0);
            portENTER_CRITICAL(&g_mux); g_enc_task_cnt++; portEXIT_CRITICAL(&g_mux);
        }
    }
}

static int wrap(int v, int lo, int hi) { int n = hi - lo + 1; v = (v - lo) % n; if (v < 0) v += n; return v + lo; }
static uint32_t rem_ms(TimerHandle_t t) {
    int32_t d = (int32_t)(xTimerGetExpiryTime(t) - xTaskGetTickCount());
    return d > 0 ? (uint32_t)d * portTICK_PERIOD_MS : 0;
}
static void commit(void) {
    if (!dirty) return;
    dirty = false; cfg_save(); xTaskNotify(h_event, N_CFG, eSetBits);
}
static void wake(void) {
    dim = 0;
    xTimerReset(t_dim, 0); xTimerReset(t_off, 0);              /* reset mỗi lần có thao tác */
    if (mode != M_MON) xTimerReset(t_menu, 0);
}

static void on_rot(int d) {
    int sg = d > 0 ? 1 : -1, s = sel[mode];
    switch (mode) {
    case M_ALARM: { cfg_t *c = cfg_lock();
        if (s == 0) c->al_h = wrap(c->al_h + sg, 0, 23);
        else if (s == 1) c->al_m = wrap(c->al_m + d, 0, 59);
        else c->al_on = !c->al_on;
        cfg_unlock(); dirty = true; break; }
    case M_CD:
        if (cd_state == CD_IDLE) { if (s == 0) cd_m = wrap(cd_m + sg, 0, 99); else if (s == 1) cd_s = wrap(cd_s + d, 0, 59); }
        else if (cd_state == CD_PAUSED) { cd_state = CD_IDLE; sel[M_CD] = 0; }   /* xoay khi pause = reset */
        break;
    case M_SCHED: { cfg_t *c = cfg_lock();
        switch (s) { case 0: c->sc_sh = wrap(c->sc_sh + sg, 0, 23); break;
                     case 1: c->sc_sm = wrap(c->sc_sm + d, 0, 59); break;
                     case 2: c->sc_eh = wrap(c->sc_eh + sg, 0, 23); break;
                     case 3: c->sc_em = wrap(c->sc_em + d, 0, 59); break;
                     default: c->sc_on = !c->sc_on; }
        cfg_unlock(); dirty = true; break; }
    case M_SET:
        if (s == 0) { cfg_t *c = cfg_lock(); int v = c->co2_thr + 100 * sg; c->co2_thr = v < 800 ? 800 : (v > 2000 ? 2000 : v); cfg_unlock(); dirty = true; }
        else if (s == 1) { cfg_t *c = cfg_lock(); c->fmt12 = !c->fmt12; cfg_unlock(); dirty = true; }
        else if (s == 2) rtc_adjust(sg, 0);
        else if (s == 3) rtc_adjust(0, d);
        break;
    }
}

static void on_press(void) {
    int s = sel[mode];
    switch (mode) {
    case M_ALARM: case M_SCHED: sel[mode] = (s + 1) % NFLD[mode]; commit(); break;
    case M_CD:
        if (cd_state == CD_IDLE) {
            if (s < 2) sel[M_CD]++;
            else if (cd_m * 60 + cd_s > 0) {                   /* START */
                uint32_t ms = (cd_m * 60 + cd_s) * 1000u;
                xEventGroupClearBits(ev_state, EV_TIMER_DONE);
                if (xTimerChangePeriod(t_cd, pdMS_TO_TICKS(ms), pdMS_TO_TICKS(100)) == pdPASS) {
                    xEventGroupSetBits(ev_state, EV_TIMER_RUNNING);
                    cd_state = CD_RUN;
                    log_post("Countdown start %02d:%02d", cd_m, cd_s);
                } else {
                    log_post("ERR: countdown timer start failed");
                }
            }
        } else if (cd_state == CD_RUN) {                        /* PAUSE: lấy phần còn lại rồi stop */
            cd_rem_ms = rem_ms(t_cd); xTimerStop(t_cd, 0);
            xEventGroupClearBits(ev_state, EV_TIMER_RUNNING); cd_state = CD_PAUSED;
        } else {                                                /* RESUME */
            xTimerChangePeriod(t_cd, pdMS_TO_TICKS(cd_rem_ms ? cd_rem_ms : 1), 0);
            xEventGroupSetBits(ev_state, EV_TIMER_RUNNING); cd_state = CD_RUN;
        }
        break;
    case M_SET:
        if (s == 4) { xTaskNotify(h_sensor, S_CAL, eSetBits); log_post("MQ135 calibrate R0"); }
        else sel[M_SET] = (s + 1) % NFLD[M_SET];
        commit(); break;
    default: break;
    }
}

static void publish(uint32_t ev) {
    view_t v = { 0 };
    v.mode = mode; v.sel = sel[mode]; v.dim = dim; v.cd_state = cd_state; v.flags = ev;
    portENTER_CRITICAL(&g_mux); v.h = g_time.h; v.m = g_time.m; v.s = g_time.s; v.sn = g_sensors; portEXIT_CRITICAL(&g_mux);
    cfg_get(&v.cfg);
    uint32_t sec;
    if (cd_state == CD_RUN) sec = (rem_ms(t_cd) + 999) / 1000;
    else if (cd_state == CD_PAUSED) sec = (cd_rem_ms + 999) / 1000;
    else sec = cd_m * 60 + cd_s;
    v.cd_m = sec / 60; v.cd_s = sec % 60;
    if (ev & EV_SCHED_ACTIVE) v.sched_rem_s = (rem_ms(t_sched_end) + 999) / 1000;
    xQueueOverwrite(q_disp, &v);                               /* Display gatekeeper luôn nhận bản mới nhất */
}

void ui_task(void *arg) {
    xEventGroupSync(ev_boot, BOOT_UI, BOOT_ALL, portMAX_DELAY);
    wake();
    for (;;) {
        ui_evt_t e;
        if (xQueueReceive(q_ui, &e, pdMS_TO_TICKS(1000)) != pdTRUE) e.type = UI_REFRESH;
        uint32_t ev = xEventGroupGetBits(ev_state);
        bool ringing = ev & RING_MASK;
        switch (e.type) {
        case UI_DIM: if (!ringing) dim = 1; break;
        case UI_OFF: if (!ringing) dim = 2; break;
        case UI_MENU_TO: if (mode != M_MON) { commit(); mode = M_MON; } break;
        case UI_WAKE: wake(); break;
        case UI_TICK: case UI_REFRESH:
            if (cd_state == CD_RUN && !xTimerIsTimerActive(t_cd)) cd_state = CD_IDLE;   /* timer đã hết */
            break;
        case UI_ROT: case UI_PRESS: case UI_LONG: {
            bool was_off = dim != 0;
            wake();
            if (was_off) break;                                 /* lần chạm đầu chỉ đánh thức màn hình */
            if (ringing) {                                      /* bấm tắt chuông / giữ = snooze */
                xTaskNotify(h_event, (e.type == UI_LONG && (ev & EV_ALARM_RINGING)) ? N_SNOOZE : N_STOP, eSetBits);
                break;
            }
            if (e.type == UI_ROT) on_rot(e.d);
            else if (e.type == UI_PRESS) on_press();
            else {
                commit();
                mode = (mode + 1) % 5;
                sel[mode] = 0;
                if (mode != M_MON) xTimerReset(t_menu, 0);
                else xTimerStop(t_menu, 0);
                log_post("Mode %d", mode);
            }
            break; }
        }
        publish(xEventGroupGetBits(ev_state));
    }
}
