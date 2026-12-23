/*
 * calibrate - guided run that collects the calibration data set.
 * Entered from idle with the CALIBRATE command (after init and idle, like
 * every other job). The run follows the fixed plan in cal_plan.h:
 *
 *   step 0            GAIN: water in, auto-gain on the water, gain LOCKED
 *   for each sample   BLANK (water), then every dilution x CAL_INSERTIONS
 *   last step         BLANK_END (water again: drift over the whole run)
 *
 * Every step is one cuvette insertion:
 *   lamp off, CAL_DARK_SETTLE_MS, CAL_N_READINGS dark readings
 *     dark enough? (max dark avg < 5 % FS, as in STATE_GET_MEASUREMENT): if not,
 *     io_notify(MSG_STRAY_LIGHT), wait 2 s, read the dark again (rows DARK_STRAY),
 *     up to DARK_RETRIES_MAX, then ERR_STRAY_LIGHT
 *   lamp on,  CAL_LAMP_SETTLE_MS, CAL_N_READINGS lit readings, lamp off
 *     in range? (dark <= lit < 98 % FS): NOT an error here, because a strong juice
 *     can absorb a channel completely; the rows are flagged and you can REDO
 *   spectrum of the insertion printed as a text bar chart (a few ms)
 * and logs, in this order, one row per single reading plus summary rows:
 *   DARK (x N), DARK_AVG, LIT (x N), LIT_AVG, NET (= LIT_AVG - DARK_AVG)
 * Gain trials log the same rows with kind GAIN, then one GAIN_LOCKED row.
 *
 * Rows go over USB as "CAL,<csv>" lines (header "CALH,<csv>", end "CALEND").
 * host/calib_logger saves them to a .csv file on the laptop. Prompts and
 * notes are "#" lines. The same header and rows also go to a new CALnnnn.CSV
 * file on the SD card (flushed after every insertion), so a run can be done
 * without the laptop. Every prompt, note and warning is shown on the screen.
 *
 * Between steps the device waits:
 *   Sample button / NEXT / SAMPLE  measure the step it is asking for
 *   Blank button  / REDO / BLANK   measure the PREVIOUS step again (its old
 *                                  rows stay; a REDO row is logged and the
 *                                  new rows carry attempt 2, 3, ...)
 *   ABORT                          stop, back to idle (rows so far are kept)
 *   STATUS                         where the run is
 */
#include "states.h"
#include "config.h"
#include "cal_plan.h"
#include "drivers/lamp.h"
#include "storage/sd_log.h"
#include "io/user_io.h"
#include "pico/stdlib.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "analysis/spectra.h"

void notify_now(ctx_t *c, event_t ev);      /* update_user.c */

/* ---------- the plan as a flat list of steps ---------- */

typedef enum { K_GAIN, K_BLANK, K_SAMPLE, K_BLANK_END } kind_t;
static const char *const KIND[] = {"GAIN", "BLANK", "SAMPLE", "BLANK_END"};

typedef struct {
    kind_t kind;
    int    sample;        /* 1..CAL_N_SAMPLES, 0 for GAIN / BLANK_END */
    const char *name;     /* "water" for gain and blanks */
    float  conc;          /* % v/v; 0 for water */
    int    insertion;     /* 1..n */
    int    n_insertions;
} step_t;

#define STEPS_PER_SAMPLE (CAL_BLANK_INSERTIONS + CAL_N_LEVELS * CAL_INSERTIONS)
#define N_STEPS (1 + CAL_N_SAMPLES * STEPS_PER_SAMPLE + CAL_BLANK_INSERTIONS)

static int first_step_of(int sample) {      /* sample 1..N */
    return 1 + (sample - 1) * STEPS_PER_SAMPLE;
}

