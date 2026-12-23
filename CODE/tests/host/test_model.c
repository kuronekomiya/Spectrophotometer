/*
 * test_model.c - laptop test of the juice model in the firmware (no Pico needed).
 *
 * Replays every calibration and blind validation reading through the real
 * STATE_ANALYSE_DATA code: net counts of the blank and the sample in, juice,
 * concentration and warnings out. The answers must match those of the analysis
 * notebook (Calibration_data/model_v2/export/test_vectors.h).
 *
 * From CODE/:
 *   cc -std=c11 -Isrc -Itests/host -I../Calibration_data/model_v2/export -o test_model \
 *      tests/host/test_model.c src/states/analyse_data.c src/analysis/identify.c \
 *      src/analysis/juice_model.c src/analysis/spectra.c -lm
 *   ./test_model ..
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "states/states.h"
#include "test_vectors.h"

/* 24 calibration readings, then 10 validation samples */
static const char *const FILES[] = {
    "Calibration_data/cranberry.csv", "Calibration_data/pineapple.csv", "Calibration_data/apple.csv",
    "Calibration_data/orange.csv", "Calibration_data/blackcurrant.csv", "Validation_data/validate.csv",
};
enum { COL_KIND = 2, COL_JUICE = 5, COL_CONC = 6, COL_NET = 15, N_CAL = 24 };

static int checks, failures;
static void check(bool ok, const char *what, int i) {
    checks++;
    if (!ok) { failures++; printf("FAIL %s (reading %d)\n", what, i); }
}

/* CSV line -> fields, empty fields kept */
static int split(char *s, char *f[], int max) {
    int n = 0;
    s[strcspn(s, "\r\n")] = '\0';
    while (n < max) {
        f[n++] = s;
        s = strchr(s, ',');
        if (!s) break;
        *s++ = '\0';
    }
    return n;
}

/* The notebook's vector for this spectrum. Matched by absorbance, because the notebook
 * lists the last two validation samples in another order than the raw file. -1 = none. */
static int find_vector(const float A[N_A]) {
    for (int v = 0; v < TV_N; v++) {
        int k = 0;
        while (k < N_A && fabsf(A[k] - TV_A[v][k]) < 2e-4f) k++;
        if (k == N_A) return v;
    }
    return -1;
}

/* 13 channel values -> the sensor's 18 read-out slots */
static void to_slots(const float ch[N_A], float slot[N_RAW]) {
    for (int k = 0; k < N_A; k++) if (CH[k].smux >= 0) slot[CH[k].smux] = ch[k];
    for (int i = 0; i < 6; i++) slot[VIS_SLOTS[i]] = ch[CH_VIS];
}

static void test_reading(ctx_t *c, int i, const char *label, const char *conc, int tally[3]) {
    c->warnings = 0;
    c->meas.label[0] = '\0';
    check(state_analyse_data(c) == STATE_SAVE_DATA, "next state", i);
    const match_t *m = &c->result.match;

    int v = find_vector(c->result.A);
    check(v >= 0, "absorbance matches the notebook", i);
    if (v < 0) return;
    check(m->juice == TV_JUICE_PY[v], "juice matches the notebook", i);
    check(m->too_dilute == (TV_JUICE_PY[v] < 0), "too dilute", i);
    check(!!(c->warnings & WARN_TOO_DILUTE) == m->too_dilute, "too dilute warning", i);
    if (m->juice >= 0) {
        check(m->confidence >= 0 && m->confidence <= 1, "confidence in 0..1", i);
        if (m->juice == TV_JUICE_TRUE[v]) check(fabsf(m->conc_pct - TV_CONC_PY[v]) < 0.2f, "concentration matches the notebook", i);
        bool pale = !strcmp(identify_name(m->juice), "pineapple") || !strcmp(identify_name(m->juice), "apple");
        check(!!(c->warnings & WARN_CONC_UNRELIABLE) == pale, "uncertain concentration warning", i);
        check(!!(c->warnings & WARN_OUT_OF_RANGE) == (m->conc_pct < CONC_CAL_MIN || m->conc_pct > CONC_CAL_MAX), "range warning", i);
    } else {
        check(isnan(m->conc_pct) && isnan(m->confidence), "nothing reported when too dilute", i);
    }
    tally[m->juice < 0 ? 2 : m->juice == TV_JUICE_TRUE[v] ? 0 : 1]++;
    printf("%2d  %-7s %6s %%  true %-12s -> %-14s %5.1f %%  conf. %.2f  warnings 0x%03lx\n", i, label, conc,
           identify_name(TV_JUICE_TRUE[v]), m->juice < 0 ? "(too dilute)" : identify_name(m->juice),
           m->conc_pct, m->confidence, (unsigned long)c->warnings);

    /* a labelled reading is kept for fitting, never classified */
    strcpy(c->meas.label, "orange");
    state_analyse_data(c);
    check(c->result.is_calibration && c->result.match.juice < 0, "labelled reading not classified", i);
}

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : "..";
    static ctx_t c;
    int i = 0, cal[3] = {0}, val[3] = {0};              /* right, wrong, too dilute */
    for (unsigned f = 0; f < sizeof FILES / sizeof FILES[0]; f++) {
        char path[512], line[4096], *col[64];
        snprintf(path, sizeof path, "%s/%s", root, FILES[f]);
        FILE *fp = fopen(path, "r");
        if (!fp) { perror(path); return 2; }
        if (!fgets(line, sizeof line, fp)) return 2;     /* header */
        while (fgets(line, sizeof line, fp)) {
            if (split(line, col, 64) < COL_NET + N_A) continue;
            float net[N_A];
            for (int k = 0; k < N_A; k++) net[k] = strtof(col[COL_NET + k], NULL);
            if (!strcmp(col[COL_KIND], "BLANK")) { memcpy(c.blank.r_net, net, sizeof net); continue; }
            if (i >= TV_N) { printf("more readings than test vectors\n"); return 2; }
            to_slots(net, c.meas.net);
            test_reading(&c, i, col[COL_JUICE], col[COL_CONC], i < N_CAL ? cal : val);
            i++;
        }
        fclose(fp);
    }
    check(i == TV_N, "number of readings", i);
    printf("\ncalibration readings: %d right, %d wrong, %d too dilute (these were used to fit the model)\n", cal[0], cal[1], cal[2]);
    printf("blind validation:     %d right, %d wrong, %d too dilute\n", val[0], val[1], val[2]);
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
