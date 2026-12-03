/* sensor_task: đọc DHT22 / MQ135 / pin, cập nhật event bits CO2
 * buzzer_task: chờ event group (OR) rồi phát nhịp còi + LED theo độ ưu tiên */
#include <math.h>
#include "app.h"
#include "drv_dht22.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "led_ws2812.h"

#define MQ_CH ADC_CHANNEL_0  /* GPIO0 */
#define BAT_CH ADC_CHANNEL_1 /* GPIO1 */
#define MQ_A 116.6020682f
#define MQ_B (-2.769034857f)

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cal_mq, s_cal_bat;

static adc_cali_handle_t make_cali(adc_channel_t ch)
{
    adc_cali_handle_t h = NULL;
    adc_cali_curve_fitting_config_t cf = {.unit_id = ADC_UNIT_1, .chan = ch, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    if (adc_cali_create_scheme_curve_fitting(&cf, &h) != ESP_OK)
        h = NULL;
    return h;
}
static void adc_setup(void)
{
    adc_oneshot_unit_init_cfg_t uc = {.unit_id = ADC_UNIT_1};
    adc_oneshot_new_unit(&uc, &s_adc);
    adc_oneshot_chan_cfg_t cc = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    adc_oneshot_config_channel(s_adc, MQ_CH, &cc);
    adc_oneshot_config_channel(s_adc, BAT_CH, &cc);
    s_cal_mq = make_cali(MQ_CH);
    s_cal_bat = make_cali(BAT_CH);
}
static int read_mv(adc_channel_t ch, adc_cali_handle_t cal)
{
    long sum = 0;
    int raw = 0;
    for (int i = 0; i < 16; i++)
    {
        adc_oneshot_read(s_adc, ch, &raw);
        sum += raw;
    }
    raw = sum / 16;
    int mv = 0;
    if (cal && adc_cali_raw_to_voltage(cal, raw, &mv) == ESP_OK)
        return mv;
    return raw * 3100 / 4095;
}

static int batt_pct(int mv)
{ /* đường cong Li-ion KHÔNG tuyến tính -> bảng tra */
    static const int T[][2] = {{4200, 100}, {4100, 92}, {4000, 82}, {3900, 70}, {3800, 55}, {3700, 35}, {3600, 18}, {3500, 8}, {3400, 3}, {3300, 0}};
    if (mv >= T[0][0])
        return 100;
    for (int i = 1; i < 10; i++)
        if (mv >= T[i][0])
            return T[i][1] + (T[i - 1][1] - T[i][1]) * (mv - T[i][0]) / (T[i - 1][0] - T[i][0]);
    return 0;
}

static void eval_co2(int co2, int thr)
{
    uint32_t ev = xEventGroupGetBits(ev_state);
    bool warn = ev & EV_CO2_WARN, dang = ev & EV_CO2_DANGER;
    if (!dang && co2 >= CO2_DANGER_PPM)
        dang = true;
    else if (dang && co2 < CO2_DANGER_PPM - 100)
        dang = false;
    if (!warn && co2 > thr)
        warn = true;
    else if (warn && co2 < thr - 50)
        warn = false; /* trễ (hysteresis) */
    if (dang)
        warn = true;
    int lvl = dang ? 2 : (warn ? 1 : 0);
    bool old_warn = (ev & EV_CO2_WARN) != 0;
    bool old_dang = (ev & EV_CO2_DANGER) != 0;
    if (warn == old_warn && dang == old_dang)
        return;
    if (dang)
        xEventGroupSetBits(ev_state, EV_CO2_DANGER);
    else
        xEventGroupClearBits(ev_state, EV_CO2_DANGER);
    if (warn)
        xEventGroupSetBits(ev_state, EV_CO2_WARN);
    else
        xEventGroupClearBits(ev_state, EV_CO2_WARN);
    if (lvl)
        xTimerChangePeriod(t_blink, pdMS_TO_TICKS(dang ? 250 : 600), 0); /* nháy nhanh dần theo mức */
    else
        xTimerStop(t_blink, 0);
    log_post("CO2 level %d (%d ppm)", lvl, co2);
}

void sensor_task(void *arg)
{
    dht22_init();
    adc_setup();
    xEventGroupSetBits(ev_state, EV_SENSOR_READY);
    xEventGroupSync(ev_boot, BOOT_SENSOR, BOOT_ALL, portMAX_DELAY);
    xEventGroupSetBits(ev_state, EV_WARMING_UP);
    xTimerStart(t_warmup, 0);
    float co2f = -1, last_rs = MQ_R0_DEFAULT;
    uint32_t n;
    for (;;)
    {
        xTaskNotifyWait(0, 0xFFFFFFFF, &n, portMAX_DELAY);
        if (n & S_DHT)
        {
            float t, h;
            esp_err_t e = ESP_FAIL;
            for (int i = 0; i < 3 && e != ESP_OK; i++)
            {
                e = dht22_read(&t, &h);
                if (e != ESP_OK)
                    vTaskDelay(pdMS_TO_TICKS(50));
            }
            portENTER_CRITICAL(&g_mux);
            if (e == ESP_OK)
            {
                g_sensors.temp = t;
                g_sensors.hum = h;
            }
            g_sensors.dht_ok = (e == ESP_OK);
            portEXIT_CRITICAL(&g_mux);
            if (e != ESP_OK)
                log_post("DHT22 err %d", (int)e);
        }
        if (n & S_MQ)
        {
            int adc_mv = read_mv(MQ_CH, s_cal_mq);
            float vo = adc_mv / 1000.0f * MQ_DIV_RATIO;
            /* Reject an open/unplugged input near ground and a saturated ADC.
             * A disconnected floating wire cannot be identified reliably in software. */
            if (adc_mv < 80 || adc_mv >= 2800 || vo >= MQ_VCC)
            {
                bool was_valid;
                portENTER_CRITICAL(&g_mux);
                was_valid = g_sensors.co2_ok;
                g_sensors.co2_ok = false;
                g_sensors.co2 = 0;
                portEXIT_CRITICAL(&g_mux);
                co2f = -1;
                xEventGroupClearBits(ev_state, EV_CO2_WARN | EV_CO2_DANGER);
                xTimerStop(t_blink, 0);
                if (was_valid)
                    log_post("MQ135 input invalid/open or ADC saturated (%d mV)", adc_mv);
            }
            else
            {
                last_rs = MQ_RL_KOHM * (MQ_VCC - vo) / vo;
                cfg_t c;
                cfg_get(&c);
                float ppm = MQ_A * powf(last_rs / c.mq_r0, MQ_B);
                if (ppm < 350)
                {
                    ppm = 350;
                }
                if (ppm > 5000)
                {
                    ppm = 5000;
                }
                co2f = co2f < 0 ? ppm : co2f * 0.8f + ppm * 0.2f;
                portENTER_CRITICAL(&g_mux);
                g_sensors.co2 = (int)co2f;
                g_sensors.co2_ok = true;
                portEXIT_CRITICAL(&g_mux);
                if (!(xEventGroupGetBits(ev_state) & EV_WARMING_UP))
                    eval_co2((int)co2f, c.co2_thr);
            }
        }
        if (n & S_BAT)
        {
            int mv = (int)(read_mv(BAT_CH, s_cal_bat) * BAT_DIV_RATIO), p = batt_pct(mv);
            portENTER_CRITICAL(&g_mux);
            g_sensors.batt_mv = mv;
            g_sensors.batt_pct = p;
            portEXIT_CRITICAL(&g_mux);
            if (p < 15)
                xEventGroupSetBits(ev_state, EV_BAT_LOW);
            else
                xEventGroupClearBits(ev_state, EV_BAT_LOW);
        }
        if (n & S_WARM_DONE)
        {
            xEventGroupClearBits(ev_state, EV_WARMING_UP);
            log_post("MQ135 warm-up done");
        }
        if (n & S_CAL)
        { /* không khí sạch = 400 ppm -> tính R0 */
            cfg_t *c = cfg_lock();
            c->mq_r0 = last_rs / powf(400.0f / MQ_A, 1.0f / MQ_B);
            float r0 = c->mq_r0;
            cfg_unlock();
            cfg_save();
            co2f = -1;
            log_post("R0 = %d.%02d kOhm", (int)r0, (int)(r0 * 100) % 100);
        }
    }
}

/* ---------------- buzzer_task ---------------- */
/* ---------------- buzzer_task ---------------- */
typedef struct
{
    uint8_t r, g, b, n;
} led_col_t;

/* Còi theo GPIO; WS2812B-8 chạy cầu vồng mặc định, cảnh báo đổi sang hiệu ứng riêng. */
static void out(bool buz, bool led, led_col_t c, bool rainbow, uint8_t phase)
{
    static uint32_t last_key = 0;
    gpio_set_level(PIN_BUZZER, BUZZER_ACTIVE_LOW ? !buz : buz);
    uint32_t key = rainbow ? (0x80000000u | ((uint32_t)phase << 16)) :
                   (led ? (((uint32_t)c.r << 24) | ((uint32_t)c.g << 16) | ((uint32_t)c.b << 8) | c.n) : 0);
    if (key != last_key)
    {
        last_key = key;
        if (rainbow)
            led_rainbow(phase);
        else if (led)
            led_fill(c.r, c.g, c.b, c.n);
        else
            led_off();
    }
}

void buzzer_task(void *arg)
{
    static const led_col_t COL_NONE = {0, 0, 0, 0};
    static const led_col_t COL_ALARM = {255, 0, 0, 8};  /* đỏ, cả 8 LED */
    static const led_col_t COL_TIMER = {0, 0, 255, 8};  /* xanh dương */
    static const led_col_t COL_SCHED = {0, 255, 0, 8};  /* xanh lá */
    static const led_col_t COL_DANGER = {255, 0, 0, 4}; /* đỏ, 4 LED */
    static const led_col_t COL_WARN = {255, 120, 0, 2}; /* cam, 2 LED */

    gpio_config_t io = {.pin_bit_mask = 1ULL << PIN_BUZZER, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&io);
    gpio_set_level(PIN_BUZZER, BUZZER_ACTIVE_LOW ? 1 : 0);

    if (led_init() != ESP_OK)
        log_post("ERR: WS2812 init failed");
    else
        log_post("WS2812 ready");
    uint8_t idle_phase = 0;
    out(false, false, COL_NONE, true, idle_phase);
    xEventGroupSync(ev_boot, BOOT_BUZZER, BOOT_ALL, portMAX_DELAY);
    for (;;)
    {
        /* Khi không có cảnh báo, dịch cầu vồng nhẹ mỗi 80 ms. */
        uint32_t alerts = xEventGroupWaitBits(ev_state, ALERT_MASK, pdFALSE, pdFALSE,
                                              pdMS_TO_TICKS(80));
        if (!(alerts & ALERT_MASK))
        {
            idle_phase = (uint8_t)(idle_phase + 4);
            out(false, false, COL_NONE, true, idle_phase);
            continue;
        }
        log_post("Alert outputs active flags=%08lx", (unsigned long)(alerts & ALERT_MASK));
        xTimerStart(t_beep, 0);
        uint32_t n = 0;
        for (;;)
        {
            uint32_t ev = xEventGroupGetBits(ev_state);
            if (!(ev & ALERT_MASK))
                break;
            bool buz = false, led = false, rainbow = false;
            led_col_t col = COL_NONE;
            if (ev & EV_ALARM_RINGING)
            {
                buz = ((n % 10) < 6) && !(n % 2);
                led = buz;
                rainbow = buz; /* cau vong nhap nhay dong bo voi nhip bao thuc */
                col = COL_ALARM;
            } /* 3 bíp ngắn */
            else if (ev & EV_TIMER_DONE)
            {
                buz = (n % 12) < 3 || ((n % 12) >= 5 && (n % 12) < 8);
                led = buz;
                col = COL_TIMER;
            }
            else if (ev & (EV_SCHED_END | EV_SCHED_BEEP))
            {
                buz = (n % 20) < 5;
                led = buz;
                col = COL_SCHED;
            }
            else if (ev & EV_CO2_DANGER)
            {
                buz = (n % 4) < 2;
                led = buz;
                col = COL_DANGER;
            }
            else
            {
                led = g_blink;
                col = COL_WARN;
            } /* CO2_WARN: LED nháy theo t_blink */
            out(buz, led, col, rainbow, (uint8_t)(n * 13));
            n++;
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(300)); /* nhịp 100 ms từ t_beep */
        }
        xTimerStop(t_beep, 0);
        out(false, false, COL_NONE, true, idle_phase);
    }
}