static step_t step_at(int pos) {
    step_t s = {K_GAIN, 0, "water", 0.0f, 1, 1};
    if (pos == 0) return s;
    int p = pos - 1;
    if (p >= CAL_N_SAMPLES * STEPS_PER_SAMPLE) {
        s.kind = K_BLANK_END;
        s.insertion = p - CAL_N_SAMPLES * STEPS_PER_SAMPLE + 1;
        s.n_insertions = CAL_BLANK_INSERTIONS;
        return s;
    }
    s.sample = p / STEPS_PER_SAMPLE + 1;
    int q = p % STEPS_PER_SAMPLE;
    if (q < CAL_BLANK_INSERTIONS) {
        s.kind = K_BLANK;
        s.insertion = q + 1;
        s.n_insertions = CAL_BLANK_INSERTIONS;
        return s;
    }
    q -= CAL_BLANK_INSERTIONS;
    s.kind = K_SAMPLE;
    s.name = CAL_SAMPLES[s.sample - 1];
    s.conc = CAL_LEVELS[q / CAL_INSERTIONS];
    s.insertion = q % CAL_INSERTIONS + 1;
    s.n_insertions = CAL_INSERTIONS;
    return s;
}

/* ---------- screen ---------- */

static char     note[SCREEN_CHARS + 1];   /* result of the last step, shown under the next prompt */
static uint16_t note_colour;
static char     sd_file[13];              /* CALnnnn.CSV, "" = not logging to the card */
static bool     sd_warned;

static void set_note(uint16_t colour, const char *t) {
    snprintf(note, sizeof note, "%.16s", t);   /* clipped to the screen width */
    note_colour = colour;
}

/* a short message on its own screen (title + wrapped text) */
static void show(uint16_t colour, const char *title, const char *text) {
    screen_t sc;
    screen_clear(&sc);
    screen_line(&sc, 0, colour, "%s", title);
    screen_wrap(&sc, 2, 7, COL_TEXT, text);
    io_screen(&sc);
}

/* ---------- log rows ---------- */

#define CAL_LINE_MAX 400

/* one line to USB (with its prefix) and to the run's file on the SD card */
static void emit(const char *prefix, const char *line) {
    printf("%s%s", prefix, line);
    if (sd_file[0] && !sd_cal_write(line)) {
        sd_file[0] = '\0';                      /* stop trying; USB keeps going */
        if (!sd_warned) {
            sd_warned = true;
            printf("# WARNING: SD card write failed: this run continues over USB only\n");
            set_note(COL_ERROR, "SD write FAILED");
        }
    }
}

/* the 18 read-out slots, in the AS7343 auto-SMUX order (channels.h) */
static const char *const SLOT[N_RAW] = {
    "FZ", "FY", "FXL", "NIR", "VIS1", "VIS2", "F2", "F3", "F4", "F6", "VIS3", "VIS4",
    "F1", "F7", "F8", "F5", "VIS5", "VIS6"};

static void print_header(void) {
    char b[CAL_LINE_MAX];
    int n = snprintf(b, sizeof b, "seq,time_ms,kind,sample_no,sample,conc_pct,insertion,attempt,row,reading,"
                     "gain_code,gain_x,atime,astep,tint_ms,full_scale,lamp,saturated,max_frac");
    for (int i = 0; i < N_RAW; i++) n += snprintf(b + n, sizeof b - n, ",%s", SLOT[i]);
    snprintf(b + n, sizeof b - n, "\n");
    emit("CALH,", b);
}

static float gain_x(uint8_t code) { return code == 0 ? 0.5f : (float)(1u << (code - 1)); }

/* one CSV row; v = NULL leaves the 18 channel fields empty (REDO / GAIN_LOCKED) */
static void print_row(ctx_t *c, const step_t *s, int attempt, const char *row, int reading,
                      bool lamp, bool sat, const float *v, bool integer) {
    const as7343_t *x = &c->sensor;
    float fs = (float)as7343_full_scale(x), mx = 0;
    if (v) for (int i = 0; i < N_RAW; i++) if (v[i] > mx) mx = v[i];
    char b[CAL_LINE_MAX];
    int n = snprintf(b, sizeof b, "%lu,%lu,%s,%d,%s,%g,%d,%d,%s,%d,%u,%g,%u,%u,%.2f,%.0f,%d,%d,%.4f",
           (unsigned long)++c->cal.seq, (unsigned long)to_ms_since_boot(get_absolute_time()),
           KIND[s->kind], s->sample, s->name, s->conc, s->insertion, attempt, row, reading,
           x->gain_code, gain_x(x->gain_code), x->atime, x->astep, as7343_tint_ms(x), fs,
           lamp, sat, v ? mx / fs : 0.0f);
    for (int i = 0; i < N_RAW && n < (int)sizeof b; i++) {
        if (!v) n += snprintf(b + n, sizeof b - n, ",");
        else n += snprintf(b + n, sizeof b - n, integer ? ",%.0f" : ",%.2f", v[i]);
    }
    if (n < (int)sizeof b) snprintf(b + n, sizeof b - n, "\n");
    emit("CAL,", b);
}

