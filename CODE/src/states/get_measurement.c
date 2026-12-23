/*
 * STATE_GET_MEASUREMENT - follows docs/diagrams/tikz/state_get_measurement.tex.
 * The only state (with STATE_CALIBRATE) that switches the lamp and reads spectra.
 *
 *  LAMP OFF      lamp_off()
 *  DARK READ     as7343_read(), average N_AVG -> meas.dark[18]
 *  DARK ENOUGH?  max dark < 5 % FS. If not: dark retries < 3 ?
 *                  Y: io_notify(MSG_STRAY_LIGHT) "Close the lid", wait 2 s, read again
 *                  N: ERR_STRAY_LIGHT -> STATE_ERROR
 *  LAMP ON       lamp_on(), settle 200 ms
 *  LIT READ      as7343_read(), average N_AVG -> meas.raw[18]
 *  LAMP OFF      lamp_off()
 *  AUTO-GAIN     BLANK only (no locked gain): saturated -> gain down (then, at 0.5x, lamp
 *                dimmed by PWM), too dim -> lamp brighter (then gain up),
 *                then dark + lit again (the SAMPLE uses the blank's gain)
 *  IN RANGE?     dark <= raw < 98 % FS, else ERR_UNEXPECTED_VALUE -> STATE_ERROR
 *                (the slot, counts and reason are printed in the Serial Monitor)
 *  SUBTRACT DARK meas.net[i] = raw[i] - dark[i]
 *  MEAS_SAMPLE   -> STATE_ANALYSE_DATA (blank already checked in IDLE)
 *  MEAS_BLANK    brightest channel < BLANK_MIN_NET -> ERR_BLANK_WEAK (lamp off / blocked;
 *                the old blank is dropped too), channels < WEAK_CH_NET -> weak_mask,
 *                blank.net = meas.net, blank.valid = true,
 *                blank row -> LOG.CSV on the SD card (not the flash log),
 *                io_notify(MSG_BLANK_STORED) -> STATE_IDLE
 *  any sensor read or write fails: ERR_I2C_COMMS (lamp forced off)
 *
 * Gain: the gain found and locked by the last CALIBRATE run, else the last
 * blank's gain, else GAIN_DEFAULT. A sample always uses the gain
 * of its blank (and the lamp level stays as the blank set it), so sample and
 * blank are compared at the same gain and brightness.
 */
#include "states.h"
#include "config.h"
#include "analysis/spectra.h"
#include "drivers/lamp.h"
#include "storage/sd_log.h"
#include "pico/stdlib.h"
#include <stdio.h>
#include <string.h>

void notify_now(ctx_t *c, event_t ev);      /* update_user.c */
void fill_row(const ctx_t *c, log_row_t *row, row_type_t type);   /* save_data.c */

static bool read_avg(ctx_t *c, float out[N_RAW]) {
    uint16_t raw[N_RAW];
    float acc[N_RAW] = {0};
    for (int n = 0; n < N_AVG; n++) {
        if (!as7343_read(&c->sensor, raw, NULL)) return false;
        for (int i = 0; i < N_RAW; i++) acc[i] += raw[i];
    }
    for (int i = 0; i < N_RAW; i++) out[i] = acc[i] / N_AVG;
    return true;
}

static uint8_t measurement_gain(const ctx_t *c) {
    if (c->meas.type == MEAS_SAMPLE) return c->blank.gain;
    if (c->cal.gain_locked) return c->cal.gain;
    if (c->blank.gain) return c->blank.gain;     /* last blank's gain: usually right straight away */
    return GAIN_DEFAULT;
}

static float gain_x(uint8_t code) { return code == 0 ? 0.5f : (float)(1u << (code - 1)); }

/* lamp off, dark read (dark enough? up to DARK_RETRIES_MAX retries), lamp on, lit read, lamp off */
static error_code_t dark_then_lit(ctx_t *c, float fs) {
    lamp_off();
    for (int retries = 0; ; retries++) {
        if (!read_avg(c, c->meas.dark)) { lamp_off(); return ERR_I2C_COMMS; }
        float mx = 0;
        for (int i = 0; i < N_RAW; i++) if (c->meas.dark[i] > mx) mx = c->meas.dark[i];
        if (mx < DARK_LEAK_FRACTION * fs) break;
        if (retries >= DARK_RETRIES_MAX) return ERR_STRAY_LIGHT;
        notify_now(c, MSG_STRAY_LIGHT);          /* "Close the lid" */
        sleep_ms(STRAY_LIGHT_WAIT_MS);
    }
    lamp_on();                                   /* settles LAMP_SETTLE_MS */
    bool ok = read_avg(c, c->meas.raw);
    lamp_off();
    return ok ? ERR_NONE : ERR_I2C_COMMS;
}

