/*
 * STEP 9 - diagnostic for the two parts that still fail: AS7343 sensor and SD card.
 * Prints a report to the Serial Monitor every 10 s (press Enter to run it again now).
 * Nothing is written to the SD card; only block 0 is read.
 *
 * Wiring checked (wiring_pico1.pdf):
 *   AS7343: SDA pin 26 GP20, SCL pin 27 GP21, INT pin 24 GP18, GPIO pin 25 GP19,
 *           VIN stripboard pos 2 = pos 8 = pin 36 3V3, GND any Pico GND
 *   Breakout: GND pin 8, VCC pin 39 VSYS, SDCS pin 9 GP6, OCS pin 10 GP7, RST pin 11 GP8,
 *           D/C pin 12 GP9, SCK pin 14 GP10, MOSI pin 15 GP11, MISO pin 16 GP12, CD pin 17 GP13
 *
 * SENSOR part
 *   A. Line levels: SDA/SCL read with no pull, with the Pico pull-down and with the
 *      Pico pull-up. The breakout has its own pull-ups, so a powered sensor reads 1
 *      even against the pull-down. 0 against the pull-up = shorted to GND.
 *   B. SDA/SCL short test: drives one low and reads the other.
 *   C. Bit-banged probe of 0x39 with SDA/SCL as wired and swapped.
 *   D. Hardware I2C0 scan at 10 kHz and 100 kHz, chip ID (expect 0x81), INT level.
 * SD part
 *   E. CD level and MISO level (card deselected).
 *   F. Card start-up step by step at 100 kHz and 400 kHz, printing every answer,
 *      ACMD41 for up to 3 s, then OCR (card type) and block 0 (expect 55 AA).
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"

#define SDA   20
#define SCL   21
#define INTP  18
#define AGPIO 19
#define ADDR  0x39

#define SPI   spi1
#define SCK   10
#define MOSI  11
#define MISO  12
#define SDCS  6
#define OCS   7
#define ORST  8
#define ODC   9
#define CD    13

static int problems;
static void bad(const char *s) { printf("   !! %s\n", s); problems++; }

/* ------------------------------------------------------------ sensor */

static int level(uint pin, int pull) {          /* pull: 0 none, -1 down, 1 up */
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_set_pulls(pin, pull > 0, pull < 0);
    sleep_us(200);
    return gpio_get(pin);
}

static void line_levels(void) {
    printf("\n[A] I2C line levels  (none / pull-down / pull-up)\n");
    const uint pins[2] = {SDA, SCL};
    const char *nm[2] = {"SDA GP20 pin 26", "SCL GP21 pin 27"};
    for (int i = 0; i < 2; i++) {
        int n = level(pins[i], 0), d = level(pins[i], -1), u = level(pins[i], 1);
        printf("   %s: %d / %d / %d  ", nm[i], n, d, u);
        if (d == 1 && u == 1)      printf("OK (sensor pull-up present, so the sensor has power)\n");
        else if (u == 0)           { printf("\n"); bad("line stuck LOW even with the pull-up: shorted to GND, or the sensor holds it"); }
        else                       { printf("\n"); bad("no pull-up from the sensor board: wire not connected, or sensor VIN/GND has no power"); }
    }
}

static void short_test(void) {
    printf("\n[B] SDA/SCL short test\n");
    const uint a[2] = {SDA, SCL}, b[2] = {SCL, SDA};
    bool sh = false;
    for (int i = 0; i < 2; i++) {
        level(b[i], 1);
        gpio_init(a[i]); gpio_set_dir(a[i], GPIO_OUT); gpio_put(a[i], 0);
        sleep_us(200);
        if (gpio_get(b[i]) == 0) sh = true;
        gpio_set_dir(a[i], GPIO_IN);
    }
    if (sh) bad("pulling one line low also pulls the other low: SDA and SCL are joined (solder bridge?)");
    else printf("   OK, not joined\n");
}