/* ---------- one insertion: dark then lit, every reading logged ---------- */

typedef struct {
    float dark[N_RAW], lit[N_RAW], net[N_RAW];
    bool  sat;              /* any lit reading saturated (STATUS2 or >= SAT_FRACTION x FS) */
    bool  out_of_range;     /* some channel lit < dark - RANGE_NOISE_COUNTS */
} insertion_t;

typedef enum { MEAS_OK, MEAS_I2C_FAIL, MEAS_STRAY } meas_result_t;

static bool read_block(ctx_t *c, const step_t *s, int attempt, const char *name, const char *avg_name,
                       bool lamp, float avg[N_RAW], bool *sat_any) {
    float acc[N_RAW] = {0}, one[N_RAW];
    uint16_t raw[N_RAW];
    float fs = (float)as7343_full_scale(&c->sensor);
    *sat_any = false;
    for (int n = 1; n <= CAL_N_READINGS; n++) {
        bool sat = false;
        if (!as7343_read(&c->sensor, raw, &sat)) return false;
        for (int i = 0; i < N_RAW; i++) {
            one[i] = raw[i];
            acc[i] += raw[i];
            if (one[i] >= SAT_FRACTION * fs) sat = true;
        }
        *sat_any |= sat;
        print_row(c, s, attempt, name, n, lamp, sat, one, true);
    }
    for (int i = 0; i < N_RAW; i++) avg[i] = acc[i] / CAL_N_READINGS;
    print_row(c, s, attempt, avg_name, 0, lamp, *sat_any, avg, false);
    return true;
}

static float max_of(const float v[N_RAW]);

static meas_result_t measure_insertion(ctx_t *c, const step_t *s, int attempt, insertion_t *m) {
    bool dsat;
    float fs = (float)as7343_full_scale(&c->sensor);
    lamp_off();
    sleep_ms(CAL_DARK_SETTLE_MS);
    for (int retries = 0; ; retries++) {              /* dark enough? */
        bool last = false;
        if (!read_block(c, s, attempt, retries ? "DARK_RETRY" : "DARK", retries ? "DARK_RETRY_AVG" : "DARK_AVG",
                        false, m->dark, &dsat)) { lamp_off(); return MEAS_I2C_FAIL; }
        if (max_of(m->dark) < DARK_LEAK_FRACTION * fs) break;
        last = retries >= DARK_RETRIES_MAX;
        print_row(c, s, attempt, "DARK_STRAY", retries + 1, false, dsat, NULL, false);
        if (last) return MEAS_STRAY;
        notify_now(c, MSG_STRAY_LIGHT);               /* "Close the lid" */
        sleep_ms(STRAY_LIGHT_WAIT_MS);
    }
    lamp_on();                                         /* waits LAMP_SETTLE_MS itself */
    if (CAL_LAMP_SETTLE_MS > LAMP_SETTLE_MS) sleep_ms(CAL_LAMP_SETTLE_MS - LAMP_SETTLE_MS);
    bool ok = read_block(c, s, attempt, "LIT", "LIT_AVG", true, m->lit, &m->sat);
    lamp_off();                                        /* on only as long as needed */
    if (!ok) return MEAS_I2C_FAIL;
    m->out_of_range = false;
    for (int i = 0; i < N_RAW; i++) {
        m->net[i] = m->lit[i] - m->dark[i];
        if (m->lit[i] < m->dark[i] - RANGE_NOISE_COUNTS) m->out_of_range = true;
    }
    print_row(c, s, attempt, "NET", 0, true, m->sat, m->net, false);
    return MEAS_OK;
}

