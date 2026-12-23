/*
 * STATE_INIT - make the hardware safe and check it before accepting commands.
 * Follows docs/diagrams/tikz/state_init.tex, plus the screen and SD card:
 *  1 SAFE STATE        lamp_off(), settle 5 ms; ctx_reset()
 *  2 STORAGE MOUNT     log_mount() fails -> WARN_LOG_CORRUPT (non-fatal)
 *                      sd_mount(): card start, FAT32 mount, write + read-back
 *                      test, LOG.CSV opened. Fails -> ERR_SD_* (non-fatal: shown
 *                      on the screen, measurements continue, rows kept in flash)
 *  3 SENSOR BRING-UP   ACK at 0x39?  -> ERR_SENSOR_NOT_FOUND
 *                      as7343_reset(); ID 0x81? -> ERR_DEVICE_ID
 *                      as7343_configure(), as7343_set_timing() NACK -> ERR_SENSOR_CONFIG
 *  4 POWER-ON SELF-TEST: STRAY LIGHT
 *                      gain GAIN_TEST (256x), dark read; saturated or
 *                      c_max > 5 % FS -> WARN_STRAY_LIGHT (non-fatal);
 *                      gain GAIN_DEFAULT (4x). I2C NACK / AVALID timeout -> ERR_I2C_COMMS
 *  4b LAMP TEST       gain GAIN_DEFAULT: dark read, lamp on, lit read, lamp off.
 *                      lit max <= 2 x dark max + BLANK_MIN_NET -> ERR_NO_LAMP
 *                      (shown on the screen, then idle; blanks are refused while it stays dark)
 *  5 CHECK SCREEN      every result on the OLED for BOOT_CHECK_SHOW_MS
 *                      (the colour bars before it are the screen's own test)
 *  sensor error -> STATE_ERROR (retried through init, shown on the screen)
 *  SD error     -> STATE_ERROR (shown on the screen, then idle)
 *  all OK       -> event = EVT_READY -> STATE_UPDATE_USER (READY), then STATE_IDLE
 */
#include "states.h"
#include "config.h"
#include "drivers/lamp.h"
#include "io/user_io.h"
#include "storage/logbook.h"
#include "storage/sd_log.h"
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include <stdio.h>
#include <string.h>

static bool sensor_acks(void) {
    uint8_t d;
    return i2c_read_timeout_us(I2C_PORT, AS7343_ADDR, &d, 1, false, 2000) >= 0;
}

/* zero measurement + result buffers, invalidate blank, clear warnings;
 * keep the retry counter, the fault flag and the log position */
static void ctx_reset(ctx_t *c) {
    memset(&c->meas, 0, sizeof c->meas);
    memset(&c->result, 0, sizeof c->result);
    memset(&c->blank, 0, sizeof c->blank);
    memset(&c->cal, 0, sizeof c->cal);
    c->have_result = false;
    c->warnings = 0;
    c->event = EVT_NONE;
    c->status_requested = c->log_requested = false;
}

static error_code_t sensor_bring_up(ctx_t *c, uint16_t *dark_max) {
    *dark_max = 0;
    if (!sensor_acks()) return ERR_SENSOR_NOT_FOUND;
    as7343_reset(&c->sensor, I2C_PORT, AS_INT_PIN);
    if (!as7343_check_id(&c->sensor)) return ERR_DEVICE_ID;
    if (!as7343_configure(&c->sensor)) return ERR_SENSOR_CONFIG;
    if (!as7343_set_timing(&c->sensor, SENSOR_ATIME, SENSOR_ASTEP)) return ERR_SENSOR_CONFIG;

    /* power-on self-test: stray light (lamp off, highest gain) */
    uint16_t raw[N_RAW];
    bool sat = false;
    if (!as7343_set_gain(&c->sensor, GAIN_TEST)) return ERR_I2C_COMMS;
    if (!as7343_read(&c->sensor, raw, &sat)) return ERR_I2C_COMMS;
    for (int i = 0; i < N_RAW; i++) if (raw[i] > *dark_max) *dark_max = raw[i];
    if (sat || *dark_max > DARK_LEAK_FRACTION * (float)as7343_full_scale(&c->sensor)) {
        c->warnings |= WARN_STRAY_LIGHT;   /* non-fatal: the dark reading before every measurement removes it */
        printf("# init: stray light (dark max %u at 256x) - fine until the lid is closed\n", *dark_max);
    }
    if (!as7343_set_gain(&c->sensor, GAIN_DEFAULT)) return ERR_I2C_COMMS;
    return ERR_NONE;
}

