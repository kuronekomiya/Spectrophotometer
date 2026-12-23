/*
 * hw_test - HWTEST command: check every connection of the prototype in one go.
 * Prints one JSON line {"event":"HWTEST", ...} and shows a summary on the screen.
 * The lamp is off afterwards; the blank and the log are not touched.
 *
 *  Wiring (config.h)                       field        what a failure means
 *  AS7343  SDA GP20 (pin 26)               sensor_ack   no reply at 0x39: SDA/SCL swapped,
 *          SCL GP21 (pin 27)                            VIN or GND loose
 *                                          chip_id_ok   something else at 0x39
 *          INT GP18 (pin 24)               int_idle     must be 1 at rest (0 = stuck low)
 *                                          int_fired    false = INT wire not connected
 *          GPIO GP19 (pin 25)              (not used)
 *  Lamp    GP0 (pin 1) -> 2N3904 base    lamp_seen    lit not brighter than dark: gate,
 *                                                       MOSFET, LED or resistor wiring
 *                                          lamp_blinks  watch the LED flash 3 times
 *  Screen  SPI1: SCK GP10, MOSI GP11,      (none)       cannot be read back: you check the
 *          OCS GP7, D/C GP9, RST GP8                    red / green / blue bars yourself
 *  SD card SPI1 + MISO GP12, SDCS GP6      sd           "OK", "no card", "no answer",
 *                                                       "won't start", "not FAT32", "write fail"
 *          CD GP13 (pin 17)                sd_cd        raw level; SD_CD_CARD_IN_LEVEL in
 *                                                       config.h says which level = card in
 *  Buttons Blank GP2 (pin 4)               btn_blank    1 = released, 0 = pressed or shorted to 3V3
 *          Sample GP3 (pin 5)              btn_sample
 */
#include <stdio.h>
#include "states.h"
#include "config.h"
#include "drivers/lamp.h"
#include "drivers/spi_bus.h"
#include "io/user_io.h"
#include "storage/sd_log.h"
#include "pico/stdlib.h"
#include "hardware/i2c.h"

static uint16_t max_raw(const uint16_t r[N_RAW]) {
    uint16_t m = 0;
    for (int i = 0; i < N_RAW; i++) if (r[i] > m) m = r[i];
    return m;
}

static const char *tf(bool b) { return b ? "true" : "false"; }
static const char *ok(bool b) { return b ? "OK" : "FAIL"; }