static state_t meas_fail(ctx_t *c, meas_result_t r) {
    return fail(c, r == MEAS_STRAY ? ERR_STRAY_LIGHT : ERR_I2C_COMMS);
}

/* ---------- spectrum of one insertion, as a text bar chart over USB ---------- */

#define BAR_W 40
static void bar(float frac) {
    int n = (int)lroundf(frac * BAR_W);
    if (n < 0) n = 0;
    if (n > BAR_W) n = BAR_W;
    putchar('|');
    for (int i = 0; i < BAR_W; i++) putchar(i < n ? '#' : ' ');
    putchar('|');
}

static void show_spectrum(ctx_t *c, const step_t *s, const insertion_t *m) {
    float net[N_A];
    spectra_select(m->net, net);
    if (s->kind != K_SAMPLE || !c->cal.have_blank) {
        float mx = 1;
        for (int k = 0; k < N_A; k++) if (net[k] > mx) mx = net[k];
        printf("# spectrum (net counts, lamp minus dark):\n");
        for (int k = 0; k < N_A; k++) {
            printf("#  %-4s %4.0f nm %8.0f ", CH[k].name, CH[k].peak_nm, net[k]);
            bar(net[k] / mx);
            printf("\n");
        }
        return;
    }
    float A[N_A];
    spectra_absorbance(net, c->cal.blank_net, T_MIN, A);
    printf("# spectrum (absorbance vs this series' water blank, bar full = A %.0f):\n", -log10f(T_MIN));
    for (int k = 0; k < N_A; k++) {
        printf("#  %-4s %4.0f nm  A=%6.3f  T=%5.1f%% ", CH[k].name, CH[k].peak_nm, A[k], 100 * powf(10, -A[k]));
        bar(A[k] / -log10f(T_MIN));
        printf("\n");
    }
}

static float max_of(const float v[N_RAW]) {
    float m = v[0];
    for (int i = 1; i < N_RAW; i++) if (v[i] > m) m = v[i];
    return m;
}

/* ---------- step 0: auto-gain on water, then lock ---------- */

static state_t do_gain(ctx_t *c, const step_t *s) {
    int gain = GAIN_DEFAULT;
    bool went_down = false;
    insertion_t m;
    float fs = 0;
    for (int it = 0; ; it++) {
        if (!as7343_set_gain(&c->sensor, (uint8_t)gain)) return fail(c, ERR_I2C_COMMS);
        fs = (float)as7343_full_scale(&c->sensor);
        meas_result_t mr = measure_insertion(c, s, it + 1, &m);   /* attempt = trial no. */
        if (mr != MEAS_OK) return meas_fail(c, mr);
        float f = max_of(m.lit) / fs;
        printf("# gain trial %d: gain %gx, lamp %g%%, brightest lit channel %.0f%% of full scale%s\n",
               it + 1, gain_x((uint8_t)gain), lamp_pct(), 100 * f, m.sat ? " (SATURATED)" : "");
        if (it >= GAIN_LOOP_MAX) return fail(c, ERR_GAIN_LIMIT);
        if (m.sat || f > BLANK_TARGET_HIGH) {
            if (gain > 0) gain--;
            else if (lamp_get_level() < LAMP_LEVEL_MAX) {    /* too bright even at 0.5x: dim the lamp */
                lamp_set_level(lamp_get_level() + 1);
                printf("# lamp dimmed to %g%%\n", lamp_pct());
            } else return fail(c, ERR_GAIN_LIMIT);
            went_down = true;
        } else if (f < BLANK_TARGET_LOW && !went_down && lamp_get_level() > 0) {
            lamp_set_level(lamp_get_level() - 1);            /* brighter lamp before more gain */
            printf("# lamp up to %g%%\n", lamp_pct());
        } else if (f < BLANK_TARGET_LOW && gain < 12) {
            gain++;
        } else break;
    }
    c->cal.gain = (uint8_t)gain;
    c->cal.gain_locked = true;
    show_spectrum(c, s, &m);
    print_row(c, s, 0, "GAIN_LOCKED", 0, false, false, NULL, false);
    float net = max_of(m.net);
    printf("# GAIN LOCKED at %gx (code %d), lamp %g%%, for the whole run. Water: brightest net channel %.0f counts.\n",
           gain_x((uint8_t)gain), gain, lamp_pct(), net);
    if (net < BLANK_MIN_NET) {
        printf("# WARNING: very little lamp light (%.0f net counts). Check the lamp and the cuvette, then ABORT and restart.\n", net);
        set_note(COL_WARN, "Lamp light LOW");
    } else {
        char t[32];
        snprintf(t, sizeof t, "Gain %gx locked", gain_x((uint8_t)gain));
        set_note(COL_OK, t);
    }
    return STATE_CALIBRATE;
}

