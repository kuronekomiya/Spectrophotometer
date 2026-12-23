/*
 * channels.h - the AS7343 channels used for absorbance (shared with host/).
 *
 * The sensor's 14 channels are 11 narrow spectral channels, a clear (VIS)
 * channel, NIR and flicker (FD). All 13 light channels are used; none are
 * dropped. The flicker channel only measures mains flicker frequency and is
 * not read in the 18-value auto-SMUX cycle, so it carries no absorbance.
 * VIS is read once per SMUX cycle (6 values); their mean is used.
 *
 * Peak / FWHM: DS001046 v6-00 Fig. 7 (VIS = broadband, nominal values).
 * smux = position in the 18-value read-out (cycle 1: FZ FY FXL NIR VIS VIS,
 * cycle 2: F2 F3 F4 F6 VIS VIS, cycle 3: F1 F7 F8 F5 VIS VIS).
 */
#ifndef CHANNELS_H
#define CHANNELS_H

#define N_RAW 18
#define N_A   13      /* absorbance channels */
#define CH_VIS 12     /* index of the clear channel in CH[] */

typedef struct {
    const char *name;
    float peak_nm, fwhm_nm;
    int   smux;       /* -1 for VIS (mean of the six VIS slots) */
} channel_t;

static const channel_t CH[N_A] = {
    {"F1",  405,  30, 12}, {"F2",  425,  22,  6}, {"FZ",  450,  55,  0},
    {"F3",  475,  30,  7}, {"F4",  515,  40,  8}, {"F5",  550,  35, 15},
    {"FY",  555, 100,  1}, {"FXL", 600,  80,  2}, {"F6",  640,  50,  9},
    {"F7",  690,  55, 13}, {"F8",  745,  60, 14}, {"NIR", 855,  54,  3},
    {"VIS", 550, 300, -1},
};

static const int VIS_SLOTS[6] = {4, 5, 10, 11, 16, 17};

#endif
