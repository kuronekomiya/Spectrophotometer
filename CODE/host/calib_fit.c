/*
 * NOTE: this fits the PREVIOUS model (straight line, all channels) and is kept for
 * reference. The firmware now uses the model exported by the analysis notebook
 * (src/analysis/juice_model.h) and no longer reads the calibration.h written here.
 *
 * calib_fit.c - PC calibration tool. Plain C99, uses the firmware's own
 * analysis code (spectra.c, classifier.c), so the numbers match the device.
 *
 * Build (macOS/Linux):  cc -I../src/analysis -o calib_fit calib_fit.c classifier.c ../src/analysis/spectra.c -lm
 *
 * Inputs
 *   log.csv        the device's log: send LOG, save the terminal output.
 *                  Lines that are not data rows (JSON, '#...') are ignored,
 *                  so several logs or a whole terminal capture can be passed.
 *   reference.csv  reference spectrophotometer export, 10 mm cuvette:
 *                    wavelength_nm,D1,D2,...      (ids = SAMPLE labels)
 *                    400,0.512,0.103,...
 * Model
 *   model.txt      the editable calibration (text). Every command rewrites it
 *                  (previous copy kept as model.txt.bak) and regenerates
 *                  firmware/src/calibration.h. Rebuild + flash to use it.
 *
 * Commands
 *   calib_fit ref    model.txt reference.csv log.csv...   instrument a1, a0 per channel
 *   calib_fit juice  model.txt log.csv... [--only NAME]   add / refit juices
 *   calib_fit remove model.txt NAME
 *   calib_fit show   model.txt
 *   option  -o PATH  where to write calibration.h (default ../firmware/src/calibration.h)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include "spectra.h"
#include "classifier.h"

#define T_MIN_HOST 0.001f      /* same as config.h T_MIN */
#define MAX_ROWS   8000
#define MAX_REF    64
#define MAX_WL     4000
#define LINE_LEN   8192

static const char *header_path = "../firmware/src/calibration.h";

/* ================================================================ */
/* Log rows                                                         */
/* ================================================================ */
typedef struct {
    int   id, type;              /* 0 blank, 1 sample, 2 error */
    char  label[16];
    float known_conc;
    int   gain;
    float dark[N_RAW], raw[N_RAW];
    /* derived */
    int   has_A;
    float A_raw[N_A];
} row_t;

static row_t rows[MAX_ROWS];
static int n_rows;

static int split(char *s, char **t, int max) {
    int n = 0;
    t[n++] = s;
    for (; *s && n < max; s++) if (*s == ',') { *s = 0; t[n++] = s + 1; }
    for (int i = 0; i < n; i++) {
        char *e = t[i] + strlen(t[i]);
        while (e > t[i] && isspace((unsigned char)e[-1])) *--e = 0;
        while (isspace((unsigned char)*t[i])) t[i]++;
    }
    return n;
}

static float fnum(const char *s) { return *s ? strtof(s, NULL) : NAN; }

/* columns: id,time_ms,type,label,known_conc,juice,conc_pct,confidence,s,gain,atime,astep,D0..D17,raw0..raw17,warnings,error */
static void read_log(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(1); }
    char line[LINE_LEN], *t[64];
    int before = n_rows;
    while (fgets(line, sizeof line, f) && n_rows < MAX_ROWS) {
        if (!isdigit((unsigned char)line[0])) continue;
        int n = split(line, t, 64);
        if (n < 12 + 2 * N_RAW) continue;
        row_t r;
        memset(&r, 0, sizeof r);
        r.id = atoi(t[0]);
        r.type = !strcmp(t[2], "blank") ? 0 : !strcmp(t[2], "sample") ? 1 : 2;
        snprintf(r.label, sizeof r.label, "%s", t[3]);
        r.known_conc = fnum(t[4]);
        r.gain = atoi(t[9]);
        for (int i = 0; i < N_RAW; i++) { r.dark[i] = fnum(t[12 + i]); r.raw[i] = fnum(t[12 + N_RAW + i]); }
        rows[n_rows++] = r;
    }
    fclose(f);
    printf("read %d row(s) from %s\n", n_rows - before, path);
}

/* A_raw for every sample, against the most recent earlier blank at the same
 * gain - exactly what the device did (spectra.c).                         */
