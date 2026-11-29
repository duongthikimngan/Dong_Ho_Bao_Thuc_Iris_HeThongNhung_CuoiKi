#include <string.h>
#include <ctype.h>
#include "drv_tft.h"
#include "app_config.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static spi_device_handle_t s_dev;
DMA_ATTR static uint16_t s_fb[TFT_W * TFT_H];

/* Font 5x7, ASCII 0x20..0x5A (chỉ chữ HOA, số, ký hiệu) */
static const uint8_t font5x7[59][5] = {
    {0, 0, 0, 0, 0}, {0, 0, 0x5F, 0, 0}, {0, 7, 0, 7, 0}, {0x14, 0x7F, 0x14, 0x7F, 0x14}, {0x24, 0x2A, 0x7F, 0x2A, 0x12}, {0x23, 0x13, 8, 0x64, 0x62}, {0x36, 0x49, 0x56, 0x20, 0x50}, {0, 8, 7, 3, 0}, {0, 0x1C, 0x22, 0x41, 0}, {0, 0x41, 0x22, 0x1C, 0}, {0x2A, 0x1C, 0x7F, 0x1C, 0x2A}, {8, 8, 0x3E, 8, 8}, {0, 0x80, 0x70, 0x30, 0}, {8, 8, 8, 8, 8}, {0, 0, 0x60, 0x60, 0}, {0x20, 0x10, 8, 4, 2}, {0x3E, 0x51, 0x49, 0x45, 0x3E}, {0, 0x42, 0x7F, 0x40, 0}, {0x72, 0x49, 0x49, 0x49, 0x46}, {0x21, 0x41, 0x49, 0x4D, 0x33}, {0x18, 0x14, 0x12, 0x7F, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39}, {0x3C, 0x4A, 0x49, 0x49, 0x31}, {0x41, 0x21, 0x11, 9, 7}, {0x36, 0x49, 0x49, 0x49, 0x36}, {0x46, 0x49, 0x49, 0x29, 0x1E}, {0, 0, 0x14, 0, 0}, {0, 0x40, 0x34, 0, 0}, {0, 8, 0x14, 0x22, 0x41}, {0x14, 0x14, 0x14, 0x14, 0x14}, {0, 0x41, 0x22, 0x14, 8}, {2, 1, 0x59, 9, 6}, {0x3E, 0x41, 0x5D, 0x59, 0x4E}, {0x7C, 0x12, 0x11, 0x12, 0x7C}, {0x7F, 0x49, 0x49, 0x49, 0x36}, {0x3E, 0x41, 0x41, 0x41, 0x22}, {0x7F, 0x41, 0x41, 0x41, 0x3E}, {0x7F, 0x49, 0x49, 0x49, 0x41}, {0x7F, 9, 9, 9, 1}, {0x3E, 0x41, 0x41, 0x51, 0x73}, {0x7F, 8, 8, 8, 0x7F}, {0, 0x41, 0x7F, 0x41, 0}, {0x20, 0x40, 0x41, 0x3F, 1}, {0x7F, 8, 0x14, 0x22, 0x41}, {0x7F, 0x40, 0x40, 0x40, 0x40}, {0x7F, 2, 0x1C, 2, 0x7F}, {0x7F, 4, 8, 0x10, 0x7F}, {0x3E, 0x41, 0x41, 0x41, 0x3E}, {0x7F, 9, 9, 9, 6}, {0x3E, 0x41, 0x51, 0x21, 0x5E}, {0x7F, 9, 0x19, 0x29, 0x46}, {0x26, 0x49, 0x49, 0x49, 0x32}, {3, 1, 0x7F, 1, 3}, {0x3F, 0x40, 0x40, 0x40, 0x3F}, {0x1F, 0x20, 0x40, 0x20, 0x1F}, {0x3F, 0x40, 0x38, 0x40, 0x3F}, {0x63, 0x14, 8, 0x14, 0x63}, {3, 4, 0x78, 4, 3}, {0x61, 0x59, 0x49, 0x4D, 0x43}};

static void tx(const void *b, size_t n, int dc)
{
    gpio_set_level(PIN_TFT_DC, dc);
    spi_transaction_t t = {.length = n * 8, .tx_buffer = b};
    esp_err_t err = spi_device_polling_transmit(s_dev, &t);
    if (err != ESP_OK)
        ESP_LOGE("tft", "SPI transfer failed: %s", esp_err_to_name(err));
}
static void cmd(uint8_t c, const uint8_t *d, size_t n)
{
    tx(&c, 1, 0);
    if (n)
        tx(d, n, 1);
}
#define CMD(c, ...)                         \
    do                                      \
    {                                       \
        const uint8_t _d[] = {__VA_ARGS__}; \
        cmd(c, _d, sizeof _d);              \
    } while (0)

