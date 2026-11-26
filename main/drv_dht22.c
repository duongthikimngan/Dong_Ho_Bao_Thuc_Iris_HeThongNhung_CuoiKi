#include "drv_dht22.h"
#include "app_config.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

esp_err_t dht22_init(void) {
    gpio_config_t io = { .pin_bit_mask = 1ULL << PIN_DHT, .mode = GPIO_MODE_INPUT_OUTPUT_OD,
                         .pull_up_en = GPIO_PULLUP_ENABLE };
    gpio_config(&io);
    gpio_set_level(PIN_DHT, 1);
    return ESP_OK;
}

static int wait_while(int lvl, int to_us) {
    int t = 0;
    while (gpio_get_level(PIN_DHT) == lvl) {
        if (++t > to_us) return -1;
        esp_rom_delay_us(1);
    }
    return t;
}

/* TUẦN 14 - CRITICAL SECTION: giao thức DHT22 đo bằng micro giây (~4 ms),
 * bị ngắt chen vào sẽ sai bit -> bọc bằng portENTER_CRITICAL.
 * Đổi EXP_DHT_NO_CRITICAL = 1 để đo tỷ lệ checksum sai khi không bảo vệ. */
esp_err_t dht22_read(float *t, float *h) {
    uint8_t d[5] = {0};
    gpio_set_level(PIN_DHT, 0);
    esp_rom_delay_us(1500);                 /* start signal > 1 ms */
#if !EXP_DHT_NO_CRITICAL
    portENTER_CRITICAL(&s_mux);
#endif
    gpio_set_level(PIN_DHT, 1);             /* thả đường dây */
    int ok = 1;
    if (wait_while(1, 100) < 0) { ok = 0; goto done; }
    if (wait_while(0, 120) < 0) { ok = 0; goto done; }
    if (wait_while(1, 120) < 0) { ok = 0; goto done; }
    for (int i = 0; i < 40; i++) {
        if (wait_while(0, 80) < 0) { ok = 0; goto done; }
        int hi = wait_while(1, 120);
        if (hi < 0) { ok = 0; goto done; }
        d[i / 8] <<= 1;
        if (hi > 40) d[i / 8] |= 1;
    }
done:
#if !EXP_DHT_NO_CRITICAL
    portEXIT_CRITICAL(&s_mux);
#endif
    if (!ok) return ESP_ERR_TIMEOUT;
    if (((d[0] + d[1] + d[2] + d[3]) & 0xFF) != d[4]) return ESP_ERR_INVALID_CRC;
    *h = ((d[0] << 8) | d[1]) / 10.0f;
    float tv = (((d[2] & 0x7F) << 8) | d[3]) / 10.0f;
    *t = (d[2] & 0x80) ? -tv : tv;
    return ESP_OK;
}