static void compute_absorbance(void) {
    int blank = -1, no_blank = 0;
    for (int i = 0; i < n_rows; i++) {
        row_t *r = &rows[i];
        if (r->type == 0) { blank = i; continue; }
        if (r->type != 1) continue;
        if (blank < 0 || rows[blank].gain != r->gain) { no_blank++; continue; }
        float rr[N_A], rd[N_A], rn[N_A], sr[N_A], sd[N_A], sn[N_A];
        spectra_select(rows[blank].raw, rr); spectra_select(rows[blank].dark, rd); spectra_net(rr, rd, rn);
        spectra_select(r->raw, sr);          spectra_select(r->dark, sd);          spectra_net(sr, sd, sn);
        spectra_absorbance(sn, rn, T_MIN_HOST, r->A_raw);
        r->has_A = 1;
    }
    if (no_blank) printf("  note: %d sample(s) had no earlier blank at the same gain; ignored\n", no_blank);
}

/* ================================================================ */
/* Model file                                                       */
/* ================================================================ */
static char juice_names[MAX_JUICES][16];

static void model_defaults(model_t *m) {
    memset(m, 0, sizeof *m);
    m->gain_code = -1;
    for (int k = 0; k < N_A; k++) m->a1[k] = 1;
    m->s_min = 0.02f;
    m->score_max = 0.05f;
}

static int ch_index(const char *n) {
    for (int k = 0; k < N_A; k++) if (!strcmp(CH[k].name, n)) return k;
    return -1;
}

static int find_juice(const model_t *m, const char *n) {
    for (int j = 0; j < m->n_juice; j++) if (!strcmp(m->juice[j].name, n)) return j;
    return -1;
}

static void load_model(const char *path, model_t *m) {
    model_defaults(m);
    FILE *f = fopen(path, "r");
    if (!f) { printf("%s not found: starting a new model\n", path); return; }
    char line[LINE_LEN], w[32];
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%31s", w) != 1 || w[0] == '#') continue;
        char *p = line + strspn(line, " \t") + strlen(w);
        if (!strcmp(w, "CALIBRATED")) m->calibrated = atoi(p);
        else if (!strcmp(w, "GAIN")) m->gain_code = atoi(p);
        else if (!strcmp(w, "LIMITS")) sscanf(p, "%f %f", &m->s_min, &m->score_max);
        else if (!strcmp(w, "CH")) {
            char n[16]; float a1, a0;
            if (sscanf(p, "%15s %f %f", n, &a1, &a0) == 3 && ch_index(n) >= 0) { m->a1[ch_index(n)] = a1; m->a0[ch_index(n)] = a0; }
        } else if (!strcmp(w, "JUICE") && m->n_juice < MAX_JUICES) {
            juice_ref_t *j = &m->juice[m->n_juice];
            char *t[8 + N_A];
            char *q = p; while (*q == ' ') q++;
            for (char *c = q; *c; c++) if (*c == ' ' || *c == '\t') *c = ',';
            int n = 0; char *tok = strtok(q, ",\n");
            while (tok && n < 6 + N_A) { t[n++] = tok; tok = strtok(NULL, ",\n"); }
            if (n != 6 + N_A) { fprintf(stderr, "bad JUICE line in %s\n", path); exit(1); }
            snprintf(juice_names[m->n_juice], 16, "%s", t[0]);
            j->name = juice_names[m->n_juice];
            j->slope = strtof(t[1], 0); j->intercept = strtof(t[2], 0);
            j->cmin = strtof(t[3], 0); j->cmax = strtof(t[4], 0); j->conc_unc = strtof(t[5], 0);
            for (int k = 0; k < N_A; k++) j->shape[k] = strtof(t[6 + k], 0);
            m->n_juice++;
        }
    }
    fclose(f);
}

static void write_model_text(FILE *f, const model_t *m) {
    fprintf(f, "# Juice spectrophotometer model (edit-able). Generated by calib_fit.\n");
    fprintf(f, "CALIBRATED %d\nGAIN %d\n", m->calibrated, m->gain_code);
    fprintf(f, "# CH name a1 a0     A = a1*A_raw + a0 (instrument vs reference)\n");
    for (int k = 0; k < N_A; k++) fprintf(f, "CH %s %.6f %.6f\n", CH[k].name, m->a1[k], m->a0[k]);
    fprintf(f, "# LIMITS s_min score_max\nLIMITS %.5f %.5f\n", m->s_min, m->score_max);
    fprintf(f, "# JUICE name slope intercept cmin cmax conc_unc shape[");
    for (int k = 0; k < N_A; k++) fprintf(f, k ? " %s" : "%s", CH[k].name);
    fprintf(f, "]   (s = slope*conc + intercept)\n");
    for (int j = 0; j < m->n_juice; j++) {
        const juice_ref_t *r = &m->juice[j];
        fprintf(f, "JUICE %s %.6f %.6f %.2f %.2f %.3f", r->name, r->slope, r->intercept, r->cmin, r->cmax, r->conc_unc);
        for (int k = 0; k < N_A; k++) fprintf(f, " %.6f", r->shape[k]);
        fprintf(f, "\n");
    }
}