/* ---------- prompts ---------- */

static void prompt_screen(ctx_t *c, const step_t *s) {
    screen_t sc;
    screen_clear(&sc);
    screen_line(&sc, 0, COL_TITLE, "Cal %d/%d", c->cal.pos + 1, N_STEPS);
    screen_line(&sc, 1, COL_TEXT, "Insert:");
    if (s->kind == K_SAMPLE) {
        screen_line(&sc, 2, COL_TEXT, "%s", s->name);
        screen_line(&sc, 3, COL_TEXT, "%g %% v/v", s->conc);
    } else {
        screen_line(&sc, 2, COL_TEXT, "WATER");
        screen_line(&sc, 3, COL_TEXT, "%s", s->kind == K_GAIN ? "(sets the gain)" : "(blank)");
    }
    if (s->n_insertions > 1) screen_line(&sc, 4, COL_TEXT, "insertion %d/%d", s->insertion, s->n_insertions);
    if (c->cal.attempt > 1) screen_line(&sc, 4, COL_WARN, "REDO attempt %d", c->cal.attempt);
    screen_line(&sc, 5, COL_OK, "Sample = measure");
    if (c->cal.last_pos > 0) screen_line(&sc, 6, COL_TEXT, "Blank = redo");
    if (note[0]) screen_line(&sc, 7, note_colour, "%s", note);
    else if (!sd_file[0]) screen_line(&sc, 7, COL_WARN, "SD: USB only");
    io_screen(&sc);
}

static void prompt(ctx_t *c) {
    step_t s = step_at(c->cal.pos);
    prompt_screen(c, &s);
    if (s.insertion == 1 && c->cal.attempt == 1) {
        if (s.kind == K_BLANK)
            printf("#\n# ===== SAMPLE %d of %d: %s =====\n", s.sample, CAL_N_SAMPLES, CAL_SAMPLES[s.sample - 1]);
        else if (s.kind == K_SAMPLE)
            printf("# ----- %s %g %% -----\n", s.name, s.conc);
        else if (s.kind == K_BLANK_END)
            printf("#\n# ===== FINAL BLANK (drift check) =====\n");
    }
    printf("# [step %d/%d] Insert ", c->cal.pos + 1, N_STEPS);
    if (s.kind == K_SAMPLE) printf("%s %g %% (v/v)", s.name, s.conc);
    else printf("WATER (%s)", s.kind == K_GAIN ? "for setting the gain" : "blank");
    if (s.n_insertions > 1) printf(", insertion %d of %d (take the cuvette out and put it back)", s.insertion, s.n_insertions);
    if (c->cal.attempt > 1) printf(" - REDO, attempt %d", c->cal.attempt);
    printf(".\n#   Press Sample (or type NEXT).");
    if (c->cal.last_pos >= 0) printf(" Blank / REDO = measure the previous step again.");
    printf(" ABORT = stop.\n");
    c->cal.prompted = true;
}

/* ---------- entry from idle ---------- */

