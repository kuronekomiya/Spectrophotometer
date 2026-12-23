/*
 * demo_apple.c - MOCK preview for filming. Not a real measurement.
 * Same screen, buttons and lamp as the real device (Pico 1, pins in src/config.h):
 *   1. "Ready: insert water, press Blank"
 *   2. Blank  -> lamp on, "Measuring blank..." -> "Blank stored"
 *   3. Sample -> lamp on, "Measuring sample..." -> "Calculating..." progress bar
 *   4. Result: apple drawing, "Apple juice", 30 %, confidence 65 %
 * Press Blank on the result screen to start again.
 * The serial line says DEMO so it is never mistaken for real data.
 */
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "config.h"
#include "drivers/spi_bus.h"
#include "drivers/ssd1331.h"

#define C_BROWN   RGB565(120, 70, 20)
#define C_LEAF    RGB565(40, 200, 60)
#define C_APPLE   RGB565(220, 20, 30)
#define C_SHINE   RGB565(255, 170, 170)

static void lamp(bool on) { gpio_put(LAMP_PIN, on); }

static void wait_press(int pin) {
    while (BTN_DOWN(pin)) sleep_ms(10);          /* let go first */
    while (!BTN_DOWN(pin)) sleep_ms(10);
    sleep_ms(30);
    while (BTN_DOWN(pin)) sleep_ms(10);          /* act on release */
}

static void screen(const char *l0, uint16_t c0, const char *l2, const char *l3, const char *l5) {
    ssd1331_clear();
    if (l0) ssd1331_text(0, 0, l0, c0);
    if (l2) ssd1331_text(2, 0, l2, C_WHITE);
    if (l3) ssd1331_text(3, 0, l3, C_WHITE);
    if (l5) ssd1331_text(5, 0, l5, C_GREY);
    ssd1331_show();
}

/* filled circle, one row at a time */
static void disc(int cx, int cy, int r, uint16_t col) {
    for (int dy = -r; dy <= r; dy++) {
        int w = 0;
        while ((w + 1) * (w + 1) + dy * dy <= r * r) w++;
        ssd1331_fill(cx - w, cy + dy, 2 * w + 1, 1, col);
    }
}

static void draw_apple(void) {
    disc(11, 40, 11, C_APPLE);                   /* two lobes + body */
    disc(22, 40, 11, C_APPLE);
    disc(16, 45, 11, C_APPLE);
    ssd1331_fill(13, 28, 7, 3, C_BLACK);         /* dip at the top */
    ssd1331_fill(16, 21, 2, 9, C_BROWN);         /* stem */
    for (int i = 0; i < 6; i++)                  /* leaf */
        ssd1331_fill(19 + i, 23 - (i < 3 ? i : 5 - i) / 2, 2, 2 + (i > 0 && i < 5), C_LEAF);
    ssd1331_fill(6, 35, 3, 6, C_SHINE);          /* highlight */
    ssd1331_fill(7, 33, 2, 2, C_SHINE);
}

static void measuring(const char *what) {
    char l[OLED_CHARS + 1];
    snprintf(l, sizeof l, "Measuring %s", what);
    lamp(true);
    for (int i = 0; i < 4; i++) {
        char dots[5] = "    ";
        for (int k = 0; k <= i % 4; k++) dots[k] = '.';
        ssd1331_clear();
        ssd1331_text(0, 0, l, C_YELLOW);
        ssd1331_text(2, 0, "Keep the lid", C_WHITE);
        ssd1331_text(3, 0, "closed", C_WHITE);
        ssd1331_text(5, 0, dots, C_YELLOW);
        ssd1331_show();
        sleep_ms(400);
    }
    lamp(false);
}

static void calculating(void) {
    for (int p = 0; p <= 100; p += 4) {
        char l[OLED_CHARS + 1];
        ssd1331_clear();
        ssd1331_text(0, 0, "Calculating...", C_CYAN);
        ssd1331_text(2, 0, "Absorbance", C_WHITE);
        ssd1331_text(3, 0, "spectrum", C_WHITE);
        ssd1331_fill(4, 40, 88, 10, C_GREY);
        ssd1331_fill(5, 41, 86, 8, C_BLACK);
        ssd1331_fill(5, 41, 86 * p / 100, 8, C_GREEN);
        snprintf(l, sizeof l, "%d %%", p);
        ssd1331_text(7, 0, l, C_GREY);
        ssd1331_show();
        sleep_ms(60);
    }
}

static void result(void) {
    ssd1331_clear();
    ssd1331_text(0, 0, "Result", C_CYAN);
    draw_apple();
    ssd1331_text(2, 6, "Apple", C_GREEN);
    ssd1331_text(3, 6, "juice", C_GREEN);
    ssd1331_text(5, 6, "Conc 30%", C_WHITE);
    ssd1331_text(6, 6, "Conf 65%", C_YELLOW);
    ssd1331_show();
    printf("# DEMO result (mock, not measured): apple juice, 30 %%, confidence 65 %%\n");
}

int main(void) {
    gpio_init(LAMP_PIN); gpio_set_dir(LAMP_PIN, GPIO_OUT); lamp(false);
    const int btn[2] = {BTN_BLANK_PIN, BTN_SAMPLE_PIN};
    for (int i = 0; i < 2; i++) {
        gpio_init(btn[i]); gpio_set_dir(btn[i], GPIO_IN);
#if BTN_ACTIVE_HIGH
        gpio_pull_down(btn[i]);
#else
        gpio_pull_up(btn[i]);
#endif
    }
    stdio_init_all();
    spi_bus_init();
    ssd1331_init();
    printf("# DEMO build: mock apple-juice result for filming\n");

    for (;;) {
        screen("Ready", C_GREEN, "Insert water,", "press Blank", NULL);
        wait_press(BTN_BLANK_PIN);
        measuring("blank");
        screen("Blank stored", C_GREEN, "Insert sample,", "press Sample", NULL);
        wait_press(BTN_SAMPLE_PIN);
        measuring("sample");
        calculating();
        result();
        wait_press(BTN_BLANK_PIN);                /* Blank: start again */
    }
}