/* bit-banged I2C (open drain via direction) */
static uint bsda, bscl;
static void rel(uint p) { gpio_set_dir(p, GPIO_IN); }
static void low(uint p) { gpio_put(p, 0); gpio_set_dir(p, GPIO_OUT); }
static void dly(void)   { sleep_us(20); }       /* ~20 kHz */
static bool bb_probe(uint sda, uint scl, uint8_t addr) {
    bsda = sda; bscl = scl;
    level(sda, 1); level(scl, 1);
    rel(bscl); rel(bsda); dly();
    for (int i = 0; i < 9; i++) { low(bscl); dly(); rel(bscl); dly(); }   /* free a stuck bus */
    low(bsda); dly(); low(bscl); dly();                                      /* start */
    uint8_t byte = (uint8_t)(addr << 1);                                     /* write */
    for (int i = 7; i >= 0; i--) {
        if (byte & (1 << i)) rel(bsda); else low(bsda);
        dly(); rel(bscl); dly(); low(bscl);
    }
    rel(bsda); dly(); rel(bscl); dly();
    bool ack = gpio_get(bsda) == 0;
    low(bscl); dly(); low(bsda); dly(); rel(bscl); dly(); rel(bsda); dly();  /* stop */
    return ack;
}

static void bitbang(void) {
    printf("\n[C] Bit-banged probe of 0x39\n");
    bool as_wired = bb_probe(SDA, SCL, ADDR);
    bool swapped  = bb_probe(SCL, SDA, ADDR);
    printf("   as wired (SDA GP20, SCL GP21): %s\n", as_wired ? "ANSWERS" : "no answer");
    printf("   swapped  (SDA GP21, SCL GP20): %s\n", swapped ? "ANSWERS" : "no answer");
    if (!as_wired && swapped) bad("sensor answers with SDA and SCL swapped: swap the wires on pins 26 and 27");
    if (!as_wired && !swapped) bad("no answer either way: check sensor power (VIN 3.3 V, GND) and the two wires");
}

static bool rd(uint8_t reg, uint8_t *v) {
    if (i2c_write_timeout_us(i2c0, ADDR, &reg, 1, true, 5000) != 1) return false;
    return i2c_read_timeout_us(i2c0, ADDR, v, 1, false, 5000) == 1;
}
static bool wr(uint8_t reg, uint8_t val) {
    uint8_t b[2] = {reg, val};
    return i2c_write_timeout_us(i2c0, ADDR, b, 2, false, 5000) == 2;
}

static void hw_i2c(void) {
    printf("\n[D] Hardware I2C0 scan\n");
    const uint hz[2] = {10000, 100000};
    bool seen = false;
    for (int k = 0; k < 2; k++) {
        i2c_init(i2c0, hz[k]);
        gpio_set_function(SDA, GPIO_FUNC_I2C);
        gpio_set_function(SCL, GPIO_FUNC_I2C);
        gpio_pull_up(SDA); gpio_pull_up(SCL);
        printf("   %3u kHz:", hz[k] / 1000);
        int n = 0;
        for (int a = 0x08; a < 0x78; a++) {
            uint8_t d;
            if (i2c_read_timeout_us(i2c0, a, &d, 1, false, 3000) >= 0) { printf(" 0x%02X", a); n++; if (a == ADDR) seen = true; }
        }
        printf(n ? "\n" : " nothing\n");
    }
    if (seen) {
        uint8_t id = 0;
        wr(0xBF, 0x10);
        bool ok = rd(0x5A, &id);
        wr(0xBF, 0x00);
        printf("   chip ID 0x%02X %s\n", id, ok && id == 0x81 ? "OK (AS7343)" : "WRONG (expect 0x81)");
        if (!ok || id != 0x81) bad("something answers at 0x39 but it is not an AS7343");
    } else if (problems == 0) {
        bad("hardware I2C sees nothing although the lines look fine");
    }
    int it = level(INTP, 1);
    printf("   INT GP18 pin 24 idle = %d %s\n", it, it ? "(OK, idle high)" : "(low: data ready, or shorted to GND)");
    i2c_deinit(i2c0);
}

/* ------------------------------------------------------------ SD card */

static uint8_t x(uint8_t b) { uint8_t r; spi_write_read_blocking(SPI, &b, &r, 1); return r; }
static void cs(bool on) { x(0xFF); gpio_put(SDCS, !on); x(0xFF); }