void calibrate_start(ctx_t *c, int first_sample) {
    if (first_sample < 1 || first_sample > CAL_N_SAMPLES) first_sample = 1;
    memset(&c->cal, 0, sizeof c->cal);
    c->cal.active = true;
    c->cal.pos = 0;
    c->cal.resume_pos = first_step_of(first_sample);
    c->cal.last_pos = -1;
    c->cal.attempt = 1;
    c->cal.start_ms = to_ms_since_boot(get_absolute_time());
    lamp_off();
    note[0] = '\0';
    sd_warned = false;
    if (sd_cal_open(sd_file)) {
        printf("# SD card: this run is saved to %s\n", sd_file);
        char t[64];
        snprintf(t, sizeof t, "Saving this run to the SD card: %s", sd_file);
        show(COL_TITLE, "Calibration", t);
        sleep_ms(1500);
        set_note(COL_OK, sd_file);
    } else {
        printf("# WARNING: SD card %s: this run goes over USB only (run calib_logger)\n", sd_status_text(sd_status()));
        char t[64];
        snprintf(t, sizeof t, "SD card: %s. This run goes over USB only.", sd_status_text(sd_status()));
        show(COL_WARN, "Calibration", t);
        sleep_ms(2000);
        set_note(COL_WARN, "SD: USB only");
    }

    printf("#\n# ===== CALIBRATION RUN =====\n");
    printf("# meta firmware=%s\n", FIRMWARE_VERSION);
    printf("# meta readings_per_block=%d insertions_per_dilution=%d blank_insertions=%d\n",
           CAL_N_READINGS, CAL_INSERTIONS, CAL_BLANK_INSERTIONS);
    printf("# meta dark_settle_ms=%d lamp_settle_ms=%d atime=%d astep=%d tint_ms=%.2f\n",
           CAL_DARK_SETTLE_MS, CAL_LAMP_SETTLE_MS, SENSOR_ATIME, SENSOR_ASTEP, as7343_tint_ms(&c->sensor));
    printf("# meta gain_search start=%d target=%.2f-%.2f_of_full_scale\n", GAIN_DEFAULT, BLANK_TARGET_LOW, BLANK_TARGET_HIGH);
    printf("# meta samples=");
    for (int i = 0; i < CAL_N_SAMPLES; i++) printf(i ? ",%s" : "%s", CAL_SAMPLES[i]);
    printf("\n# meta levels_pct=");
    for (int i = 0; i < CAL_N_LEVELS; i++) printf(i ? ",%g" : "%g", CAL_LEVELS[i]);
    printf(" volume_ml=%g dilution=serial\n# meta start_sample=%d steps=%d init_light_leak=%s\n", CAL_VOLUME_ML, first_sample, N_STEPS,
           (c->warnings & WARN_STRAY_LIGHT) ? "yes" : "no");
    print_header();
}

/* ---------- the state ---------- */

static void finish(ctx_t *c, const char *why) {
    lamp_off();
    c->cal.active = false;
    bool saved = sd_file[0] && sd_cal_sync();
    sd_cal_close();
    unsigned long secs = (unsigned long)((to_ms_since_boot(get_absolute_time()) - c->cal.start_ms) / 1000);
    printf("# CALIBRATION %s after %lu rows, %lu s.\n", why, (unsigned long)c->cal.seq, secs);
    printf("CALEND\n");
    screen_t sc;
    screen_clear(&sc);
    screen_line(&sc, 0, COL_TITLE, "Calibration");
    screen_line(&sc, 1, COL_TITLE, "%s", why);
    screen_line(&sc, 3, COL_TEXT, "%lu rows", (unsigned long)c->cal.seq);
    screen_line(&sc, 4, COL_TEXT, "%lu min", (secs + 59) / 60);
    if (saved) screen_line(&sc, 6, COL_OK, "SD: %s", sd_file);
    else       screen_line(&sc, 6, COL_WARN, "SD: not saved");
    screen_line(&sc, 7, COL_TEXT, "Ready: Blank");
    io_screen(&sc);
    sd_file[0] = '\0';
}

