/*
 * STEP 3 - does the lamp switch on and off?
 * Wiring: GP0 (pin 1) -> 1 k -> 2N3904 base; LED + 39 R from the 5 V rail
 * to the collector; emitter -> GND. Sensor still on GP20/GP21 (step 2).
 * Every 2 s: lamp OFF, read sensor; lamp ON, read sensor; prints both maxima.
 * Pass: you see the LED flash, and "lit" is much bigger than "dark"
 * (prints LAMP OK). Point the LED at the sensor, or put them in the box.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

#define LAMP_PIN  0
#define SDA_PIN 20
#define SCL_PIN 21
#define ADDR    0x39

static bool wr(uint8_t reg, uint8_t val) {
    uint8_t b[2] = {reg, val};
    return i2c_write_timeout_us(i2c0, ADDR, b, 2, false, 5000) == 2;
}
static bool rd(uint8_t reg, uint8_t *dst, size_t n) {
    if (i2c_write_timeout_us(i2c0, ADDR, &reg, 1, true, 5000) != 1) return false;
    return i2c_read_timeout_us(i2c0, ADDR, dst, n, false, 20000) == (int)n;
}

static void scan(void) {
    printf("I2C scan:");
    int found = 0;
    for (int a = 0x08; a < 0x78; a++) {
        uint8_t d;
        if (i2c_read_timeout_us(i2c0, a, &d, 1, false, 2000) >= 0) { printf(" found 0x%02X", a); found++; }
    }
    printf(found ? "\n" : " nothing - check SDA/SCL/VIN/GND\n");
}

static bool setup_sensor(void) {
    uint8_t id = 0;
    wr(0xBF, 0x10);                     /* bank 1 */
    bool ok = rd(0x5A, &id, 1);
    wr(0xBF, 0x00);                     /* bank 0 */
    printf("ID 0x%02X %s\n", id, ok && id == 0x81 ? "OK" : "WRONG (expect 0x81)");
    if (!ok || id != 0x81) return false;
    wr(0x80, 0x01);                     /* power on */
    sleep_ms(5);
    wr(0x81, 29);                       /* ATIME */
    uint8_t astep[3] = {0xD4, 599 & 0xFF, 599 >> 8};   /* ASTEP = 599 -> 50 ms */
    i2c_write_timeout_us(i2c0, ADDR, astep, 3, false, 5000);
    wr(0xC6, 3);                        /* gain 4x */
    uint8_t v; rd(0xD6, &v, 1);
    wr(0xD6, (uint8_t)((v & 0x9F) | (3 << 5)));        /* 18-channel auto SMUX */
    return true;
}

static int read_max(void) {          /* brightest of the 18 channels, -1 = error */
    wr(0x80, 0x03);
    uint8_t st = 0;
    for (int t = 0; t < 500 && !(st & 0x40); t++) { rd(0x90, &st, 1); sleep_ms(1); }
    if (!(st & 0x40)) { wr(0x80, 0x01); return -1; }
    uint8_t a; rd(0x94, &a, 1);
    uint8_t buf[36];
    bool ok = rd(0x95, buf, 36);
    wr(0x80, 0x01);
    if (!ok) return -1;
    int m = 0;
    for (int i = 0; i < 18; i++) { int c = buf[2 * i] | (buf[2 * i + 1] << 8); if (c > m) m = c; }
    return m;
}

int main(void) {
    stdio_init_all();
    gpio_init(LAMP_PIN);
    gpio_set_dir(LAMP_PIN, GPIO_OUT);
    gpio_put(LAMP_PIN, 0);
    i2c_init(i2c0, 100 * 1000);
    gpio_set_function(SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(SDA_PIN);
    gpio_pull_up(SCL_PIN);
    sleep_ms(2000);

    for (int n = 1; ; n++) {
        printf("\n--- step 3, loop %d ---\n", n);
        if (!setup_sensor()) { sleep_ms(1000); continue; }
        gpio_put(LAMP_PIN, 0); sleep_ms(200);
        int dark = read_max();
        gpio_put(LAMP_PIN, 1); sleep_ms(200);
        int lit = read_max();
        sleep_ms(500);                  /* keep it on a moment so you can see it */
        gpio_put(LAMP_PIN, 0);
        printf("dark %d   lit %d   -> %s\n", dark, lit,
               dark < 0 || lit < 0 ? "SENSOR READ FAILED" :
               lit >= 65000 ? "LAMP OK but saturating (sensor too close / too bright)" :
               lit > 2 * dark + 200 ? "LAMP OK" : "NO LIGHT SEEN - check GP5, MOSFET, LED, resistor");
        sleep_ms(1500);
    }
}