static uint8_t cmd(uint8_t c, uint32_t arg) {
    cs(false); cs(true);                          /* CS high then low around every command */
    for (int i = 0; i < 50000 && x(0xFF) != 0xFF; i++) ;   /* wait while busy */
    uint8_t crc = c == 0 ? 0x95 : c == 8 ? 0x87 : 0x01;
    uint8_t f[6] = {(uint8_t)(0x40 | c), (uint8_t)(arg >> 24), (uint8_t)(arg >> 16), (uint8_t)(arg >> 8), (uint8_t)arg, crc};
    for (int i = 0; i < 6; i++) x(f[i]);
    uint8_t r = 0xFF;
    for (int i = 0; i < 16 && (r & 0x80); i++) r = x(0xFF);
    return r;
}

static const char *r1txt(uint8_t r) {
    if (r == 0xFF) return "no answer (MISO stays high)";
    if (r == 0x00) return "ready";
    if (r == 0x01) return "idle";
    if (r & 0x04)  return "illegal command";
    if (r & 0x08)  return "CRC error";
    return "error";
}

static bool sd_try(uint hz) {
    printf("   --- at %u kHz ---\n", hz / 1000);
    spi_set_baudrate(SPI, hz);
    gpio_put(OCS, 1); gpio_put(SDCS, 1);
    sleep_ms(5);
    for (int i = 0; i < 20; i++) x(0xFF);         /* 160 wake-up clocks, CS high */

    uint8_t r = 0xFF;
    for (int i = 0; i < 20 && r != 0x01; i++) r = cmd(0, 0);
    printf("   CMD0  (reset)      -> 0x%02X %s\n", r, r1txt(r));
    if (r != 0x01) {
        if (r == 0xFF) bad("card does not answer: card seated? SDCS pin 9, MISO pin 16, VCC on VSYS?");
        else bad("odd answer to reset: check SCK/MOSI/MISO and that OCS (pin 10) is high");
        cs(false);
        return false;
    }
    bool v2 = false;
    r = cmd(8, 0x1AA);
    uint8_t r7[4] = {0};
    if (r == 0x01) { for (int i = 0; i < 4; i++) r7[i] = x(0xFF); v2 = true; }
    printf("   CMD8  (voltage)    -> 0x%02X %s", r, r1txt(r));
    if (v2) printf(", echo %02X %02X %02X %02X %s", r7[0], r7[1], r7[2], r7[3],
                   (r7[2] == 1 && r7[3] == 0xAA) ? "OK (SD v2 card)" : "WRONG (expect .. .. 01 AA)");
    else printf(" (old SD v1 card)");
    printf("\n");

    uint64_t t0 = time_us_64();
    int tries = 0;
    uint8_t r55 = 0xFF;
    do {
        r55 = cmd(55, 0);
        r = (r55 <= 1) ? cmd(41, v2 ? 0x40000000 : 0) : r55;
        tries++;
        if (r == 0x01) sleep_ms(5);
    } while (r == 0x01 && time_us_64() - t0 < 3000000);
    uint32_t ms = (uint32_t)((time_us_64() - t0) / 1000);
    printf("   ACMD41 (start)     -> 0x%02X %s after %d tries, %lu ms (last CMD55 0x%02X)\n",
           r, r1txt(r), tries, (unsigned long)ms, r55);
    if (r != 0x00) {
        if (r == 0x01) bad("card stays idle for 3 s: try another card (32 GB or less), check VCC near 4.7 V on the breakout during the test");
        else bad("card refused the start command: try another card");
        cs(false);
        return false;
    }
    if (ms > 900) printf("   note: the card took %lu ms; the main firmware waited only 1000 ms\n", (unsigned long)ms);

    bool blk = false;
    if (v2) {
        r = cmd(58, 0);
        uint8_t o[4];
        for (int i = 0; i < 4; i++) o[i] = x(0xFF);
        blk = (o[0] & 0x40) != 0;
        printf("   CMD58 (OCR)        -> 0x%02X, OCR %02X %02X %02X %02X: %s\n", r, o[0], o[1], o[2], o[3],
               blk ? "SDHC/SDXC" : "standard capacity");
    }
    if (!blk) { r = cmd(16, 512); printf("   CMD16 (512 B)      -> 0x%02X %s\n", r, r1txt(r)); }

    r = cmd(17, 0);
    printf("   CMD17 (read blk 0) -> 0x%02X %s\n", r, r1txt(r));
    if (r != 0x00) { bad("card started but would not read"); cs(false); return false; }
    uint8_t tok = 0xFF;
    for (int i = 0; i < 100000 && tok == 0xFF; i++) tok = x(0xFF);
    if (tok != 0xFE) { printf("   data token 0x%02X\n", tok); bad("no data from the card (MISO problem?)"); cs(false); return false; }
    static uint8_t b[512];
    for (int i = 0; i < 512; i++) b[i] = x(0xFF);
    x(0xFF); x(0xFF);
    cs(false);
    printf("   block 0 ends %02X %02X %s, partition type 0x%02X", b[510], b[511],
           (b[510] == 0x55 && b[511] == 0xAA) ? "(OK)" : "(expect 55 AA: card not formatted?)", b[450]);
    if (b[450] == 0x0B || b[450] == 0x0C) printf(" = FAT32 OK\n");
    else if (b[450] == 0x07) printf(" = exFAT/NTFS: reformat as FAT32\n");
    else if (b[0] == 0xEB || b[0] == 0xE9) printf(" (no partition table, FAT boot sector)\n");
    else printf(" = not FAT32: reformat as FAT32\n");
    return true;
}