state_t state_calibrate(ctx_t *c) {
    if (!c->cal.active) return STATE_IDLE;
    if (c->cal.pos >= N_STEPS) {
        finish(c, "COMPLETE");
        return STATE_IDLE;
    }
    if (!c->cal.prompted) prompt(c);

    command_t cmd;
    if (!io_poll(&cmd)) return STATE_CALIBRATE;

    switch (cmd.kind) {
    case CMD_ABORT:
        finish(c, "ABORTED");
        return STATE_IDLE;
    case CMD_RESET:                                    /* both buttons held: stop the run, start again */
        finish(c, "ABORTED");
        return reset_to_init(c);
    case CMD_STATUS: {
        step_t s = step_at(c->cal.pos);
        printf("# status: step %d/%d (%s %s %g %%), gain code %d, %lu rows logged, SD %s\n", c->cal.pos + 1,
               N_STEPS, KIND[s.kind], s.name, s.conc, c->cal.gain, (unsigned long)c->cal.seq,
               sd_file[0] ? sd_file : "not logging");
        return STATE_CALIBRATE;
    }
    case CMD_BLANK:                                    /* REDO the previous step */
        if (c->cal.last_pos < 0) {
            printf("# nothing to redo yet\n");
            set_note(COL_WARN, "Nothing to redo");
            c->cal.prompted = false;
            return STATE_CALIBRATE;
        }
        if (c->cal.last_pos == 0) {
            printf("# the gain step cannot be redone on its own: ABORT and CALIBRATE again\n");
            set_note(COL_WARN, "Gain: no redo");
            c->cal.prompted = false;
            return STATE_CALIBRATE;
        }
        if (c->cal.pos != c->cal.last_pos) {           /* step back, count the attempt */
            c->cal.pos = c->cal.last_pos;
            c->cal.attempt = 2;
        } else {
            c->cal.attempt++;
        }
        {
            step_t s = step_at(c->cal.pos);
            print_row(c, &s, c->cal.attempt, "REDO", 0, false, false, NULL, false);
        }
        /* measure it now (the cuvette is already in) */
        __attribute__((fallthrough));
    case CMD_SAMPLE: {
        step_t s = step_at(c->cal.pos);
        printf("# measuring...\n");
        show(COL_WARN, "Measuring...", "Keep the lid closed.");
        if (s.kind == K_GAIN) {
            state_t r = do_gain(c, &s);
            if (r != STATE_CALIBRATE) return r;
        } else {
            if (!as7343_set_gain(&c->sensor, c->cal.gain)) return fail(c, ERR_I2C_COMMS);   /* locked */
            insertion_t m;
            meas_result_t mr = measure_insertion(c, &s, c->cal.attempt, &m);
            if (mr != MEAS_OK) return meas_fail(c, mr);
            show_spectrum(c, &s, &m);
            if (s.kind != K_SAMPLE) {                  /* water blank: reference for the next series */
                spectra_select(m.net, c->cal.blank_net);
                c->cal.have_blank = true;
                memcpy(c->blank.r_net, c->cal.blank_net, sizeof c->blank.r_net);   /* SAMPLE works after the run */
                c->blank.gain = c->cal.gain;
                c->blank.time_ms = to_ms_since_boot(get_absolute_time());
                c->blank.valid = true;
            }
            printf("# done: brightest net %.0f counts%s%s\n", max_of(m.net),
                   m.sat ? "  WARNING: SATURATED - press Blank to redo" : "",
                   m.out_of_range ? "  NOTE: some channel lit < dark (fully absorbed or noise)" : "");
            if (m.sat)               set_note(COL_ERROR, "SATURATED: redo");
            else if (m.out_of_range) set_note(COL_WARN, "Lit<dark: check");
            else                     set_note(COL_OK, "Last step OK");
        }
        if (sd_file[0] && !sd_cal_sync()) {          /* every insertion safely on the card */
            sd_file[0] = '\0';
            printf("# WARNING: SD card write failed: this run continues over USB only\n");
            set_note(COL_ERROR, "SD write FAILED");
        }
        c->cal.last_pos = c->cal.pos;
        c->cal.pos = (c->cal.pos == 0) ? c->cal.resume_pos : c->cal.pos + 1;
        c->cal.attempt = 1;
        c->cal.prompted = false;
        return STATE_CALIBRATE;
    }
    default:
        printf("# during calibration: Sample/NEXT, Blank/REDO, STATUS, ABORT\n");
        return STATE_CALIBRATE;
    }
}
