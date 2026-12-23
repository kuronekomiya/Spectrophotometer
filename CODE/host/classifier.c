#include "classifier.h"
#include <math.h>

float classifier_score(const float a[N_A], const float b[N_A]) {
    float d = 0;
    for (int k = 0; k < N_A; k++) { float e = a[k] - b[k]; d += e * e; }
    return d;
}

match_t classifier_match(const model_t *m, const float shape[N_A]) {
    match_t r = { -1, INFINITY, 0, NAN, 0 };
    float second = INFINITY;
    for (int j = 0; j < m->n_juice; j++) {
        float sc = classifier_score(shape, m->juice[j].shape);
        if (sc < r.score) { second = r.score; r.score = sc; r.juice = j; }
        else if (sc < second) second = sc;
    }
    if (r.juice < 0) return r;
    r.confidence = isfinite(second) && second > 0 ? 1.0f - r.score / second : 1.0f;
    return r;
}

float classifier_concentration(const model_t *m, int juice, float s) {
    if (juice < 0 || m->juice[juice].slope == 0) return NAN;
    return (s - m->juice[juice].intercept) / m->juice[juice].slope;
}