static void write_header(const model_t *m) {
    FILE *f = fopen(header_path, "w");
    if (!f) { fprintf(stderr, "warning: cannot write %s\n", header_path); return; }
    fprintf(f, "/*\n * calibration.h - GENERATED by host/calib_fit from model.txt. Do not edit by\n"
               " * hand: edit model.txt or re-run calib_fit, then rebuild and re-flash.\n */\n"
               "#ifndef CALIBRATION_H\n#define CALIBRATION_H\n#include \"analysis/classifier.h\"\n\n"
               "static const model_t CALIBRATION = {\n");
    fprintf(f, "    .calibrated = %d,\n    .gain_code = %d,\n", m->calibrated, m->gain_code);
    fprintf(f, "    .a1 = {"); for (int k = 0; k < N_A; k++) fprintf(f, k ? ", %.6ff" : "%.6ff", m->a1[k]); fprintf(f, "},\n");
    fprintf(f, "    .a0 = {"); for (int k = 0; k < N_A; k++) fprintf(f, k ? ", %.6ff" : "%.6ff", m->a0[k]); fprintf(f, "},\n");
    fprintf(f, "    .s_min = %.5ff,\n    .score_max = %.5ff,\n    .n_juice = %d,\n    .juice = {\n",
            m->s_min, m->score_max, m->n_juice);
    for (int j = 0; j < m->n_juice; j++) {
        const juice_ref_t *r = &m->juice[j];
        fprintf(f, "        { .name = \"%s\", .slope = %.6ff, .intercept = %.6ff, .cmin = %.2ff, .cmax = %.2ff, .conc_unc = %.3ff,\n          .shape = {",
                r->name, r->slope, r->intercept, r->cmin, r->cmax, r->conc_unc);
        for (int k = 0; k < N_A; k++) fprintf(f, k ? ", %.6ff" : "%.6ff", r->shape[k]);
        fprintf(f, "} },\n");
    }
    fprintf(f, "    },\n};\n\n#endif\n");
    fclose(f);
    printf("wrote %s  -> rebuild and flash the firmware to use it\n", header_path);
}

static void save_model(const char *path, const model_t *m) {
    char bak[512];
    snprintf(bak, sizeof bak, "%s.bak", path);
    rename(path, bak);
    FILE *f = fopen(path, "w");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); exit(1); }
    write_model_text(f, m);
    fclose(f);
    printf("\nwrote %s (previous version: %s)\n", path, bak);
    write_header(m);
}

/* ================================================================ */
/* Least squares with leave-one-out error                           */
/* ================================================================ */
typedef struct { int n; double m, b, r2, rmse, loo; } fit_t;

static fit_t linfit(const double *x, const double *y, int n) {
    fit_t F = {n, NAN, NAN, NAN, NAN, NAN};
    if (n < 3) return F;
    double mx = 0, my = 0, sxx = 0, sxy = 0, syy = 0, sse = 0, press = 0;
    for (int i = 0; i < n; i++) { mx += x[i]; my += y[i]; }
    mx /= n; my /= n;
    for (int i = 0; i < n; i++) {
        sxx += (x[i] - mx) * (x[i] - mx); sxy += (x[i] - mx) * (y[i] - my); syy += (y[i] - my) * (y[i] - my);
    }
    if (sxx <= 0) return F;
    F.m = sxy / sxx; F.b = my - F.m * mx;
    for (int i = 0; i < n; i++) {
        double e = y[i] - (F.m * x[i] + F.b), h = 1.0 / n + (x[i] - mx) * (x[i] - mx) / sxx;
        sse += e * e; press += (e / (1 - h)) * (e / (1 - h));
    }
    F.r2 = syy > 0 ? 1 - sse / syy : NAN;
    F.rmse = sqrt(sse / n);
    F.loo = sqrt(press / n);
    return F;
}

