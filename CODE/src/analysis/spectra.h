/*
 * spectra.h - pure maths on spectra. No hardware: builds on the Pico and in
 * host/calib_fit, so the device and the PC compute absorbance identically.
 */
#ifndef SPECTRA_H
#define SPECTRA_H

#include <stdbool.h>
#include "channels.h"

/* 18 raw SMUX values -> 13 channel values (VIS = mean of its six slots). */
void  spectra_select(const float raw[N_RAW], float out[N_A]);

/* net = raw - dark, negatives set to 0. */
void  spectra_net(const float raw[N_A], const float dark[N_A], float net[N_A]);

/* A = -log10(S_net / R_net), T clamped to [t_min, inf). Returns true if any
 * channel was clamped (sample too dark there).                              */
bool  spectra_absorbance(const float s_net[N_A], const float r_net[N_A], float t_min, float A[N_A]);

/* s = sum(A). */
float spectra_sum(const float A[N_A]);

/* Instrument correction from the reference spectrophotometer: a1*A + a0. */
void  spectra_correct(const float A[N_A], const float a1[N_A], const float a0[N_A], float out[N_A]);

/* s = sum(A); shape = A / s (sums to 1). Returns s. */
float spectra_normalise(const float A[N_A], float shape[N_A]);

#endif
