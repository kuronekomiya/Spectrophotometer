#include "sd_spi.h"
#include "spi_bus.h"
#include "config.h"
#include "pico/stdlib.h"

static bool ready, block_addr;

static void select(void)   { spi_bus_select(SD_CS_PIN, ready ? SD_SPI_HZ : SD_SPI_HZ_INIT); }
static void deselect(void) { spi_bus_deselect(); }

static bool wait_ready(uint32_t ms) {          /* card holds MISO low while busy */
    uint64_t until = time_us_64() + ms * 1000ull;
    do { if (spi_bus_xfer(0xFF) == 0xFF) return true; } while (time_us_64() < until);
    return false;
}

/* send a command (CS already low); returns R1, 0xFF = no answer */
static uint8_t command(uint8_t cmd, uint32_t arg) {
    if (cmd & 0x80) {                          /* ACMDn = CMD55 then CMDn */
        cmd &= 0x7F;
        uint8_t r = command(55, 0);
        if (r > 1) return r;
    }
    if (!ready) {                              /* start-up: CS high, gap, CS low around every command */
        deselect(); select(); spi_bus_xfer(0xFF);
    }
    if (cmd != 0 && !wait_ready(500)) return 0xFF;
    uint8_t crc = cmd == 0 ? 0x95 : cmd == 8 ? 0x87 : 0x01;   /* CRC only checked for CMD0/CMD8 */
    uint8_t f[6] = {(uint8_t)(0x40 | cmd), (uint8_t)(arg >> 24), (uint8_t)(arg >> 16),
                    (uint8_t)(arg >> 8), (uint8_t)arg, crc};
    spi_bus_write(f, sizeof f);
    uint8_t r = 0xFF;
    for (int i = 0; i < 10 && (r & 0x80); i++) r = spi_bus_xfer(0xFF);
    return r;
}
#define ACMD41 (0x80 | 41)

sdc_status_t sd_spi_init(void) {
    ready = false;
    spi_bus_init();
    spi_bus_deselect();                        /* both chip selects high */
    spi_bus_set_hz(SD_SPI_HZ_INIT);
    for (int i = 0; i < 10; i++) spi_bus_xfer(0xFF);   /* 80 clocks with CS high: wake-up */
    select();

    uint8_t r = 0xFF;
    for (int i = 0; i < 10 && r != 0x01; i++) r = command(0, 0);   /* go idle */
    if (r != 0x01) { deselect(); return SDC_NO_ANSWER; }

    bool v2 = false;
    r = command(8, 0x1AA);                     /* interface condition: 2.7-3.6 V, check pattern AA */
    if (r == 0x01) {
        uint8_t r7[4];
        spi_bus_read(r7, 4);
        if (r7[2] != 0x01 || r7[3] != 0xAA) { deselect(); return SDC_UNSUPPORTED; }
        v2 = true;
    }
    uint64_t until = time_us_64() + 2000000;   /* ACMD41 until the card leaves idle (spec 1 s, some cards slower) */
    do {
        r = command(ACMD41, v2 ? 0x40000000 : 0);
        if (r == 0x01) sleep_ms(5);
    } while (r == 0x01 && time_us_64() < until);
    if (r != 0x00) { deselect(); return SDC_NOT_STARTED; }

    block_addr = false;
    if (v2) {
        uint8_t ocr[4];
        if (command(58, 0) != 0x00) { deselect(); return SDC_UNSUPPORTED; }
        spi_bus_read(ocr, 4);
        block_addr = (ocr[0] & 0x40) != 0;     /* CCS: SDHC / SDXC address by block */
    }
    if (!block_addr && command(16, 512) != 0x00) { deselect(); return SDC_UNSUPPORTED; }
    deselect();
    ready = true;                              /* from now on: full speed */
    return SDC_OK;
}

bool sd_spi_ready(void) { return ready; }

static bool fail(void) { deselect(); ready = false; return false; }

bool sd_spi_read(uint8_t *buf, uint32_t sector, uint32_t count) {
    if (!ready) return false;
    select();
    for (uint32_t k = 0; k < count; k++, buf += 512) {
        uint32_t a = block_addr ? sector + k : (sector + k) * 512;
        if (command(17, a) != 0x00) return fail();
        uint8_t tok = 0xFF;
        uint64_t until = time_us_64() + 200000;
        while ((tok = spi_bus_xfer(0xFF)) == 0xFF && time_us_64() < until) {}
        if (tok != 0xFE) return fail();
        spi_bus_read(buf, 512);
        uint8_t crc[2];
        spi_bus_read(crc, 2);
    }
    deselect();
    return true;
}

bool sd_spi_write(const uint8_t *buf, uint32_t sector, uint32_t count) {
    if (!ready) return false;
    select();
    for (uint32_t k = 0; k < count; k++, buf += 512) {
        uint32_t a = block_addr ? sector + k : (sector + k) * 512;
        if (command(24, a) != 0x00) return fail();
        const uint8_t head[2] = {0xFF, 0xFE}, crc[2] = {0xFF, 0xFF};
        spi_bus_write(head, 2);                /* gap, start token */
        spi_bus_write(buf, 512);
        spi_bus_write(crc, 2);
        uint8_t resp = spi_bus_xfer(0xFF);
        if ((resp & 0x1F) != 0x05) return fail();   /* data rejected */
        if (!wait_ready(500)) return fail();        /* programming */
    }
    deselect();
    return true;
}

bool sd_spi_sync(void) {
    if (!ready) return false;
    select();
    bool ok = wait_ready(500);
    deselect();
    return ok;
}