void tft_init(void)
{
    /* TFT RST is hard-wired to 3V3; only configure the data/command pin here. */
    gpio_config_t io = {.pin_bit_mask = (1ULL << PIN_TFT_DC), .mode = GPIO_MODE_OUTPUT};
    gpio_config(&io);
    /* Give the panel time to power up before sending its software reset. */
    vTaskDelay(pdMS_TO_TICKS(150));
    spi_bus_config_t bc = {.mosi_io_num = PIN_TFT_MOSI, .miso_io_num = -1, .sclk_io_num = PIN_TFT_SCK, .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = 8192};
    esp_err_t e1 = spi_bus_initialize(SPI2_HOST, &bc, SPI_DMA_CH_AUTO);
    spi_device_interface_config_t dc = {.clock_speed_hz = 4 * 1000 * 1000, .mode = 0, .spics_io_num = -1, .queue_size = 1}; /* CS nối GND */
    esp_err_t e2 = spi_bus_add_device(SPI2_HOST, &dc, &s_dev);
    ESP_LOGW("tft", "spi init=%d add=%d", (int)e1, (int)e2);

    cmd(0x01, NULL, 0);
    vTaskDelay(pdMS_TO_TICKS(150)); /* SWRESET (RST nối 3V3) */
    cmd(0x11, NULL, 0);
    vTaskDelay(pdMS_TO_TICKS(150)); /* SLPOUT */
    CMD(0xB1, 0x01, 0x2C, 0x2D);
    CMD(0xB2, 0x01, 0x2C, 0x2D);
    CMD(0xB3, 0x01, 0x2C, 0x2D, 0x01, 0x2C, 0x2D);
    CMD(0xB4, 0x07);
    CMD(0xC0, 0xA2, 0x02, 0x84);
    CMD(0xC1, 0xC5);
    CMD(0xC2, 0x0A, 0x00);
    CMD(0xC3, 0x8A, 0x2A);
    CMD(0xC4, 0x8A, 0xEE);
    CMD(0xC5, 0x0E);
    CMD(0xE0, 0x02, 0x1c, 0x07, 0x12, 0x37, 0x32, 0x29, 0x2d, 0x29, 0x25, 0x2B, 0x39, 0x00, 0x01, 0x03, 0x10);
    CMD(0xE1, 0x03, 0x1d, 0x07, 0x06, 0x2E, 0x2C, 0x29, 0x2D, 0x2E, 0x2E, 0x37, 0x3F, 0x00, 0x00, 0x02, 0x10);
    CMD(0x3A, 0x05);
    CMD(0x36, TFT_MADCTL);
#if TFT_INVERT
    cmd(0x21, NULL, 0);
#endif
    cmd(0x29, NULL, 0);

    /* Short panel write-path self-test before the UI takes ownership. */
    static const uint16_t test_colors[] = {
        RGB565(255, 0, 0), RGB565(0, 255, 0), RGB565(0, 0, 255), 0};
    for (size_t i = 0; i < sizeof(test_colors) / sizeof(test_colors[0]); i++)
    {
        tft_fill(test_colors[i]);
        tft_flush(false);
        vTaskDelay(pdMS_TO_TICKS(300));
    }
}

void tft_display(bool on)
{
    cmd(on ? 0x29 : 0x28, NULL, 0);
}

void tft_fill(uint16_t c)
{
    for (int i = 0; i < TFT_W * TFT_H; i++)
        s_fb[i] = c;
}

void tft_rect(int x, int y, int w, int h, uint16_t c)
{
    if (x < 0)
    {
        w += x;
        x = 0;
    }
    if (y < 0)
    {
        h += y;
        y = 0;
    }
    if (x + w > TFT_W)
        w = TFT_W - x;
    if (y + h > TFT_H)
        h = TFT_H - y;
    for (int j = 0; j < h; j++)
    {
        uint16_t *p = &s_fb[(y + j) * TFT_W + x];
        for (int i = 0; i < w; i++)
            p[i] = c;
    }
}

int tft_text_w(const char *s, int sc) { return (int)strlen(s) * 6 * sc - sc; }

uint32_t tft_checksum(void)
{
    const uint8_t *p = (const uint8_t *)s_fb;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < sizeof(s_fb); i++)
        hash = (hash ^ p[i]) * 16777619u;
    return hash;
}

void tft_text(int x, int y, int sc, uint16_t c, const char *s)
{
    for (; *s; s++, x += 6 * sc)
    {
        int ch = toupper((unsigned char)*s);
        if (ch < 0x20 || ch > 0x5A)
            ch = 0x20;
        const uint8_t *g = font5x7[ch - 0x20];
        for (int col = 0; col < 5; col++)
            for (int row = 0; row < 7; row++)
                if (g[col] & (1 << row))
                    tft_rect(x + col * sc, y + row * sc, sc, sc, c);
    }
}

void tft_flush(bool dim)
{
    if (dim)
        for (int i = 0; i < TFT_W * TFT_H; i++)
        {
            uint16_t v = __builtin_bswap16(s_fb[i]);
            s_fb[i] = __builtin_bswap16((v >> 1) & 0x7BEF);
        }
    uint8_t ca[4] = {0, TFT_XOFF, 0, TFT_XOFF + TFT_W - 1};
    uint8_t ra[4] = {0, TFT_YOFF, 0, TFT_YOFF + TFT_H - 1};
    cmd(0x2A, ca, 4);
    cmd(0x2B, ra, 4);
    cmd(0x2C, NULL, 0);
    const uint8_t *p = (const uint8_t *)s_fb;
    size_t left = sizeof s_fb;
    while (left)
    {
        size_t n = left > 8192 ? 8192 : left;
        tx(p, n, 1);
        p += n;
        left -= n;
    }
}
