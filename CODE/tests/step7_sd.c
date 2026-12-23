/*
 * STEP 7 - does the microSD card answer?
 * Card: the microSD slot on the Adafruit 0.96" colour OLED breakout, on SPI1
 * (shared with the screen; the screen's CS is held high here):
 *   SDCS -> pin 9  GP6       SCK  -> pin 14 GP10 (SPI1 SCK)
 *   MOSI -> pin 15 GP11      MISO -> pin 16 GP12 (SPI1 RX)
 *   CD   -> pin 17 GP13      (card detect, optional)
 *   OCS  -> pin 10 GP7       (screen CS: held high so the screen ignores the card traffic)
 *   VCC  -> pin 39 (VSYS; the board has its own 3.3 V regulator), GND -> pin 8
 * No file system yet: it just wakes the card up and reads block 0, which
 * proves the wiring. Pass: "CARD OK" and the block 0 signature 55 AA.
 * Insert a microSD card first (FAT32 formatted). Also prints the CD pin
 * level with and without a card, so SD_CD_CARD_IN_LEVEL in config.h can be set.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"

#define SPI   spi1
#define SCK   10
#define MOSI  11
#define MISO  12
#define CS    6       /* SDCS */
#define OCS   7       /* screen CS: keep high */
#define CD    13

static uint8_t xfer(uint8_t b) { uint8_t r; spi_write_read_blocking(SPI, &b, &r, 1); return r; }

static uint8_t command(uint8_t cmd, uint32_t arg, uint8_t crc) {
    xfer(0xFF);
    uint8_t f[6] = {(uint8_t)(0x40 | cmd), arg >> 24, arg >> 16, arg >> 8, arg, crc};
    for (int i = 0; i < 6; i++) xfer(f[i]);
    uint8_t r = 0xFF;
    for (int i = 0; i < 10 && (r & 0x80); i++) r = xfer(0xFF);
    return r;                                       /* R1: 0x00 ready, 0x01 idle, 0xFF no answer */
}

static void test(void) {
    printf("CD pin (GP13) = %d\n", gpio_get(CD));
    spi_set_baudrate(SPI, 400 * 1000);              /* slow while waking the card */
    gpio_put(CS, 1);
    for (int i = 0; i < 10; i++) xfer(0xFF);        /* 80 clocks with CS high */
    gpio_put(CS, 0);

    uint8_t r = command(0, 0, 0x95);                /* CMD0: go idle */
    printf("CMD0  -> 0x%02X %s\n", r, r == 0x01 ? "(idle, good)" :
           r == 0xFF ? "(NO ANSWER: card inserted? MISO/MOSI swapped? VCC to 5 V?)" : "");
    if (r != 0x01) { gpio_put(CS, 1); xfer(0xFF); return; }

    r = command(8, 0x1AA, 0x87);                    /* CMD8: voltage check */
    uint8_t r7[4]; for (int i = 0; i < 4; i++) r7[i] = xfer(0xFF);
    bool sdhc = r == 0x01 && r7[3] == 0xAA;
    printf("CMD8  -> 0x%02X %s\n", r, sdhc ? "(SDHC/SDXC card)" : "(older SD card)");

    absolute_time_t until = make_timeout_time_ms(1000);
    do { command(55, 0, 0x65); r = command(41, sdhc ? 0x40000000 : 0, 0x77); }   /* ACMD41: start */
    while (r != 0x00 && absolute_time_diff_us(get_absolute_time(), until) > 0);
    printf("ACMD41-> 0x%02X %s\n", r, r == 0x00 ? "(card ready)" : "(card did not start)");
    if (r != 0x00) { gpio_put(CS, 1); xfer(0xFF); return; }

    spi_set_baudrate(SPI, 12 * 1000 * 1000);
    r = command(17, 0, 0xFF);                       /* CMD17: read block 0 */
    uint8_t tok = 0xFF;
    for (int i = 0; i < 100000 && tok == 0xFF; i++) tok = xfer(0xFF);
    uint8_t blk[512];
    if (r == 0x00 && tok == 0xFE) {
        for (int i = 0; i < 512; i++) blk[i] = xfer(0xFF);
        xfer(0xFF); xfer(0xFF);                     /* CRC */
        printf("block 0 read, signature %02X %02X -> %s\n", blk[510], blk[511],
               blk[510] == 0x55 && blk[511] == 0xAA ? "CARD OK" : "read works, but card not formatted");
    } else {
        printf("block read failed (r=0x%02X token=0x%02X)\n", r, tok);
    }
    gpio_put(CS, 1);
    xfer(0xFF);
}

int main(void) {
    stdio_init_all();
    gpio_init(OCS); gpio_set_dir(OCS, GPIO_OUT); gpio_put(OCS, 1);   /* screen deselected */
    gpio_init(CS);  gpio_set_dir(CS, GPIO_OUT);  gpio_put(CS, 1);
    gpio_init(CD);  gpio_set_dir(CD, GPIO_IN);   gpio_pull_up(CD);
    spi_init(SPI, 400 * 1000);
    gpio_set_function(SCK, GPIO_FUNC_SPI);
    gpio_set_function(MOSI, GPIO_FUNC_SPI);
    gpio_set_function(MISO, GPIO_FUNC_SPI);
    gpio_pull_up(MISO);
    sleep_ms(2000);
    for (int n = 1; ; n++) {
        printf("\n--- step 7 (SPI1: SCK GP10, MOSI GP11, MISO GP12, SDCS GP6), try %d ---\n", n);
        test();
        sleep_ms(3000);
    }
}