/* ================================================================ */
/* ref: instrument calibration                                      */
/* ================================================================ */
static char  ref_id[MAX_REF][32];
static int   n_ref, n_wl;
static float wl[MAX_WL], refA[MAX_REF][MAX_WL];

static void read_reference(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(1); }
    char line[LINE_LEN], *t[MAX_REF + 1];
    if (!fgets(line, sizeof line, f)) exit(1);
    int n = split(line, t, MAX_REF + 1);
    n_ref = n - 1;
    for (int i = 0; i < n_ref; i++) snprintf(ref_id[i], 32, "%s", t[i + 1]);
    while (fgets(line, sizeof line, f) && n_wl < MAX_WL) {
        n = split(line, t, MAX_REF + 1);
        if (n < 2 || !*t[0]) continue;
        wl[n_wl] = strtof(t[0], 0);
        for (int i = 0; i < n_ref; i++) refA[i][n_wl] = i + 1 < n ? fnum(t[i + 1]) : NAN;
        n_wl++;
    }
    fclose(f);
    printf("reference: %d solution(s), %d wavelengths %.0f-%.0f nm\n", n_ref, n_wl, wl[0], wl[n_wl - 1]);
}

/* What the reference spectrum looks like through channel k: transmittance
 * averaged over a Gaussian band of the channel's FWHM, then back to A
 * (the band-averaged Beer-Lambert form; see the science doc, section 3).   */
static double ref_band(int id, int k) {
    double pk = CH[k].peak_nm, fw = CH[k].fwhm_nm, sw = 0, st = 0;
    if (wl[0] > pk - fw / 2 || wl[n_wl - 1] < pk + fw / 2) return NAN;  /* band not covered */
    for (int i = 0; i < n_wl; i++) {
        if (!isfinite(refA[id][i])) continue;
        double d = (wl[i] - pk) / fw, w = exp(-4 * log(2.0) * d * d);
        double dl = i == 0 ? wl[1] - wl[0] : i == n_wl - 1 ? wl[i] - wl[i - 1] : 0.5 * (wl[i + 1] - wl[i - 1]);
        sw += w * dl; st += w * dl * pow(10, -refA[id][i]);
    }
    return sw > 0 ? -log10(st / sw) : NAN;
}

static int cmd_ref(const char *model_path, const char *ref_path, int nl, char **logs) {
    model_t m;
    load_model(model_path, &m);
    read_reference(ref_path);
    for (int i = 0; i < nl; i++) read_log(logs[i]);
    compute_absorbance();

    double sum[MAX_REF][N_A] = {{0}};
    int cnt[MAX_REF] = {0}, gain = -1;
    for (int i = 0; i < n_rows; i++) {
        row_t *r = &rows[i];
        if (r->type != 1 || !r->has_A || !r->label[0]) continue;
        int id = -1;
        for (int j = 0; j < n_ref; j++) if (!strcmp(ref_id[j], r->label)) id = j;
        if (id < 0) continue;                         /* juice calibration rows etc. */
        if (gain >= 0 && gain != r->gain) { fprintf(stderr, "reference readings used two gains (%d, %d): retake after one blank\n", gain, r->gain); return 1; }
        gain = r->gain;
        for (int k = 0; k < N_A; k++) sum[id][k] += r->A_raw[k];
        cnt[id]++;
    }
    if (gain < 0) { fprintf(stderr, "no SAMPLE rows labelled with a reference id were found\n"); return 1; }

    printf("\nInstrument calibration: A_ref(band) = a1 * A_device + a0\n");
    printf("%-4s %5s %3s %8s %8s %7s %7s %8s\n", "ch", "nm", "n", "a1", "a0", "R2", "RMSE", "LOO-RMSE");
    for (int k = 0; k < N_A; k++) {
        double x[MAX_REF], y[MAX_REF], lo = 1e9, hi = -1e9;
        int n = 0;
        for (int id = 0; id < n_ref; id++) {
            if (!cnt[id]) continue;
            double yr = ref_band(id, k), xd = sum[id][k] / cnt[id];
            if (!isfinite(yr) || yr > 1.5 || xd >= 2.99) continue;   /* outside the linear window */
            x[n] = xd; y[n] = yr; n++;
            if (yr < lo) lo = yr;
            if (yr > hi) hi = yr;
        }
        fit_t F = linfit(x, y, n);
        if (n < 3 || hi - lo < 0.1 || !(F.m > 0)) {
            m.a1[k] = 1; m.a0[k] = 0;
            printf("%-4s %5.0f %3d   kept a1=1, a0=0 (need >=3 solutions spanning >=0.1 A here)\n", CH[k].name, CH[k].peak_nm, n);
            continue;
        }
        m.a1[k] = (float)F.m; m.a0[k] = (float)F.b;
        printf("%-4s %5.0f %3d %8.4f %8.4f %7.4f %7.4f %8.4f\n", CH[k].name, CH[k].peak_nm, n, F.m, F.b, F.r2, F.rmse, F.loo);
    }
    m.calibrated = 1;
    m.gain_code = gain;
    printf("gain code %d is now forced at every blank. Quote LOO-RMSE (error on a solution left out).\n", gain);
    if (m.n_juice) printf("note: juices already in the model were fitted with the old a1/a0: re-run 'juice'.\n");
    save_model(model_path, &m);
    return 0;
}

