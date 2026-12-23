#include "spectra.h"
#include <math.h>

void spectra_select(const float raw[N_RAW], float out[N_A]) {
    for (int k = 0; k < N_A; k++) {
        if (CH[k].smux >= 0) { out[k] = raw[CH[k].smux]; continue; }
        float s = 0;
        for (int i = 0; i < 6; i++) s += raw[VIS_SLOTS[i]];
        out[k] = s / 6.0f;
    }
}

void spectra_net(const float raw[N_A], const float dark[N_A], float net[N_A]) {
    for (int k = 0; k < N_A; k++) {
        float v = raw[k] - dark[k];
        net[k] = v > 0 ? v : 0;
    }
}

bool spectra_absorbance(const float s_net[N_A], const float r_net[N_A], float t_min, float A[N_A]) {
    bool clamped = false;
    for (int k = 0; k < N_A; k++) {
        float T = r_net[k] > 0 ? s_net[k] / r_net[k] : t_min;
        if (T < t_min) { T = t_min; clamped = true; }
        A[k] = -log10f(T);
    }
    return clamped;
}

float spectra_sum(const float A[N_A]) {
    float s = 0;
    for (int k = 0; k < N_A; k++) s += A[k];
    return s;
}

void spectra_correct(const float A[N_A], const float a1[N_A], const float a0[N_A], float out[N_A]) {
    for (int k = 0; k < N_A; k++) out[k] = a1[k] * A[k] + a0[k];
}

float spectra_normalise(const float A[N_A], float shape[N_A]) {
    float s = 0;
    for (int k = 0; k < N_A; k++) s += A[k];
    for (int k = 0; k < N_A; k++) shape[k] = s != 0 ? A[k] / s : 0;
    return s;
}
