/* ===== TUẦN 11-12-13: NGẮT ===== */
#include "app.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_timer.h"

/* TUẦN 11-12: SQW DS3231 (báo thức). ISR chỉ "trao" semaphore / notification (deferred processing) */
static void IRAM_ATTR sqw_isr(void *arg) {
    BaseType_t w = pdFALSE;
#if USE_NOTIFY_FOR_RTC
    vTaskNotifyGiveFromISR(h_rtc, &w);               /* Tuần 16: task notification */
#else
    xSemaphoreGiveFromISR(sem_rtc, &w);              /* Tuần 11-12: binary semaphore */
#endif
    portYIELD_FROM_ISR(w);
}

/* TUẦN 13: encoder. ISR giải mã bảng trạng thái, mỗi "nấc":
 *  - xQueueSendFromISR : gửi hướng + mốc thời gian (để task tính gia tốc)
 *  - xSemaphoreGiveFromISR (counting): đếm số nấc đang chờ, vặn nhanh không mất nấc */
static DRAM_ATTR const int8_t s_tbl[16] = { 0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0 };
static void IRAM_ATTR enc_isr(void *arg) {
    static uint8_t prev; static int acc;
    uint8_t cur = (gpio_get_level(PIN_ENC_A) << 1) | gpio_get_level(PIN_ENC_B);
    acc += s_tbl[(prev << 2) | cur]; prev = cur;
    if (acc >= ENC_STEPS_PER_NOTCH || acc <= -ENC_STEPS_PER_NOTCH) {
        int8_t dir = acc > 0 ? 1 : -1; acc = 0;
        if (ENC_REVERSE) dir = -dir;
        enc_evt_t e = { dir, esp_timer_get_time() };
        BaseType_t w = pdFALSE;
        portENTER_CRITICAL_ISR(&g_mux); g_enc_isr_cnt++; portEXIT_CRITICAL_ISR(&g_mux);
        xQueueSendFromISR(q_enc, &e, &w);
        xSemaphoreGiveFromISR(sem_enc, &w);
        portYIELD_FROM_ISR(w);
    }
}

/* TUẦN 13: nút nhấn. ISR chỉ pend một hàm sang Daemon task (xTimerPendFunctionCallFromISR) */
static void IRAM_ATTR sw_isr(void *arg) {
    BaseType_t w = pdFALSE;
    xTimerPendFunctionCallFromISR(sw_deferred, NULL, 0, &w);
    portYIELD_FROM_ISR(w);
}

void isr_install(void) {
    gpio_config_t enc = { .pin_bit_mask = (1ULL << PIN_ENC_A) | (1ULL << PIN_ENC_B), .mode = GPIO_MODE_INPUT,
                          .pull_up_en = GPIO_PULLUP_ENABLE, .intr_type = GPIO_INTR_ANYEDGE };
    gpio_config(&enc);
    gpio_config_t sw = { .pin_bit_mask = 1ULL << PIN_ENC_SW, .mode = GPIO_MODE_INPUT,
                         .pull_up_en = GPIO_PULLUP_ENABLE, .intr_type = GPIO_INTR_ANYEDGE };
    gpio_config(&sw);
    gpio_config_t sqw = { .pin_bit_mask = 1ULL << PIN_RTC_SQW, .mode = GPIO_MODE_INPUT,
                          .pull_up_en = GPIO_PULLUP_ENABLE, .intr_type = GPIO_INTR_NEGEDGE };
    gpio_config(&sqw);
    gpio_install_isr_service(0);
    gpio_isr_handler_add(PIN_ENC_A, enc_isr, NULL);
    gpio_isr_handler_add(PIN_ENC_B, enc_isr, NULL);
    gpio_isr_handler_add(PIN_ENC_SW, sw_isr, NULL);
    gpio_isr_handler_add(PIN_RTC_SQW, sqw_isr, NULL);
}