/* ================================================================ */
/* juice: shape + concentration line per juice                      */
/* ================================================================ */
static int fit_juice(model_t *m, const char *name) {
    double x[MAX_ROWS], y[MAX_ROWS];
    float shape_sum[N_A] = {0};
    int n = 0, ns = 0;
    double cmin = 1e9, cmax = -1e9;
    for (int i = 0; i < n_rows; i++) {
        row_t *r = &rows[i];
        if (r->type != 1 || !r->has_A || strcmp(r->label, name) || !isfinite(r->known_conc)) continue;
        float A[N_A], sh[N_A];
        spectra_correct(r->A_raw, m->a1, m->a0, A);
        float s = spectra_normalise(A, sh);
        x[n] = r->known_conc; y[n] = s; n++;
        if (r->known_conc < cmin) cmin = r->known_conc;
        if (r->known_conc > cmax) cmax = r->known_conc;
        if (r->known_conc > 0) { for (int k = 0; k < N_A; k++) shape_sum[k] += sh[k]; ns++; }
    }
    fit_t F = linfit(x, y, n);
    printf("\n%s: %d reading(s)\n", name, n);
    if (n < 3 || !ns || !(F.m > 0)) { printf("  need >= 3 readings at >= 2 concentrations incl. one > 0; skipped\n"); return 0; }
    double unc = F.loo / F.m;
    printf("  s = %.5f * conc + %.4f    R2 %.4f    LOO concentration error +/- %.2f %%\n", F.m, F.b, F.r2, unc);

    int j = find_juice(m, name);
    if (j < 0) {
        if (m->n_juice >= MAX_JUICES) { printf("  model full (%d juices)\n", MAX_JUICES); return 0; }
        j = m->n_juice++;
        snprintf(juice_names[j], 16, "%s", name);
    }
    juice_ref_t *jr = &m->juice[j];
    jr->name = juice_names[j];
    jr->slope = (float)F.m; jr->intercept = (float)F.b;
    jr->cmin = (float)cmin; jr->cmax = (float)cmax; jr->conc_unc = (float)unc;
    for (int k = 0; k < N_A; k++) jr->shape[k] = shape_sum[k] / ns;
    printf("  shape:");
    for (int k = 0; k < N_A; k++) printf(" %s %.3f", CH[k].name, jr->shape[k]);
    printf("\n");
    return 1;
}

/* s_min from water readings (conc 0), score_max from the spread of every
 * juice's own readings, then a classification table.                      */
