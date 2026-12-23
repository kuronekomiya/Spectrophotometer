/*
 * STEP 8 - FINAL HARDWARE CHECK + simple spectrophotometer, built only from code that already
 * worked in steps 1-7 (incl. the screen and the SD card). Raspberry Pi Pico (RP2040).
 *
 * Pins (same as the step tests and src/config.h):
 *   Sensor AS7343   SDA GP20 (pin 26), SCL GP21 (pin 27)        I2C0
 *   Lamp            GP0 (pin 1) -> 1 k -> 2N3904 base
 *   Buttons         Blank GP2 (pin 4), Sample GP3 (pin 5), each to 3V3 (pull-downs, press = 1)
 *   On-board LED    GP25
 *   Adafruit 0.96" colour OLED + microSD (SPI1), header order down pins 17 -> 8:
 *                   CD GP13, MISO GP12, MOSI GP11, SCK GP10, (pin 13 GND skipped),
 *                   D/C GP9, RST GP8, OCS GP7, SDCS GP6, GND pin 8; VCC pin 39 (VSYS)
 * Screen and SD card use the main program's drivers (src/drivers/ssd1331.c,
 * spi_bus.c, sd_spi.c). At start-up every part is checked and the results
 * are shown on the screen (after the colour bars) and printed to the
 * Serial Monitor. Every problem is shown on the screen in red.
 *
 * Use: put water in, press Blank (or type BLANK). Put a sample in, press
 * Sample (or type SAMPLE). Each reading = lamp off (dark) then lamp on (lit).
 *   T = (sample lit - sample dark) / (blank lit - blank dark),  A = -log10(T)
 * The screen shows the absorbance of a few channels; USB prints all 18.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "config.h"
#include "drivers/spi_bus.h"
#include "drivers/ssd1331.h"
#include "drivers/sd_spi.h"

/* ---------- pins ---------- */
#define SENSOR_SDA 20
#define SENSOR_SCL 21
#define LAMP_PIN    0
#define BTN_BLANK  2
#define BTN_SAMPLE 3
#define LED_PIN    PICO_DEFAULT_LED_PIN
#define SENSOR     0x39
#define LED_MIN_COUNTS  200   /* lamp must add at least this many counts (unchanged threshold) */
#define DARK_MAX_COUNTS 900   /* lamp off: brightest channel below this = dark enough (5 % of 18000) */

/* ---------- screen (colour OLED, from step 4): 4 messages on lines 0, 2, 4, 6 ---------- */
static void screen_c(uint16_t colour, const char *a, const char *b, const char *c, const char *d) {
    ssd1331_clear();
    const char *l[4] = {a, b, c, d};
    for (int i = 0; i < 4; i++) if (l[i]) {
        ssd1331_text(i * 2, 0, l[i], i == 0 ? colour : C_WHITE);
        printf("# screen: %s\n", l[i]);
    }
    ssd1331_show();
}
static void screen(const char *a, const char *b, const char *c, const char *d) { screen_c(C_CYAN, a, b, c, d); }
static void screen_err(const char *a, const char *b, const char *c, const char *d) { screen_c(C_RED, a, b, c, d); }

