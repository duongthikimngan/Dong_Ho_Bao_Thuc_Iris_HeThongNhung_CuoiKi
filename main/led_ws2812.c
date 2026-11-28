/* WS2812 qua RMT của ESP-IDF, KHÔNG dùng component led_strip.
 * Dùng lại led_ws2812.h cũ của bạn (LED_STRIP_GPIO, LED_STRIP_COUNT, LED_MAX_BRIGHT,
 * led_init / led_fill / led_off). */
#include <string.h>
#include "led_ws2812.h"
#include "driver/rmt_tx.h"
#include "driver/rmt_encoder.h"

#define RMT_RES_HZ (10 * 1000 * 1000) /* 1 tick = 100 ns */

static rmt_channel_handle_t s_chan;
static rmt_encoder_handle_t s_enc;
static uint8_t s_buf[LED_STRIP_COUNT * 3]; /* thứ tự GRB */

static esp_err_t send(void)
{
    if (s_chan == NULL)
        return ESP_ERR_INVALID_STATE;
    rmt_transmit_config_t tc = {.loop_count = 0};
    esp_err_t e = rmt_transmit(s_chan, s_enc, s_buf, sizeof s_buf, &tc);
    if (e == ESP_OK)
        e = rmt_tx_wait_all_done(s_chan, 100);
    return e;
}

esp_err_t led_init(void)
{
    rmt_tx_channel_config_t cc = {
        .gpio_num = LED_STRIP_GPIO,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = RMT_RES_HZ,
        .mem_block_symbols = 48, /* ESP32-C3: 48 symbol mỗi kênh */
        .trans_queue_depth = 2,
    };
    esp_err_t e = rmt_new_tx_channel(&cc, &s_chan);
    if (e != ESP_OK)
        return e;
    rmt_bytes_encoder_config_t bc = {
        .bit0 = {.level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9}, /* 0.3 us / 0.9 us */
        .bit1 = {.level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3}, /* 0.9 us / 0.3 us */
        .flags.msb_first = 1,
    };
    e = rmt_new_bytes_encoder(&bc, &s_enc);
    if (e != ESP_OK)
        return e;
    e = rmt_enable(s_chan);
    if (e != ESP_OK)
        return e;
    led_off();
    return ESP_OK;
}

void led_fill(uint8_t r, uint8_t g, uint8_t b, uint8_t count)
{
    if (s_chan == NULL)
        return;
    if (count > LED_STRIP_COUNT)
        count = LED_STRIP_COUNT;
    r = (uint8_t)((r * LED_MAX_BRIGHT) / 255);
    g = (uint8_t)((g * LED_MAX_BRIGHT) / 255);
    b = (uint8_t)((b * LED_MAX_BRIGHT) / 255);
    for (int i = 0; i < LED_STRIP_COUNT; i++)
    {
        bool on = i < count;
        s_buf[3 * i + 0] = on ? g : 0;
        s_buf[3 * i + 1] = on ? r : 0;
        s_buf[3 * i + 2] = on ? b : 0;
    }
    send();
}

void led_off(void)
{
    if (s_chan == NULL)
        return;
    memset(s_buf, 0, sizeof s_buf);
    send();
}