static void set_limits_and_check(model_t *m) {
    double ws = 0, ws2 = 0; int wn = 0;
    float own_max = 0;
    for (int i = 0; i < n_rows; i++) {
        row_t *r = &rows[i];
        if (r->type != 1 || !r->has_A || find_juice(m, r->label) < 0 || !isfinite(r->known_conc)) continue;
        float A[N_A], sh[N_A];
        spectra_correct(r->A_raw, m->a1, m->a0, A);
        float s = spectra_normalise(A, sh);
        if (r->known_conc == 0) { ws += s; ws2 += s * s; wn++; continue; }
        float sc = classifier_score(sh, m->juice[find_juice(m, r->label)].shape);
        if (sc > own_max) own_max = sc;
    }
    if (wn >= 2) {
        double sd = sqrt(fmax(0, ws2 / wn - (ws / wn) * (ws / wn)));
        m->s_min = (float)fmax(0.01, fabs(ws / wn) + 3 * sd);
    }
    if (own_max > 0) m->score_max = 2.0f * own_max;
    printf("\nlimits: s_min = %.4f (water mean + 3 SD), score_max = %.4f (2 x worst own-juice score)\n", m->s_min, m->score_max);

    if (m->n_juice < 2) return;
    printf("\nIdentification check, readings with conc > 0 (rows = true juice):\n%-12s", "");
    for (int j = 0; j < m->n_juice; j++) printf(" %9.9s", m->juice[j].name);
    printf("  unknown  too_dilute\n");
    for (int t = 0; t < m->n_juice; t++) {
        int cnt[MAX_JUICES + 2] = {0};
        for (int i = 0; i < n_rows; i++) {
            row_t *r = &rows[i];
            if (r->type != 1 || !r->has_A || strcmp(r->label, m->juice[t].name) || !(r->known_conc > 0)) continue;
            float A[N_A], sh[N_A];
            spectra_correct(r->A_raw, m->a1, m->a0, A);
            float s = spectra_normalise(A, sh);
            if (s < m->s_min) { cnt[m->n_juice + 1]++; continue; }
            match_t mt = classifier_match(m, sh);
            cnt[mt.juice < 0 || mt.score > m->score_max ? m->n_juice : mt.juice]++;
        }
        printf("%-12.12s", m->juice[t].name);
        for (int j = 0; j < m->n_juice + 2; j++) printf(" %9d", cnt[j]);
        printf("\n");
    }
    printf("(same readings built the model, so this is optimistic: test fresh samples for the report)\n");
}

static int cmd_juice(const char *model_path, int nl, char **logs, const char *only) {
    model_t m;
    load_model(model_path, &m);
    if (!m.calibrated) printf("note: no reference calibration yet (a1=1, a0=0). Fine to start; run 'ref' later and refit.\n");
    for (int i = 0; i < nl; i++) read_log(logs[i]);
    compute_absorbance();
    char seen[MAX_ROWS > 64 ? 64 : MAX_ROWS][16];
    int ns = 0, fitted = 0;
    for (int i = 0; i < n_rows; i++) {
        row_t *r = &rows[i];
        if (r->type != 1 || !r->label[0] || !isfinite(r->known_conc)) continue;
        if (only && strcmp(only, r->label)) continue;
        int dup = 0;
        for (int j = 0; j < ns; j++) if (!strcmp(seen[j], r->label)) dup = 1;
        if (!dup && ns < 64) snprintf(seen[ns++], 16, "%s", r->label);
    }
    if (!ns) { fprintf(stderr, "no labelled SAMPLE rows with a concentration found\n"); return 1; }
    for (int j = 0; j < ns; j++) fitted += fit_juice(&m, seen[j]);
    if (!fitted) return 1;
    set_limits_and_check(&m);
    save_model(model_path, &m);
    return 0;
}

static int cmd_remove(const char *model_path, const char *name) {
    model_t m;
    load_model(model_path, &m);
    int j = find_juice(&m, name);
    if (j < 0) { fprintf(stderr, "%s is not in the model\n", name); return 1; }
    for (; j + 1 < m.n_juice; j++) { m.juice[j] = m.juice[j + 1]; memcpy(juice_names[j], juice_names[j + 1], 16); m.juice[j].name = juice_names[j]; }
    m.n_juice--;
    save_model(model_path, &m);
    return 0;
}

static void usage(void) {
    fprintf(stderr, "usage:\n"
        "  calib_fit ref    model.txt reference.csv log.csv... [-o calibration.h]\n"
        "  calib_fit juice  model.txt log.csv... [--only NAME] [-o calibration.h]\n"
        "  calib_fit remove model.txt NAME\n"
        "  calib_fit show   model.txt\n");
    exit(2);
}

int main(int argc, char **argv) {
    if (argc < 3) usage();
    const char *cmd = argv[1], *model = argv[2], *only = NULL;
    char *args[64];
    int na = 0;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--only") && i + 1 < argc) only = argv[++i];
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) header_path = argv[++i];
        else if (na < 64) args[na++] = argv[i];
    }
    if (!strcmp(cmd, "ref") && na >= 2) return cmd_ref(model, args[0], na - 1, args + 1);
    if (!strcmp(cmd, "juice") && na >= 1) return cmd_juice(model, na, args, only);
    if (!strcmp(cmd, "remove") && na == 1) return cmd_remove(model, args[0]);
    if (!strcmp(cmd, "show")) { model_t m; load_model(model, &m); write_model_text(stdout, &m); return 0; }
    usage();
    return 0;
}