static void sd_diag(void) {
    printf("\n[E] SD card lines\n");
    spi_init(SPI, 100000);
    gpio_set_function(SCK, GPIO_FUNC_SPI);
    gpio_set_function(MOSI, GPIO_FUNC_SPI);
    gpio_init(SDCS); gpio_set_dir(SDCS, GPIO_OUT); gpio_put(SDCS, 1);
    gpio_init(OCS);  gpio_set_dir(OCS, GPIO_OUT);  gpio_put(OCS, 1);
    gpio_init(ORST); gpio_set_dir(ORST, GPIO_OUT); gpio_put(ORST, 1);
    gpio_init(ODC);  gpio_set_dir(ODC, GPIO_OUT);  gpio_put(ODC, 1);
    int cd = level(CD, 1);
    printf("   CD GP13 pin 17 = %d (main code expects 0 with a card in)\n", cd);
    int md = level(MISO, -1), mu = level(MISO, 1);
    printf("   MISO GP12 pin 16, card idle: %d with pull-down, %d with pull-up %s\n", md, mu,
           (md == 0 && mu == 1) ? "(floating: normal when the card is not selected)" :
           (md == 1 && mu == 1) ? "(held high: OK)" : "(held LOW: MISO shorted to GND?)");
    gpio_set_function(MISO, GPIO_FUNC_SPI);
    gpio_pull_up(MISO);                           /* the card needs MISO high while it wakes */

    printf("\n[F] SD card start-up\n");
    if (!sd_try(100000)) sd_try(400000);
    else printf("   card OK at 100 kHz\n");
    spi_deinit(SPI);
}

int main(void) {
    stdio_init_all();
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    for (int i = 0; i < 50 && !stdio_usb_connected(); i++) sleep_ms(100);
    sleep_ms(500);
    for (int run = 1;; run++) {
        problems = 0;
        gpio_put(PICO_DEFAULT_LED_PIN, 1);
        printf("\n================ STEP 9 DIAGNOSTIC, run %d ================\n", run);
        printf("SENSOR (AS7343)\n");
        line_levels();
        short_test();
        bitbang();
        hw_i2c();
        int sp = problems;
        printf("\nSD CARD\n");
        sd_diag();
        printf("\n---------------- SUMMARY ----------------\n");
        printf("Sensor: %s\n", sp ? "PROBLEM - see the !! lines" : "OK");
        printf("SD card: %s\n", problems - sp ? "PROBLEM - see the !! lines" : "OK");
        printf("Copy everything from ==== to here and send it. Next run in 10 s (Enter = now).\n");
        gpio_put(PICO_DEFAULT_LED_PIN, 0);
        absolute_time_t until = make_timeout_time_ms(10000);
        while (!time_reached(until)) {
            int c = getchar_timeout_us(100000);
            if (c == '\r' || c == '\n') break;
        }
    }
}
