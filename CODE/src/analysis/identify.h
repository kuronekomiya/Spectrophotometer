/*
 * identify.h - absorbance spectrum -> juice, confidence and concentration,
 * using the calibrated model in juice_model.h / juice_model.c.
 *
 * Those two files are exported by Calibration_data/model_v2/
 * juice_model_comparison.ipynb. After a new calibration, re-run the notebook,
 * copy both files here, rebuild and re-flash. Nothing else needs to change.
 * Pure C, no hardware: tests/host/test_model.c runs the same code on a laptop.
 */
#ifndef IDENTIFY_H
#define IDENTIFY_H

#include <stdbool.h>
#include "channels.h"

typedef struct {
    int   juice;            /* index for identify_name(), -1 = none */
    bool  too_dilute;       /* mean visible absorbance below the model's limit: nothing identified */
    float confidence;       /* 0..1: 1 - best/second-best shape distance. A margin between the two
                             * closest juices, NOT the probability that the answer is right */
    float conc_pct;         /* % v/v, NAN = none */
    bool  conc_unreliable;  /* this juice's calibration slope is not distinguishable from zero */
} match_t;

/* No juice: the value a result starts from. */
match_t identify_none(void);

/* A = the 13 absorbances in channels.h order, without any correction (as the model was fitted). */
match_t identify(const float A[N_A]);

const char *identify_name(int juice);   /* NULL if juice is not a valid index */
int         identify_n_juice(void);

/* Range of the calibration dilutions, % v/v. */
#define CONC_CAL_MIN   6.25f
#define CONC_CAL_MAX 100.0f

#endif
