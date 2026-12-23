#include "ssd1331.h"
#include "spi_bus.h"
#include "font5x7.h"
#include "config.h"
#include <string.h>
#include "pico/stdlib.h"

static uint8_t fb[OLED_W * OLED_H * 2];      /* RGB565, high byte first, row by row */

/* the SSD1331 takes commands AND their parameters with D/C low */
static void cmds(const uint8_t *c, size_t n) {
    spi_bus_select(OLED_CS_PIN, OLED_SPI_HZ);
    gpio_put(OLED_DC_PIN, 0);
    spi_bus_write(c, n);
    gpio_put(OLED_DC_PIN, 1);
    spi_bus_deselect();
}

void ssd1331_init(void) {
    spi_bus_init();
    gpio_put(OLED_RST_PIN, 1); sleep_ms(5);
    gpio_put(OLED_RST_PIN, 0); sleep_ms(10);   /* reset pulse */
    gpio_put(OLED_RST_PIN, 1); sleep_ms(50);
    static const uint8_t init[] = {            /* same values as the Adafruit SSD1331 library */
        0xAE,                   /* display off */
#if OLED_FLIP
        0xA0, 0x60,             /* 65k colour, RGB, rotated 180 degrees */
#else
        0xA0, 0x72,             /* 65k colour, RGB, column + COM remap */
#endif
        0xA1, 0x00,             /* start line */
        0xA2, 0x00,             /* offset */
        0xA4,                   /* normal display */
        0xA8, 0x3F,             /* multiplex 1/64 */
        0xAD, 0x8E,             /* external Vcc supply */
        0xB0, 0x0B,             /* power save off */
        0xB1, 0x31,             /* phase 1/2 period */
        0xB3, 0xF0,             /* clock divider / oscillator */
        0x8A, 0x64, 0x8B, 0x78, 0x8C, 0x64,   /* second pre-charge A, B, C */
        0xBB, 0x3A,             /* pre-charge level */
        0xBE, 0x3E,             /* VCOMH */
        0x87, 0x06,             /* master current */
        0x81, 0x91, 0x82, 0x50, 0x83, 0x7D,   /* contrast A, B, C */
        0xAF,                   /* display on */
    };
    cmds(init, sizeof init);
    ssd1331_clear();
    ssd1331_show();
}

void ssd1331_clear(void) { memset(fb, 0, sizeof fb); }

static inline void px(int x, int y, uint16_t c) {
    if (x < 0 || y < 0 || x >= OLED_W || y >= OLED_H) return;
    uint8_t *p = &fb[(y * OLED_W + x) * 2];
    p[0] = (uint8_t)(c >> 8);
    p[1] = (uint8_t)c;
}

void ssd1331_fill(int x, int y, int w, int h, uint16_t colour) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) px(i, j, colour);
}

void ssd1331_text(int line, int col, const char *s, uint16_t colour) {
    if (line < 0 || line >= OLED_LINES) return;
    int y0 = line * 8;
    for (int x = col * (FONT_W + 1); *s && x + FONT_W <= OLED_W; s++, x += FONT_W + 1) {
        unsigned char ch = (unsigned char)*s;
        if (ch < FONT_FIRST || ch > FONT_LAST) ch = '?';
        const uint8_t *g = FONT5X7[ch - FONT_FIRST];
        for (int i = 0; i < FONT_W; i++)
            for (int b = 0; b < 8; b++) px(x + i, y0 + b, (g[i] >> b) & 1 ? colour : C_BLACK);
        for (int b = 0; b < 8; b++) px(x + FONT_W, y0 + b, C_BLACK);
    }
}

void ssd1331_show(void) {
    static const uint8_t window[] = {0x15, 0, OLED_W - 1, 0x75, 0, OLED_H - 1};   /* whole screen */
    cmds(window, sizeof window);
    spi_bus_select(OLED_CS_PIN, OLED_SPI_HZ);
    gpio_put(OLED_DC_PIN, 1);                  /* pixel data */
    spi_bus_write(fb, sizeof fb);
    spi_bus_deselect();
}
