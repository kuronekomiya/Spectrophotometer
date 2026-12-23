#include "identify.h"
#include "juice_model.h"
#include <math.h>
#include <string.h>

_Static_assert(JM_N_A == N_A, "juice_model.h and channels.h must use the same channels");

/* The 95 % confidence interval of these calibration slopes includes zero
 * (Calibration_data/model_v2/outputs/calibration_uncertainty.csv). */
static const char *const CONC_UNRELIABLE[] = {"pineapple", "apple"};

const char *identify_name(int juice) {
    return juice >= 0 && juice < JM_N_JUICE ? JM_NAMES[juice] : NULL;
}

int identify_n_juice(void) { return JM_N_JUICE; }

match_t identify_none(void) {
    return (match_t){ .juice = -1, .confidence = NAN, .conc_pct = NAN };
}

/* 1 - best/second-best distance between the reading's shape and the juices' mean shapes
 * (same shape and distance as jm_classify). */
static float shape_margin(const float A[N_A]) {
    float mean = 0;
    for (int k = 0; k < JM_CLF_NCH; k++) mean += A[JM_CLF_CH[k]];
    mean /= JM_CLF_NCH;
    if (fabsf(mean) < 1e-4f) mean = 1e-4f;

    float best = INFINITY, second = INFINITY;
    for (int j = 0; j < JM_N_JUICE; j++) {
        float d = 0;
        for (int k = 0; k < JM_CLF_NCH; k++) {
            float e = A[JM_CLF_CH[k]] / mean - JM_CENTROID[j][k];
            d += e * e;
        }
        if (d < best) { second = best; best = d; }
        else if (d < second) second = d;
    }
    return second > 0 ? 1.0f - best / second : 0.0f;
}

match_t identify(const float A[N_A]) {
    match_t m = identify_none();
    int juice = jm_classify(A);
    if (juice < 0) { m.too_dilute = true; return m; }
    m.juice = juice;
    m.confidence = shape_margin(A);
    m.conc_pct = jm_concentration(A, juice);
    for (unsigned i = 0; i < sizeof CONC_UNRELIABLE / sizeof CONC_UNRELIABLE[0]; i++)
        if (!strcmp(JM_NAMES[juice], CONC_UNRELIABLE[i])) m.conc_unreliable = true;
    return m;
}
