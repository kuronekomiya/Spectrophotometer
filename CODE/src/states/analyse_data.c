/*
 * STATE_ANALYSE_DATA - follows docs/diagrams/tikz/state_analyse_data_model_v2.tex.
 * Entry from STATE_GET_MEASUREMENT with a SAMPLE, meas.net[18].
 *  SELECT CHANNELS   18 SMUX values -> 13 channels (VIS = mean of 6 slots)
 *  TRANSMITTANCE     T_k = S_k / R_k, clamped T_k >= 1e-3 -> WARN_TOO_DARK
 *  ABSORBANCE        A_k = -log10 T_k
 *  calibration reading?   Y (label set) -> keep for fitting
 *  IDENTIFY          analysis/identify.c, model in analysis/juice_model.h:
 *    strong enough?    mean A of the 11 visible channels, N -> WARN_TOO_DILUTE, absorbance only
 *    NEAREST SHAPE     405-550 nm channels / their mean, closest mean juice shape
 *    CONFIDENCE        1 - best/second-best distance
 *    CONCENTRATION     least-squares fit of the juice's spectrum plus a flat offset
 *  confidence >= CONF_MIN?  N -> juice UNKNOWN (WARN_UNKNOWN: best guess reported, no
 *                    concentration). Off by default (CONF_MIN 0), see config.h.
 *  in calibrated range?     N -> WARN_OUT_OF_RANGE
 *  juice can be quantified? N -> WARN_CONC_UNRELIABLE (pineapple, apple)
 *  STORE RESULT      -> STATE_SAVE_DATA
 */
#include "states.h"
#include "config.h"
#include "analysis/identify.h"
#include "analysis/spectra.h"
#include <math.h>
#include <string.h>

state_t state_analyse_data(ctx_t *c) {
    float net[N_A];
    spectra_select(c->meas.net, net);

    result_t *r = &c->result;
    memset(r, 0, sizeof *r);
    r->match = identify_none();
    if (spectra_absorbance(net, c->blank.r_net, T_MIN, r->A)) c->warnings |= WARN_TOO_DARK;
    r->s = spectra_sum(r->A);
    c->have_result = true;

    if (c->meas.label[0]) { r->is_calibration = true; return STATE_SAVE_DATA; }   /* keep for fitting */

    r->match = identify(r->A);
    if (r->match.too_dilute) { c->warnings |= WARN_TOO_DILUTE; return STATE_SAVE_DATA; }

    if (r->match.confidence < CONF_MIN) {
        c->warnings |= WARN_UNKNOWN;          /* juice = UNKNOWN: best guess kept in match, no concentration */
        r->unknown = true;
        r->match.conc_pct = NAN;
        return STATE_SAVE_DATA;
    }

    if (r->match.conc_pct < CONC_CAL_MIN || r->match.conc_pct > CONC_CAL_MAX) c->warnings |= WARN_OUT_OF_RANGE;
    if (r->match.conc_unreliable) c->warnings |= WARN_CONC_UNRELIABLE;
    return STATE_SAVE_DATA;
}
