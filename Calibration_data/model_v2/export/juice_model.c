/* juice_model.c - inference for the generated juice_model.h. Plain C99, no dynamic memory. */
#include "juice_model.h"
#include <math.h>

static float mean_visible(const float A[JM_N_A]) {
    float s = 0.0f;
    for (int k = 0; k < 11; k++) s += A[k];
    return s / 11.0f;
}

int jm_classify(const float A[JM_N_A]) {
    if (mean_visible(A) < JM_MEAN_A_MIN) return JM_TOO_DILUTE;
    float a[JM_CLF_NCH], m = 0.0f;
    for (int k = 0; k < JM_CLF_NCH; k++) { a[k] = A[JM_CLF_CH[k]]; m += a[k]; }
    m /= (float)JM_CLF_NCH;
    if (fabsf(m) < 1e-4f) m = 1e-4f;
    float inv = 1.0f / m;
    int best = 0; float best_d = INFINITY;
    for (int j = 0; j < JM_N_JUICE; j++) {
        float d = 0.0f;
        for (int k = 0; k < JM_CLF_NCH; k++) {
            float e = a[k] * inv - JM_CENTROID[j][k];
            d += e * e;
        }
        if (d < best_d) { best_d = d; best = j; }
    }
    return best;
}

float jm_concentration(const float A[JM_N_A], int juice) {
    if (juice < 0 || juice >= JM_N_JUICE) return NAN;
    /* least squares A = c*K + b over the regression channels; c is the concentration */
    float sy = 0.0f, sxy = 0.0f;
    for (int k = 0; k < JM_REG_NCH; k++) {
        float a = A[JM_REG_CH[k]];
        sy += a; sxy += JM_TEMPLATE[juice][k] * a;
    }
    float c = ((float)JM_REG_NCH * sxy - JM_SX[juice] * sy) / JM_DET[juice];
    return c > 0.0f ? c : 0.0f;
}