state_t state_get_measurement(ctx_t *c) {
    /* Blank without a locked gain: AUTO-GAIN. Saturated -> gain down; brightest
     * channel below BLANK_TARGET_LOW of full scale -> gain up (never back up after
     * a step down). The sample then uses the blank's gain. */
    bool auto_gain = c->meas.type == MEAS_BLANK && !c->cal.gain_locked;
    uint8_t gain = measurement_gain(c);
    bool went_down = false;
    float fs = 0;
    for (int it = 0; ; it++) {
        if (!as7343_set_gain(&c->sensor, gain)) { lamp_off(); return fail(c, ERR_I2C_COMMS); }
        fs = (float)as7343_full_scale(&c->sensor);
        error_code_t e = dark_then_lit(c, fs);
        if (e != ERR_NONE) { lamp_off(); return fail(c, e); }
        if (!auto_gain || it >= GAIN_LOOP_MAX) break;
        float raw_max = 0, net_max = 0;
        for (int i = 0; i < N_RAW; i++) {
            if (c->meas.raw[i] > raw_max) raw_max = c->meas.raw[i];
            float n = c->meas.raw[i] - c->meas.dark[i];
            if (n > net_max) net_max = n;
        }
        if (raw_max >= SAT_FRACTION * fs) {
            if (gain > 0) {                      /* less gain first: more light = less noise */
                printf("# blank auto-gain: saturated at %gx, lamp %g%%: gain down\n", gain_x(gain), lamp_pct());
                gain--;
            } else if (lamp_get_level() < LAMP_LEVEL_MAX) {
                lamp_set_level(lamp_get_level() + 1);
                printf("# blank auto-gain: saturated at the lowest gain (0.5x): lamp dimmed to %g%%\n", lamp_pct());
            } else break;                        /* cannot go lower: reported as UNEXPECTED_VALUE below */
            went_down = true;
            continue;
        }
        if (!went_down && net_max < BLANK_TARGET_LOW * fs) {
            if (lamp_get_level() > 0) {          /* brighter lamp first, then more gain */
                lamp_set_level(lamp_get_level() - 1);
                printf("# blank auto-gain: brightest %.0f%% of full scale: lamp up to %g%%\n", 100 * net_max / fs, lamp_pct());
                continue;
            }
            if (gain < 12) {
                printf("# blank auto-gain: brightest %.0f%% of full scale at %gx: gain up\n", 100 * net_max / fs, gain_x(gain));
                gain++;
                continue;
            }
        }
        printf("# blank auto-gain: using %gx, lamp %g%% (brightest %.0f%% of full scale)\n", gain_x(gain), lamp_pct(), 100 * raw_max / fs);
        break;
    }

    /* values in range? dark <= raw < 98 % FS (RANGE_NOISE_COUNTS allows for read noise
     * in channels that get almost no light). The reason is printed for the Serial Monitor. */
    for (int i = 0; i < N_RAW; i++) {
        bool sat = c->meas.raw[i] >= SAT_FRACTION * fs;
        if (c->meas.raw[i] < c->meas.dark[i] - RANGE_NOISE_COUNTS || sat) {
            printf("# UNEXPECTED_VALUE: read-out slot %d: lit %.0f, dark %.0f, full scale %.0f at %gx -> %s\n",
                   i, c->meas.raw[i], c->meas.dark[i], fs, gain_x(c->sensor.gain_code),
                   sat ? "SATURATED (too much light: gain too high)" : "lit below dark (lamp off, or light leak changed)");
            return fail(c, ERR_UNEXPECTED_VALUE);
        }
    }

    /* subtract dark */
    for (int i = 0; i < N_RAW; i++) c->meas.net[i] = c->meas.raw[i] - c->meas.dark[i];
    c->meas.gain = c->sensor.gain_code;
    c->meas.atime = c->sensor.atime;
    c->meas.astep = c->sensor.astep;

    if (c->meas.type == MEAS_SAMPLE) return STATE_ANALYSE_DATA;

    /* store blank (13 absorbance channels), tell the user, back to idle */
    float bn[N_A], bmax = 0;
    spectra_select(c->meas.net, bn);
    for (int k = 0; k < N_A; k++) if (bn[k] > bmax) bmax = bn[k];
    if (bmax < BLANK_MIN_NET) {                  /* no light through the cuvette: lamp off or blocked */
        c->blank.valid = false;
        return fail(c, ERR_BLANK_WEAK);
    }
    c->blank.weak_mask = 0;
    for (int k = 0; k < N_A; k++) {
        c->blank.r_net[k] = bn[k];
        if (bn[k] < WEAK_CH_NET) c->blank.weak_mask |= 1u << k;
    }
    c->blank.gain = c->meas.gain;
    c->blank.time_ms = to_ms_since_boot(get_absolute_time());
    c->blank.valid = true;
    log_row_t row;                               /* the blank reading on the SD card too */
    fill_row(c, &row, ROW_BLANK);
    row.id = c->last_id;                         /* blanks are not in the flash log: id of the last row before */
    if (!sd_log_append(&row)) c->warnings |= WARN_SD_UNAVAILABLE;
    notify_now(c, MSG_BLANK_STORED);
    c->warnings &= ~WARN_SD_UNAVAILABLE;         /* shown with the blank; the next result re-checks */
    return STATE_IDLE;
}