static uint16_t max_of(const uint16_t raw[N_RAW]) {
    uint16_t m = 0;
    for (int i = 0; i < N_RAW; i++) if (raw[i] > m) m = raw[i];
    return m;
}

/* lamp test: does the sensor see more light with the lamp on? (sensor already at GAIN_DEFAULT) */
static error_code_t lamp_test(ctx_t *c, uint16_t *dark_max, uint16_t *lit_max, bool *lamp_ok) {
    uint16_t raw[N_RAW];
    bool sat = false;
    lamp_off();
    if (!as7343_read(&c->sensor, raw, NULL)) return ERR_I2C_COMMS;
    *dark_max = max_of(raw);
    lamp_on();                                   /* settles LAMP_SETTLE_MS */
    bool ok = as7343_read(&c->sensor, raw, &sat);
    lamp_off();
    if (!ok) return ERR_I2C_COMMS;
    *lit_max = max_of(raw);
    *lamp_ok = sat || (float)*lit_max > 2.0f * *dark_max + BLANK_MIN_NET;
    return ERR_NONE;
}


static error_code_t sd_error(sd_status_t s) {
    switch (s) {
    case SD_OK:          return ERR_NONE;
    case SD_NO_CARD:     return ERR_SD_NO_CARD;
    case SD_NO_ANSWER:   return ERR_SD_NO_ANSWER;
    case SD_NOT_STARTED: return ERR_SD_NOT_STARTED;
    case SD_NOT_FAT:     return ERR_SD_NOT_FAT;
    default:             return ERR_SD_WRITE;
    }
}

/* the same check as a readable report in the Serial Monitor */
static void report(const ctx_t *c, error_code_t sensor, bool log_ok, sd_status_t sd, uint16_t dark_max,
                   bool lamp_ok, uint16_t lamp_dark, uint16_t lamp_lit, bool all) {
    bool btn_b = !BTN_DOWN(BTN_BLANK_PIN), btn_s = !BTN_DOWN(BTN_SAMPLE_PIN);   /* true = released */
    printf("#\n# ========== START-UP HARDWARE CHECK ==========\n");
    printf("# Screen    : drawn - check you saw the red/green/blue bars and this list on it\n");
    if (sensor == ERR_NONE) printf("# Sensor    : OK (AS7343 on GP20/GP21)\n");
    else printf("# Sensor    : FAIL %s - %s\n", msg_code(sensor), msg_text(sensor));
    if (sensor != ERR_NONE)                  printf("# Light     : not tested (no sensor)\n");
    else if (c->warnings & WARN_STRAY_LIGHT) printf("# Light     : LEAK - lamp off, brightest channel %u at 256x: close the lid\n", dark_max);
    else                                     printf("# Light     : dark OK (lamp off, brightest channel %u at 256x)\n", dark_max);
    if (sensor != ERR_NONE) printf("# Lamp      : not tested (no sensor)\n");
    else printf("# Lamp      : %s (brightest channel %u lamp off, %u lamp on)%s\n", lamp_ok ? "OK" : "FAIL",
                lamp_dark, lamp_lit, lamp_ok ? "" : " - no light from the lamp: check LED, 2N3904, GP0");
    if (sd == SD_OK) printf("# SD card   : OK - write test passed, logging to " SD_LOG_FILE "\n");
    else {
        error_code_t e = sd_error(sd);
        printf("# SD card   : FAIL (%s) - %s\n", sd_status_text(sd), msg_text(e));
    }
    printf("# Flash log : %s, %lu rows\n", log_ok ? "OK" : "DAMAGED (ERASE_LOG clears it)", (unsigned long)c->log_count);
    printf("# Buttons   : Blank %s, Sample %s\n", btn_b ? "OK" : "PRESSED/SHORTED", btn_s ? "OK" : "PRESSED/SHORTED");
    if (c->retries) printf("# Retry     : %d of %d\n", c->retries, HW_RETRY_MAX);
    printf("# Result    : %s\n", all ? "PASS" : "PROBLEM - see the FAIL lines above");
    printf("# (type HWTEST for the INT line and buttons too)\n");
    printf("# =============================================\n#\n");
}