/* ---------- sensor (from steps 2-3) ---------- */
static bool wr(uint8_t reg, uint8_t val) {
    uint8_t b[2] = {reg, val};
    return i2c_write_timeout_us(i2c0, SENSOR, b, 2, false, 5000) == 2;
}
static bool rd(uint8_t reg, uint8_t *dst, size_t n) {
    if (i2c_write_timeout_us(i2c0, SENSOR, &reg, 1, true, 5000) != 1) return false;
    return i2c_read_timeout_us(i2c0, SENSOR, dst, n, false, 20000) == (int)n;
}
static bool sensor_setup(void) {
    uint8_t id = 0;
    wr(0xBF, 0x10); bool ok = rd(0x5A, &id, 1); wr(0xBF, 0x00);
    printf("# sensor ID 0x%02X %s\n", id, ok && id == 0x81 ? "OK" : "WRONG");
    if (!ok || id != 0x81) return false;
    wr(0x80, 0x01); sleep_ms(5);
    wr(0x81, 29);
    uint8_t astep[3] = {0xD4, 599 & 0xFF, 599 >> 8};
    i2c_write_timeout_us(i2c0, SENSOR, astep, 3, false, 5000);
    wr(0xC6, 3);                                   /* gain 4x */
    uint8_t v; rd(0xD6, &v, 1); wr(0xD6, (uint8_t)((v & 0x9F) | (3 << 5)));
    return true;
}
static bool read18(float out[18]) {              /* average of 3 readings */
    for (int i = 0; i < 18; i++) out[i] = 0;
    for (int n = 0; n < 3; n++) {
        wr(0x80, 0x03);
        uint8_t st = 0;
        for (int t = 0; t < 500 && !(st & 0x40); t++) { rd(0x90, &st, 1); sleep_ms(1); }
        if (!(st & 0x40)) { wr(0x80, 0x01); return false; }
        uint8_t a; rd(0x94, &a, 1);
        uint8_t buf[36];
        bool ok = rd(0x95, buf, 36);
        wr(0x80, 0x01);
        if (!ok) return false;
        for (int i = 0; i < 18; i++) out[i] += (buf[2 * i] | (buf[2 * i + 1] << 8)) / 3.0f;
    }
    return true;
}
/* dark (lamp off) then lit (lamp on); net = lit - dark */
static float last_dark_max;
static bool measure(float net[18], float *max_lit) {
    float dark[18], lit[18];
    gpio_put(LAMP_PIN, 0); sleep_ms(100);
    if (!read18(dark)) return false;
    gpio_put(LAMP_PIN, 1); sleep_ms(200);
    bool ok = read18(lit);
    gpio_put(LAMP_PIN, 0);
    if (!ok) return false;
    *max_lit = 0; last_dark_max = 0;
    for (int i = 0; i < 18; i++) {
        net[i] = lit[i] - dark[i];
        if (lit[i] > *max_lit) *max_lit = lit[i];
        if (dark[i] > last_dark_max) last_dark_max = dark[i];
    }
    return true;
}

/* 18 read-out slots -> channel names (cycle 1, 2, 3 of the auto-SMUX) */
static const char *SLOT[18] = {"FZ","FY","FXL","NIR","VIS","VIS","F2","F3","F4","F6","VIS","VIS",
                               "F1","F7","F8","F5","VIS","VIS"};

/* ---------- SD card check (from step 7) ---------- */
/* 0 = OK, 1 = no answer, 2 = would not start, 3 = read failed, 4 = not formatted */
static int sd_check(void) {
    sdc_status_t st = sd_spi_init();
    if (st == SDC_NO_ANSWER) return 1;
    if (st != SDC_OK) return 2;
    static uint8_t b[512];
    if (!sd_spi_read(b, 0, 1)) return 3;
    return b[510] == 0x55 && b[511] == 0xAA ? 0 : 4;
}

/* ---------- the two actions ---------- */
static float blank_net[18];
static bool have_blank;

static bool do_blank(void) {
    screen("Measuring blank", NULL, NULL, NULL);
    float mx;
    if (!measure(blank_net, &mx)) { screen_err("Blank FAILED", "sensor no data", NULL, NULL); return false; }
    if (mx >= 65000) { screen_err("Blank too bright", "(saturated)", NULL, NULL); return false; }
    float bmax = 0; for (int i = 0; i < 18; i++) if (blank_net[i] > bmax) bmax = blank_net[i];
    printf("# blank: lamp adds %.0f counts (brightest channel)\n", bmax);
    if (bmax < LED_MIN_COUNTS) {                 /* no usable light: A would be meaningless */
        char l[22]; snprintf(l, sizeof l, "lamp adds %.0f", bmax);
        screen_err("Blank too dim", l, "LED must shine", "on the sensor");
        return false;
    }
    have_blank = true;
    printf("BLANK net:");
    for (int i = 0; i < 18; i++) printf(" %.0f", blank_net[i]);
    printf("\n");
    char l[22]; snprintf(l, sizeof l, "max lit %.0f", mx);
    screen("Blank stored", "Insert sample,", "press Sample", l);
    return true;
}

