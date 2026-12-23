/*
 * ssd1331.h - Adafruit 0.96" colour OLED (SSD1331, 96x64, 16-bit colour) on
 * SPI1 (drivers/spi_bus.c). Draw into the frame buffer, then ssd1331_show()
 * sends the whole picture (12 kB, about 20 ms at 6 MHz).
 * Text: the 5x7 font on a 6x8 grid = 8 lines of 16 characters.
 *
 * The SSD1331 can only be written to (it has no data-out pin), so the Pico
 * cannot detect whether the screen is there. The start-up check draws
 * red / green / blue bars: if you can see them, the screen works.
 */
#ifndef SSD1331_H
#define SSD1331_H
#include <stdint.h>

#define OLED_W      96
#define OLED_H      64
#define OLED_LINES  8
#define OLED_CHARS  16

/* RGB565 colours */
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define C_BLACK   RGB565(0, 0, 0)
#define C_WHITE   RGB565(255, 255, 255)
#define C_RED     RGB565(255, 0, 0)
#define C_GREEN   RGB565(0, 255, 0)
#define C_BLUE    RGB565(0, 0, 255)
#define C_YELLOW  RGB565(255, 255, 0)
#define C_ORANGE  RGB565(255, 140, 0)
#define C_CYAN    RGB565(0, 255, 255)
#define C_GREY    RGB565(140, 140, 140)

void ssd1331_init(void);                     /* reset pulse + register set-up, screen cleared */
void ssd1331_clear(void);                    /* frame buffer to black */
void ssd1331_fill(int x, int y, int w, int h, uint16_t colour);
void ssd1331_text(int line, int col, const char *s, uint16_t colour);   /* clipped to the line */
void ssd1331_show(void);                     /* send the frame buffer */
#endif
