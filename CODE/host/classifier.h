/*
 * classifier.h - identify the juice from its spectral shape, then turn the
 * scale factor s = sum(A) into a concentration with that juice's line.
 * Pure C, shared with host/calib_fit.
 */
#ifndef CLASSIFIER_H
#define CLASSIFIER_H

#include "channels.h"

#define MAX_JUICES 8

typedef struct {
    const char *name;
    float shape[N_A];        /* mean normalised spectrum of the calibration dilutions */
    float slope, intercept;  /* s = slope * conc_pct + intercept */
    float cmin, cmax;        /* calibrated range, % v/v */
    float conc_unc;          /* +/- % v/v, leave-one-out error of the line */
} juice_ref_t;

typedef struct {
    int   calibrated;        /* 0 = no reference calibration yet (a1=1, a0=0) */
    int   gain_code;         /* gain the calibration was made at, -1 = any   */
    float a1[N_A], a0[N_A];  /* instrument correction vs reference           */
    float s_min;             /* below: TOO_DILUTE                             */
    float score_max;         /* best score above: UNKNOWN                     */
    int   n_juice;
    juice_ref_t juice[MAX_JUICES];
} model_t;

typedef struct {
    int   juice;             /* index, -1 = none */
    float score;             /* sum of squared shape differences to the best juice */
    float confidence;        /* 0..1: 1 - best/second-best score (1 if only one juice) */
    float conc_pct;
    float conc_unc;          /* +/- % v/v copied from the juice line */
} match_t;

/* Sum of squared differences between two normalised shapes. */
float classifier_score(const float a[N_A], const float b[N_A]);

/* Nearest mean shape; fills juice, score, confidence (not concentration). */
match_t classifier_match(const model_t *m, const float shape[N_A]);

/* conc = (s - intercept) / slope for the matched juice. */
float classifier_concentration(const model_t *m, int juice, float s);

#endif
