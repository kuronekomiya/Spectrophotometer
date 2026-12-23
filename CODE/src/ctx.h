/*
 * ctx.h - everything the states share. One instance lives in main.c and is
 * passed to every state; states communicate only through it.
 */
#ifndef CTX_H
#define CTX_H

#include <stdbool.h>
#include <stdint.h>
#include "drivers/as7343.h"
#include "analysis/channels.h"
#include "analysis/identify.h"
#include "messages.h"

typedef enum {
    STATE_INIT, STATE_IDLE, STATE_GET_MEASUREMENT, STATE_ANALYSE_DATA,
    STATE_SAVE_DATA, STATE_UPDATE_USER, STATE_ERROR, STATE_CALIBRATE, STATE_FAULT
} state_t;

typedef enum { MEAS_NONE, MEAS_BLANK, MEAS_SAMPLE } meas_type_t;

/* EVT_*: reported through STATE_UPDATE_USER.  MSG_*: sent straight from a
 * state with io_notify() (state diagrams: io_notify(MSG_STRAY_LIGHT) etc.). */
typedef enum { EVT_NONE, EVT_READY, MSG_BLANK_STORED, EVT_RESULT, EVT_STATUS, EVT_ERROR, EVT_LOG,
               MSG_STRAY_LIGHT } event_t;

#define LABEL_LEN 16
#define WARN_NOT_SAVED   0x01
#define WARN_WEAK_CH     0x02   /* some blank channels weak: kept, but noisy */
#define WARN_TOO_DARK     0x04   /* sample too dark in some channels (T clamped) */
#define WARN_OUT_OF_RANGE   0x08   /* concentration outside calibrated range */
#define WARN_SD_UNAVAILABLE       0x20   /* row kept in flash, but not written to the SD card */
#define WARN_STRAY_LIGHT  0x40   /* init self-test: room light reaches the sensor (no lid yet) */
#define WARN_LOG_CORRUPT  0x80   /* init: flash log damaged; measurements continue, ERASE_LOG clears */
#define WARN_TOO_DILUTE   0x100  /* mean A below the model limit: absorbance only, no identification */
#define WARN_UNKNOWN      0x200  /* juice = UNKNOWN: best guess reported, no concentration */
#define WARN_CONC_UNRELIABLE 0x400  /* concentration of this juice is only a rough guide (pineapple, apple) */

typedef struct {
    meas_type_t type;
    char  label[LABEL_LEN];      /* "" = normal sample; else calibration tag (id or juice) */
    float known_conc;            /* % v/v for juice calibration, NAN otherwise */
    float raw[N_RAW], dark[N_RAW], net[N_RAW];   /* net = raw - dark (get_measurement) */
    uint8_t gain;
    uint8_t atime;
    uint16_t astep;
} measurement_t;

typedef struct {
    bool  valid;
    float r_net[N_A];            /* blank minus its dark */
    uint32_t weak_mask;          /* bit k = channel k weak (still used) */
    uint8_t gain;
    uint32_t log_id;
    uint32_t time_ms;
} blank_t;

typedef struct {
    float A[N_A];                /* absorbance against the blank */
    float s;                     /* sum of A */
    match_t match;               /* juice, confidence, conc (analysis/identify.h) */
    bool  is_calibration;        /* labelled reading: classify skipped */
    bool  unknown;               /* juice = UNKNOWN (match.juice = best guess) */
} result_t;

/* calibration run (states/calibrate.c): position in the fixed plan of cal_plan.h */
typedef struct {
    bool     active;
    bool     prompted;           /* prompt for step `pos` printed, waiting for Sample/NEXT */
    int      pos;                /* next step to measure (0 = gain on water) */
    int      resume_pos;         /* step after the gain step (CALIBRATE n starts at sample n) */
    int      last_pos;           /* last step measured, -1 = none (REDO target) */
    int      attempt;            /* attempt number of step `pos` (1 = first, 2+ = redone) */
    uint32_t seq;                /* row counter for the whole run */
    uint8_t  gain;               /* locked gain code */
    bool     gain_locked;        /* gain step done: BLANK/SAMPLE use this gain too */
    bool     have_blank;
    float    blank_net[N_A];     /* latest water blank of the run (13 channels) */
    uint32_t start_ms;
} cal_t;

typedef struct ctx {
    state_t state;
    as7343_t sensor;

    /* idle -> get_measurement */
    measurement_t meas;
    /* analyse_data */
    blank_t  blank;
    result_t result;
    bool     have_result;
    /* save_data */
    uint32_t log_count, last_id;
    /* update_user */
    event_t  event;
    bool     status_requested, log_requested;
    uint32_t warnings;
    /* calibrate */
    cal_t    cal;
    /* error */
    error_code_t error;
    state_t  error_state;
    int      retries;
    error_code_t last_error;
    bool     fault;
} ctx_t;

#endif