static bool do_sample(void) {
    if (!have_blank) { screen_err("No blank yet", "Insert water,", "press Blank", NULL); return false; }
    screen("Measuring sample", NULL, NULL, NULL);
    float net[18], mx, A[18];
    if (!measure(net, &mx)) { screen_err("Sample FAILED", "sensor no data", NULL, NULL); return false; }
    printf("SAMPLE A:");
    for (int i = 0; i < 18; i++) {
        float T = blank_net[i] > 1 ? net[i] / blank_net[i] : 1.0f;   /* no light in this channel: A = 0 */
        if (T < 0.001f) T = 0.001f;                                    /* also catches negative net */
        A[i] = -log10f(T);
        printf(" %s=%.3f", SLOT[i], A[i]);
    }
    printf("\n");
    char a[22], b[22], c[22];
    snprintf(a, sizeof a, "F1 405nm A=%.2f", A[12]);   /* violet */
    snprintf(b, sizeof b, "F4 515nm A=%.2f", A[8]);    /* green  */
    snprintf(c, sizeof c, "F6 640nm A=%.2f", A[9]);    /* red    */
    screen("Sample result", a, b, c);
    return true;
}

/* ---------- inputs ---------- */
static bool pressed(uint pin, bool *last) {
    bool now = gpio_get(pin), hit = false;          /* 1 = pressed (button to 3V3) */
    if (!*last && now) { sleep_ms(30); hit = gpio_get(pin); }
    *last = now;
    return hit;
}

