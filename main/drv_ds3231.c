#include <string.h>
#include "drv_ds3231.h"
#include "app_config.h"
#include "driver/i2c_master.h"

#define ADDR 0x68
static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_dev;

static inline uint8_t b2d(uint8_t b) { return (b >> 4) * 10 + (b & 15); }
static inline uint8_t d2b(uint8_t d) { return ((d / 10) << 4) | (d % 10); }
static esp_err_t rd(uint8_t reg, uint8_t *b, size_t n) {
    return i2c_master_transmit_receive(s_dev, &reg, 1, b, n, 100);
}
static esp_err_t wr(uint8_t reg, const uint8_t *b, size_t n) {
    uint8_t t[8];
    if (n > 7) return ESP_ERR_INVALID_SIZE;
    t[0] = reg; memcpy(t + 1, b, n);
    return i2c_master_transmit(s_dev, t, n + 1, 100);
}

esp_err_t ds3231_init(void) {
    i2c_master_bus_config_t bc = {
        .i2c_port = I2C_NUM_0, .sda_io_num = PIN_I2C_SDA, .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t e = i2c_new_master_bus(&bc, &s_bus);
    if (e != ESP_OK) return e;
    i2c_device_config_t dc = { .dev_addr_length = I2C_ADDR_BIT_LEN_7,
                               .device_address = ADDR, .scl_speed_hz = 100000 };
    e = i2c_master_bus_add_device(s_bus, &dc, &s_dev);
    if (e != ESP_OK) return e;
    uint8_t ctrl = 0x04;                 /* INTCN=1: chân SQW/INT báo ngắt báo thức, tắt A1IE/A2IE */
    return wr(0x0E, &ctrl, 1);
}

bool ds3231_lost_power(void) { uint8_t st = 0; rd(0x0F, &st, 1); return st & 0x80; }

esp_err_t ds3231_get_time(rtc_time_t *t) {
    uint8_t b[7];
    esp_err_t e = rd(0x00, b, 7);
    if (e != ESP_OK) return e;
    t->s = b2d(b[0] & 0x7F); t->m = b2d(b[1] & 0x7F); t->h = b2d(b[2] & 0x3F);
    t->dow = b[3] & 7; t->day = b2d(b[4] & 0x3F); t->mon = b2d(b[5] & 0x1F);
    t->year = 2000 + b2d(b[6]);
    return ESP_OK;
}

esp_err_t ds3231_set_time(const rtc_time_t *t) {
    uint8_t b[7] = { d2b(t->s), d2b(t->m), d2b(t->h), t->dow ? t->dow : 1,
                     d2b(t->day), d2b(t->mon), d2b(t->year % 100) };
    esp_err_t e = wr(0x00, b, 7);
    uint8_t st = 0; rd(0x0F, &st, 1); st &= ~0x80; wr(0x0F, &st, 1);   /* xoá cờ OSF */
    return e;
}

static esp_err_t ctrl_bit(uint8_t bit, bool en) {
    uint8_t c = 0; esp_err_t e = rd(0x0E, &c, 1);
    if (e != ESP_OK) return e;
    c |= 0x04; if (en) c |= bit; else c &= ~bit;
    return wr(0x0E, &c, 1);
}

esp_err_t ds3231_set_alarm1(uint8_t h, uint8_t m, bool en) {
    uint8_t b[4] = { 0x00, d2b(m), d2b(h), 0x80 };   /* A1M4=1: bỏ qua ngày -> mỗi ngày */
    esp_err_t e = wr(0x07, b, 4);
    uint8_t f; ds3231_read_clear_flags(&f);
    return e == ESP_OK ? ctrl_bit(0x01, en) : e;
}
esp_err_t ds3231_set_alarm2(uint8_t h, uint8_t m, bool en) {
    uint8_t b[3] = { d2b(m), d2b(h), 0x80 };
    esp_err_t e = wr(0x0B, b, 3);
    uint8_t f; ds3231_read_clear_flags(&f);
    return e == ESP_OK ? ctrl_bit(0x02, en) : e;
}
esp_err_t ds3231_read_clear_flags(uint8_t *flags) {
    uint8_t st = 0; esp_err_t e = rd(0x0F, &st, 1);
    if (e != ESP_OK) return e;
    *flags = st & 0x03;
    uint8_t clr = st & ~0x03;
    return wr(0x0F, &clr, 1);
}
