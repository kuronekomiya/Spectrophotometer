/*
 * STEP 2 - is the AS7343 sensor wired and answering?
 * Wiring: SDA -> GP20 (pin 26), SCL -> GP21 (pin 27), VIN -> 3V3 (pin 36, stripboard pos 2/8), GND -> GND.
 * Once a second it:
 *   1. scans the I2C bus and prints every address that answers (expect 0x39)
 *   2. reads the chip ID (expect 0x81)
 *   3. takes one reading and prints the 18 raw channel counts
 * Pass: "found 0x39", "ID 0x81 OK", and counts that rise when you shine a
 * phone torch on the sensor and fall when you cover it.
 * The LED blinks each loop so you can see the program is running.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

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

static void read_channels(void) {
    wr(0x80, 0x03);                     /* power on + start measuring */
    uint8_t st = 0;
    for (int t = 0; t < 500 && !(st & 0x40); t++) { rd(0x90, &st, 1); sleep_ms(1); }
    if (!(st & 0x40)) { printf("no data ready (timeout)\n"); wr(0x80, 0x01); return; }
    uint8_t a; rd(0x94, &a, 1);         /* latch */
    uint8_t buf[36];
    if (!rd(0x95, buf, 36)) { printf("read failed\n"); wr(0x80, 0x01); return; }
    wr(0x80, 0x01);
    printf("counts:");
    for (int i = 0; i < 18; i++) printf(" %u", buf[2 * i] | (buf[2 * i + 1] << 8));
    printf("\n");
}

int main(void) {
    stdio_init_all();
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    i2c_init(i2c0, 100 * 1000);
    gpio_set_function(SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(SDA_PIN);
    gpio_pull_up(SCL_PIN);
    sleep_ms(2000);                     /* time to open the Serial Monitor */

    for (int n = 1; ; n++) {
        gpio_put(PICO_DEFAULT_LED_PIN, 1);
        printf("\n--- step 2, loop %d ---\n", n);
        scan();
        if (setup_sensor()) read_channels();
        gpio_put(PICO_DEFAULT_LED_PIN, 0);
        sleep_ms(1000);
    }
}