static int usb_command(void) {                   /* 1 = BLANK, 2 = SAMPLE */
    static char line[32]; static int len;
    int ch;
    while ((ch = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
        if (ch == '\r' || ch == '\n') {
            line[len] = 0; len = 0;
            for (char *p = line; *p; p++) *p = (char)toupper((unsigned char)*p);
            if (!strcmp(line, "BLANK")) return 1;
            if (!strcmp(line, "SAMPLE")) return 2;
            if (line[0]) printf("# commands: BLANK, SAMPLE\n");
        } else if (len < 31) line[len++] = (char)ch;
    }
    return 0;
}

int main(void) {
    stdio_init_all();
    gpio_init(LED_PIN); gpio_set_dir(LED_PIN, GPIO_OUT);
    spi_bus_init();                               /* both chip selects high */
    ssd1331_init();
    ssd1331_text(0, 0, "Step 8 check", C_CYAN);   /* colour bars = the screen test */
    ssd1331_fill(0, 16, 32, 24, C_RED);
    ssd1331_fill(32, 16, 32, 24, C_GREEN);
    ssd1331_fill(64, 16, 32, 24, C_BLUE);
    ssd1331_text(7, 0, "Starting...", C_YELLOW);
    ssd1331_show();
    gpio_init(LAMP_PIN); gpio_set_dir(LAMP_PIN, GPIO_OUT); gpio_put(LAMP_PIN, 0);
    const uint btn[2] = {BTN_BLANK, BTN_SAMPLE};
    for (int i = 0; i < 2; i++) { gpio_init(btn[i]); gpio_set_dir(btn[i], GPIO_IN); gpio_pull_down(btn[i]); }

    /* blink while waiting up to 5 s for the Serial Monitor, so the check is not missed */
    for (int i = 0; i < 50 && (i < 20 || !stdio_usb_connected()); i++) { gpio_put(LED_PIN, i & 1); sleep_ms(100); }
    gpio_put(LED_PIN, 0);
    printf("\n# step 8: final hardware check (sensor, screen, LED, dark, buttons, SD)\n");

    i2c_init(i2c0, 100 * 1000);
    gpio_set_function(SENSOR_SDA, GPIO_FUNC_I2C); gpio_pull_up(SENSOR_SDA);
    gpio_set_function(SENSOR_SCL, GPIO_FUNC_I2C); gpio_pull_up(SENSOR_SCL);

    /* ---- hardware check ---- */
    printf("# ---- hardware check ----\n");
    uint8_t d;
    bool sensor_ack = i2c_read_timeout_us(i2c0, SENSOR, &d, 1, false, 2000) >= 0;
    printf("# Screen (SPI1): cannot be read back - you should see red, green and blue bars\n");
    printf("# Sensor (0x39 on GP20/21): %s\n", sensor_ack ? "OK" : "NOT FOUND - check sensor wires");
    bool sensor_ok = sensor_ack && sensor_setup();

    /* Two separate light checks, both from one lamp-off / lamp-on reading:
     *  LED  : the sensor sees more light with the lamp on than off (LED wired and working)
     *  Dark : with the lamp off, the sensor sees little room light (lid / enclosure)  */
    float net[18], mx = 0;
    bool lamp_ok = false, dark_ok = false;
    if (sensor_ok && measure(net, &mx)) {
        float mnet = 0; for (int i = 0; i < 18; i++) if (net[i] > mnet) mnet = net[i];
        lamp_ok = mnet > LED_MIN_COUNTS || mx >= 65000;
        dark_ok = last_dark_max < DARK_MAX_COUNTS;
        printf("# LED    (GP0): %s (lamp adds %.0f counts; needs > %d)\n",
               lamp_ok ? "OK" : "NOT SEEN - check transistor, LED, or point LED at sensor", mnet, LED_MIN_COUNTS);
        printf("# Dark   (lamp off): %s (room light %.0f counts; must be < %d)\n",
               dark_ok ? "OK" : "TOO BRIGHT - close the lid / cover the sensor", last_dark_max, DARK_MAX_COUNTS);
    } else printf("# LED / Dark: not tested (no sensor)\n");

    bool b_ok = !gpio_get(BTN_BLANK), s_ok = !gpio_get(BTN_SAMPLE);   /* 0 = released */
    printf("# Buttons (GP2/GP3): blank %s, sample %s\n", b_ok ? "OK" : "STUCK PRESSED", s_ok ? "OK" : "STUCK PRESSED");

    static const char *SDMSG[5] = {"OK", "NO ANSWER - card in? MOSI/MISO/SCK/SDCS wires? VCC?", "card did not start",
                                   "block read failed", "readable but not formatted (FAT32)"};
    int sd = sd_check();
    printf("# SD card (SPI1 GP10-12, SDCS GP6, CD GP13 = %d): %s\n", spi_bus_cd_level(), SDMSG[sd]);

    char l0[22], l1[22], l2[22], l3[22];
    snprintf(l0, sizeof l0, "Sensor  %s", sensor_ok ? "OK" : "FAIL");
    snprintf(l1, sizeof l1, "LED %s  Dark %s", lamp_ok ? "OK" : "FAIL", dark_ok ? "OK" : "FAIL");
    snprintf(l2, sizeof l2, "Buttons %s", b_ok && s_ok ? "OK" : "FAIL");
    snprintf(l3, sizeof l3, "SD %s", sd == 0 ? "OK" : "FAIL");
    bool all_ok = sensor_ok && lamp_ok && dark_ok && b_ok && s_ok && sd == 0;
    /* one line per part, green = OK, red = problem; if you can read this, the screen works */
    ssd1331_clear();
    ssd1331_text(0, 0, all_ok ? "Check PASSED" : "Check FAILED", all_ok ? C_GREEN : C_RED);
    ssd1331_text(2, 0, l0, sensor_ok ? C_GREEN : C_RED);
    ssd1331_text(3, 0, l1, lamp_ok && dark_ok ? C_GREEN : C_RED);
    ssd1331_text(4, 0, l2, b_ok && s_ok ? C_GREEN : C_RED);
    ssd1331_text(5, 0, l3, sd == 0 ? C_GREEN : C_RED);
    ssd1331_text(6, 0, "Screen OK", C_GREEN);
    ssd1331_show();
    printf("# screen: %s / %s / %s / %s\n", l0, l1, l2, l3);
    printf("# ---- check %s ----\n", all_ok ? "PASSED" : "FAILED");
    sleep_ms(3000);

    if (sensor_ok) screen("Ready", "Insert water,", "press Blank", all_ok ? NULL : "(see USB: FAIL)");
    else           screen_err("Sensor not found", "check GP20/GP21", NULL, NULL);

    bool lb = false, ls = false;
    while (true) {
        int c = usb_command();
        if (pressed(BTN_BLANK, &lb))  c = 1;
        if (pressed(BTN_SAMPLE, &ls)) c = 2;
        if (c) {
            gpio_put(LED_PIN, 1);
            if (!sensor_ok) sensor_ok = sensor_setup();
            if (!sensor_ok) screen_err("Sensor not found", "check GP20/GP21", NULL, NULL);
            else if (c == 1) do_blank();
            else do_sample();
            gpio_put(LED_PIN, 0);
        }
        sleep_ms(5);
    }
}
