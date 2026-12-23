/*
 * user_io.h - the only connection between the states and the user.
 *   idle        calls io_poll()   -> next command from ANY enabled input
 *   update_user calls io_notify() -> payload to EVERY enabled output
 * Each backend (USB, LED, buttons, colour screen) formats the same payload
 * its own way; backends are switched on in config.h.
 * States that need to show something that is not a payload (start-up check,
 * calibration prompts) build a screen_t and call io_screen().
 */
#ifndef USER_IO_H
#define USER_IO_H

#include <stdbool.h>
#include <stdint.h>
#include "ctx.h"

typedef enum { CMD_NONE, CMD_BLANK, CMD_SAMPLE, CMD_STATUS, CMD_LOG, CMD_ERASE_LOG, CMD_HW_TEST,
               CMD_CALIBRATE, CMD_ABORT, CMD_RESET, CMD_BAD } cmd_kind_t;

typedef struct {
    cmd_kind_t kind;
    char  label[LABEL_LEN];   /* SAMPLE only: calibration tag */
    float conc;               /* SAMPLE only: known % v/v, NAN if not given */
    int   arg;                /* CALIBRATE only: sample number to start from (1 = first) */
} command_t;

/* One plain data record per message: data only, no wording or format. */
typedef struct {
    event_t  event;
    uint32_t id, time_ms, warnings;
    /* RESULT */
    bool     is_calibration;
    const char *label;
    float    known_conc;
    const char *juice;        /* NULL = not identified, "UNKNOWN" = no match */
    const char *best_guess;   /* UNKNOWN only: nearest juice */
    float    conc_pct, confidence, s;
    const float *A;           /* N_A absorbances */
    /* RESULT and BLANK_OK: the full reading, for the PC data logger */
    const float *raw, *dark;  /* N_RAW averaged counts, lamp on / lamp off (NULL = not sent) */
    uint8_t  gain_code, atime;
    uint16_t astep;
    /* BLANK_OK */
    uint8_t  gain;
    uint32_t weak_mask;
    /* ERROR */
    error_code_t code;
    const char *state;
    int      retries;
    bool     fault;
    /* STATUS */
    bool     has_blank;
    uint32_t blank_age_s, log_count, free_rows;
    bool     calibrated;
    bool     sd_ok;
    const char *sd_text;      /* sd_status_text(): "OK", "no card", ... */
    int      n_juice;
} payload_t;

/* one full screen: 8 lines of 16 characters, each with its own colour */
#define SCREEN_LINES 8
#define SCREEN_CHARS 16
typedef struct {
    char     line[SCREEN_LINES][SCREEN_CHARS + 1];
    uint16_t colour[SCREEN_LINES];
} screen_t;

/* colours (RGB565): same values as drivers/ssd1331.h */
#define COL_TEXT   0xFFFF   /* white  */
#define COL_TITLE  0x07FF   /* cyan   */
#define COL_OK     0x07E0   /* green  */
#define COL_WARN   0xFFE0   /* yellow */
#define COL_ERROR  0xF800   /* red    */

typedef struct {
    const char *name;
    void (*init)(void);
    bool (*poll)(command_t *cmd);          /* NULL for output-only backends */
    void (*notify)(const payload_t *p);    /* NULL for input-only backends  */
} io_backend_t;

void io_init(void);
bool io_poll(command_t *cmd);
void io_notify(const payload_t *p);

/* screen helpers (io_display.c). io_screen() draws on the OLED (if enabled)
 * and echoes each line over USB as "#OLEDn text". */
void screen_clear(screen_t *s);
void screen_line(screen_t *s, int row, uint16_t colour, const char *fmt, ...)
     __attribute__((format(printf, 4, 5)));
int  screen_wrap(screen_t *s, int row, int last_row, uint16_t colour, const char *text);  /* next free row */
void io_screen(const screen_t *s);
void io_screen_test(void);    /* colour bars + "Screen test": proves the screen works */

/* backends (io_*.c) */
extern const io_backend_t IO_USB, IO_LED, IO_BUTTONS, IO_DISPLAY;

#endif