void hw_test_run(ctx_t *c) {
    /* screen first: colour bars, then the progress */
    io_screen_test();
    sleep_ms(1500);
    screen_t sc;
    screen_clear(&sc);
    screen_line(&sc, 0, COL_TITLE, "HWTEST running");
    screen_wrap(&sc, 2, 5, COL_TEXT, "Watch the lamp: it flashes 3 times.");
    io_screen(&sc);

    int sd_cd = spi_bus_cd_level();
    sd_status_t sd = sd_mount();             /* full check: start, mount, write + read back */

    uint8_t d;
    bool ack = i2c_read_timeout_us(I2C_PORT, AS7343_ADDR, &d, 1, false, 2000) >= 0;
    bool int_idle = gpio_get(AS_INT_PIN);
    bool btn_b = !BTN_DOWN(BTN_BLANK_PIN), btn_s = !BTN_DOWN(BTN_SAMPLE_PIN);   /* true = released */

    for (int i = 0; i < 3; i++) { lamp_on(); sleep_ms(300); lamp_off(); sleep_ms(300); }

    bool init_ok = false, dark_ok = false, lit_ok = false, int_fired = false, sat = false;
    uint16_t raw[N_RAW], dark_max = 0, lit_max = 0;
    if (ack && as7343_init(&c->sensor, I2C_PORT, AS_INT_PIN)
            && as7343_set_timing(&c->sensor, SENSOR_ATIME, SENSOR_ASTEP)
            && as7343_set_gain(&c->sensor, GAIN_DEFAULT)) {
        init_ok = true;
        lamp_off();
        dark_ok = as7343_read(&c->sensor, raw, NULL);
        if (dark_ok) dark_max = max_raw(raw);
        int_fired = c->sensor.int_fired;
        lamp_on();
        lit_ok = as7343_read(&c->sensor, raw, &sat);
        lamp_off();
        if (lit_ok) lit_max = max_raw(raw);
        int_fired |= c->sensor.int_fired;
        if (c->blank.valid) as7343_set_gain(&c->sensor, c->blank.gain);   /* keep the blank valid */
    }
    lamp_off();

    bool lamp_seen = dark_ok && lit_ok && (float)lit_max > 2.0f * dark_max + BLANK_MIN_NET;
    bool pass = ack && init_ok && int_idle && int_fired && lamp_seen && !sat && sd == SD_OK && btn_b && btn_s;

    printf("{\"event\":\"HWTEST\",\"pass\":%s,\"sensor_ack\":%s,\"chip_id_ok\":%s,"
           "\"int_idle\":%d,\"int_fired\":%s,\"lamp_blinks\":3,\"gain\":%u,\"full_scale\":%lu,"
           "\"dark_max\":%u,\"lit_max\":%u,\"saturated\":%s,\"lamp_seen\":%s,"
           "\"sd\":\"%s\",\"sd_cd\":%d,\"sd_cd_card_in\":%s,\"btn_blank\":%d,\"btn_sample\":%d,"
           "\"pins\":{\"sensor_sda\":%d,\"sensor_scl\":%d,\"int\":%d,\"gpio\":%d,"
           "\"spi_sck\":%d,\"spi_mosi\":%d,\"spi_miso\":%d,\"sd_cs\":%d,\"oled_cs\":%d,\"oled_rst\":%d,"
           "\"oled_dc\":%d,\"sd_cd\":%d,\"lamp\":%d,\"btn_blank\":%d,\"btn_sample\":%d}}\n",
           tf(pass), tf(ack), tf(init_ok), int_idle ? 1 : 0, tf(int_fired), c->sensor.gain_code,
           (unsigned long)as7343_full_scale(&c->sensor), dark_max, lit_max, tf(sat), tf(lamp_seen),
           sd_status_text(sd), sd_cd, tf(sd_cd == SD_CD_CARD_IN_LEVEL), btn_b ? 1 : 0, btn_s ? 1 : 0,
           I2C_SDA_PIN, I2C_SCL_PIN, AS_INT_PIN, AS_GPIO_PIN,
           DISP_SCK_PIN, DISP_MOSI_PIN, DISP_MISO_PIN, SD_CS_PIN, OLED_CS_PIN, OLED_RST_PIN,
           OLED_DC_PIN, SD_CD_PIN, LAMP_PIN, BTN_BLANK_PIN, BTN_SAMPLE_PIN);

    printf("#\n# ========== HWTEST ==========\n");
    printf("# Screen    : drawn - check you saw the colour bars and the result list\n");
    printf("# Sensor    : %s%s\n", ok(ack && init_ok), !ack ? " - no reply at 0x39: check SDA GP20, SCL GP21, VIN, GND" :
                                                    !init_ok ? " - replies but did not start (wrong chip or settings)" : "");
    printf("# INT line  : %s%s\n", ok(int_idle && int_fired), !int_idle ? " - stuck low on GP18" :
                                                         !int_fired ? " - never fired: check the INT wire to GP18" : "");
    printf("# Lamp      : %s (dark %u, lit %u counts)%s\n", ok(lamp_seen && !sat), dark_max, lit_max,
           sat ? " - SATURATED" : !lamp_seen ? " - no extra light: check GP0, transistor, LED" : "");
    printf("# Buttons   : Blank %s, Sample %s\n", btn_b ? "OK" : "PRESSED/SHORTED", btn_s ? "OK" : "PRESSED/SHORTED");
    printf("# SD card   : %s\n", sd_status_text(sd));
    printf("# CD pin    : level %d (config says %s)\n", sd_cd, sd_cd == SD_CD_CARD_IN_LEVEL ? "card in" : "no card");
    printf("# Result    : %s\n# ============================\n#\n", pass ? "PASS" : "FAIL");

    screen_clear(&sc);
    screen_line(&sc, 0, pass ? COL_OK : COL_ERROR, "HWTEST: %s", pass ? "PASS" : "FAIL");
    screen_line(&sc, 1, ack && init_ok ? COL_OK : COL_ERROR, "Sensor   %s", ok(ack && init_ok));
    screen_line(&sc, 2, int_idle && int_fired ? COL_OK : COL_ERROR, "INT line %s", ok(int_idle && int_fired));
    screen_line(&sc, 3, lamp_seen && !sat ? COL_OK : COL_ERROR, "Lamp     %s", ok(lamp_seen && !sat));
    screen_line(&sc, 4, COL_TEXT, "D%u L%u", dark_max, lit_max);
    screen_line(&sc, 5, btn_b && btn_s ? COL_OK : COL_ERROR, "Buttons  %s", ok(btn_b && btn_s));
    screen_line(&sc, 6, sd == SD_OK ? COL_OK : COL_ERROR, "SD %s", sd_status_text(sd));
    screen_line(&sc, 7, COL_TEXT, "CD pin %d (%s)", sd_cd, sd_cd == SD_CD_CARD_IN_LEVEL ? "in" : "out");
    io_screen(&sc);
}
