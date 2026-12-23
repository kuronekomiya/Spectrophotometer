/*
 * STEP 4 - does the colour OLED show text and colours?
 * Screen: Adafruit 0.96" colour OLED + microSD breakout (SSD1331, 96x64),
 * on SPI1, wired in the breakout's header order (config.h, and
 * wiring/pinout_adafruit_color_oled_sd.md):
 *   CD   -> pin 17 GP13      MISO -> pin 16 GP12     MOSI -> pin 15 GP11
 *   SCK  -> pin 14 GP10      (pin 13 = GND, skip)    D/C  -> pin 12 GP9
 *   RST  -> pin 11 GP8       OCS  -> pin 10 GP7      SDCS -> pin 9  GP6
 *   GND  -> pin 8            VCC  -> pin 39 (VSYS)
 * Uses the main program's driver (src/drivers/ssd1331.c, spi_bus.c).
 * The screen can only receive, so the Pico cannot tell if it is there:
 * pass = YOU see the red, green and blue bars, white text and a counter
 * that goes up every second.
 * Nothing at all: check VCC (pin 39), GND, SCK, MOSI, OCS, RST, D/C.
 * Text upside down: set OLED_FLIP 1 in src/config.h.
 * Red and blue swapped: tell Claude (colour order bit in the set-up).
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "config.h"
#include "drivers/spi_bus.h"
#include "drivers/ssd1331.h"

int main(void) {
    stdio_init_all();
    sleep_ms(2000);
    printf("\n--- step 4: colour OLED (SSD1331) on SPI1 ---\n");
    printf("SCK GP%d, MOSI GP%d, OCS GP%d, D/C GP%d, RST GP%d (SD card CS GP%d held high)\n",
           DISP_SCK_PIN, DISP_MOSI_PIN, OLED_CS_PIN, OLED_DC_PIN, OLED_RST_PIN, SD_CS_PIN);
    spi_bus_init();
    ssd1331_init();

    for (unsigned n = 0; ; n++) {
        char line[OLED_CHARS + 1];
        ssd1331_clear();
        ssd1331_text(0, 0, "Step 4: screen", C_CYAN);
        ssd1331_text(1, 0, "red green blue", C_WHITE);
        ssd1331_fill(0, 18, 32, 20, C_RED);
        ssd1331_fill(32, 18, 32, 20, C_GREEN);
        ssd1331_fill(64, 18, 32, 20, C_BLUE);
        ssd1331_text(5, 0, "yellow text", C_YELLOW);
        snprintf(line, sizeof line, "count %u", n);
        ssd1331_text(6, 0, line, C_WHITE);
        ssd1331_text(7, 0, "0123456789ABCDEF", C_GREY);   /* 16 characters = full width */
        ssd1331_show();
        printf("screen updated, count %u: can you see the 3 colour bars and the count?\n", n);
        sleep_ms(1000);
    }
}
