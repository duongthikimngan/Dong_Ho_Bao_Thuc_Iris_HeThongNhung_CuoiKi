#pragma once
#include <stdint.h>
#include <stdbool.h>
/* RGB565, đã đổi thứ tự byte để gửi thẳng qua SPI */
#define RGB565(r, g, b) ((uint16_t)__builtin_bswap16((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))))
void tft_init(void);
void tft_fill(uint16_t c);
void tft_rect(int x, int y, int w, int h, uint16_t c);
void tft_text(int x, int y, int scale, uint16_t c, const char *s);
int  tft_text_w(const char *s, int scale);
uint32_t tft_checksum(void);
void tft_flush(bool dim);
void tft_display(bool on);