static void show_checks(const ctx_t *c, error_code_t sensor, bool log_ok, sd_status_t sd, uint16_t dark_max,
                        bool lamp_ok, uint16_t lamp_dark, uint16_t lamp_lit) {
    screen_t s;
    screen_clear(&s);
    bool all = sensor == ERR_NONE && lamp_ok && log_ok && sd == SD_OK;
    screen_line(&s, 0, all ? COL_OK : COL_WARN, "Start-up check");
    screen_line(&s, 1, COL_OK, "Screen   OK");     /* you are reading it */
    if (sensor == ERR_NONE) screen_line(&s, 2, COL_OK, "Sensor   OK");
    else                    screen_line(&s, 2, COL_ERROR, "Sensor   FAIL");
    if (sensor != ERR_NONE)                     screen_line(&s, 3, COL_TEXT, "Light    -");
    else if (c->warnings & WARN_STRAY_LIGHT)    screen_line(&s, 3, COL_WARN, "Light    leak");
    else                                        screen_line(&s, 3, COL_OK, "Light    dark OK");
    screen_line(&s, 4, sd == SD_OK ? COL_OK : COL_ERROR, "SD card  %s", sd_status_text(sd));
    screen_line(&s, 5, log_ok ? COL_OK : COL_WARN, "Flash    %s", log_ok ? "OK" : "damaged");
    if (sensor != ERR_NONE) screen_line(&s, 6, COL_TEXT, "Lamp     -");
    else screen_line(&s, 6, lamp_ok ? COL_OK : COL_ERROR, "Lamp     %s", lamp_ok ? "OK" : "NO LIGHT");
    if (c->retries) screen_line(&s, 7, COL_WARN, "Retry %d of %d", c->retries, HW_RETRY_MAX);
    io_screen(&s);
    report(c, sensor, log_ok, sd, dark_max, lamp_ok, lamp_dark, lamp_lit, all);
    sleep_ms(BOOT_CHECK_SHOW_MS);
}

state_t state_init(ctx_t *c) {
    /* 1 safe state */
    lamp_off();
    sleep_ms(5);
    ctx_reset(c);

    /* 2 storage mount (first, so its result is on the check screen even if the sensor fails) */
    bool log_ok = log_mount(&c->log_count, &c->last_id);
    if (!log_ok) c->warnings |= WARN_LOG_CORRUPT;
    printf("# init: mounting SD card\n");
    sd_status_t sd = sd_mount();
    if (sd != SD_OK) c->warnings |= WARN_SD_UNAVAILABLE;

    /* 3 + 4 sensor bring-up and stray-light self-test */
    printf("# init: looking for sensor\n");
    uint16_t dark_max;
    error_code_t err = sensor_bring_up(c, &dark_max);

    /* 4b lamp test */
    bool lamp_ok = true;
    uint16_t lamp_dark = 0, lamp_lit = 0;
    if (err == ERR_NONE) {
        printf("# init: lamp test\n");
        err = lamp_test(c, &lamp_dark, &lamp_lit, &lamp_ok);
    }

    /* 5 results on the screen */
    show_checks(c, err, log_ok, sd, dark_max, lamp_ok, lamp_dark, lamp_lit);

    if (err != ERR_NONE) return fail(c, err);      /* hardware: retried through init */
    if (!lamp_ok) return fail(c, ERR_NO_LAMP);     /* shown as an error, then idle */
    if (sd != SD_OK) return fail(c, sd_error(sd)); /* shown as an error, then idle: still measures */
    printf("# init: sensor OK\n");
    c->event = EVT_READY;
    return STATE_UPDATE_USER;
}
