/*
 * cal_plan.h - WHAT the calibration run measures, in order. Edit here only.
 *
 * Run order (states/calibrate.c):
 *   1. gain:   water in, auto-gain, gain then LOCKED for the whole run
 *   2. for each juice below (5 juices x 5 dilutions):
 *        water blank (CAL_BLANK_INSERTIONS insertions)
 *        each dilution in CAL_LEVELS (most concentrated first, the order the
 *        serial dilution is made in), CAL_INSERTIONS insertions each
 *   3. final water blank (drift check over the whole run)
 * Every insertion = dark (lamp off, CAL_N_READINGS readings) then lit
 * (lamp on, CAL_N_READINGS readings, lamp off). Settings: config.h.
 */
#ifndef CAL_PLAN_H
#define CAL_PLAN_H

static const char *const CAL_SAMPLES[] = {
    "cranberry", "pineapple", "apple", "orange", "blackcurrant",   /* 5 juices */
};
#define CAL_N_SAMPLES ((int)(sizeof CAL_SAMPLES / sizeof CAL_SAMPLES[0]))

/* % v/v of the juice in water: serial 1:2 dilution, 3 mL each
 * (1.5 mL of the previous level + 1.5 mL water). Most concentrated first. */
static const float CAL_LEVELS[] = { 100.0f, 50.0f, 25.0f, 12.5f, 6.25f };
#define CAL_VOLUME_ML 3.0f
#define CAL_N_LEVELS ((int)(sizeof CAL_LEVELS / sizeof CAL_LEVELS[0]))

#endif
