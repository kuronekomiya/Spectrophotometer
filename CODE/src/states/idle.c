/*
 * STATE_IDLE - follows docs/diagrams/tikz/state_idle.tex.
 * Entered from STATE_UPDATE_USER. lamp_off() (fail-safe on entry), then
 * io_poll(&cmd): Blank / Sample push-buttons or the USB serial line.
 *   CMD_BLANK       meas_type = MEAS_BLANK            -> STATE_GET_MEASUREMENT
 *   CMD_SAMPLE      valid blank stored?  N -> ERR_NO_BLANK (STATE_ERROR)
 *                   Y: meas_type = MEAS_SAMPLE         -> STATE_GET_MEASUREMENT
 *   CMD_STATUS      status_requested = true            -> STATE_UPDATE_USER
 *   CMD_HW_TEST     hw_test_run(): wiring check, lamp off afterwards, keep polling
 *   CMD_CALIBRATE   calibrate_start()                  -> STATE_CALIBRATE
 *   CMD_RESET       both buttons held 2 s (or RESET): clear fault -> STATE_INIT
 *   (also LOG / ERASE_LOG for the flash log, kept from v1)
 *   no command, or not recognised: keep polling
 */
#include "states.h"
#include "config.h"
#include "pico/stdlib.h"
#include "io/user_io.h"
#include "drivers/lamp.h"
#include "storage/logbook.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

/* reset gesture: tell the user, wait for the buttons to be let go, then start again at init */
state_t reset_to_init(ctx_t *c) {
    lamp_off();
    printf("# RESET: back to the start-up check\n");
    screen_t s;
    screen_clear(&s);
    screen_line(&s, 0, COL_WARN, "RESET");
    screen_line(&s, 2, COL_TEXT, "Let go of the");
    screen_line(&s, 3, COL_TEXT, "buttons.");
    screen_line(&s, 5, COL_TEXT, "Restarting...");
    io_screen(&s);
    for (int i = 0; i < 500 && (BTN_DOWN(BTN_BLANK_PIN) || BTN_DOWN(BTN_SAMPLE_PIN)); i++) sleep_ms(10);
    sleep_ms(300);
    c->fault = false;
    c->retries = 0;
    c->error = ERR_NONE;
    return STATE_INIT;
}

state_t state_idle(ctx_t *c) {
    lamp_off();
    command_t cmd;
    if (!io_poll(&cmd)) return STATE_IDLE;

    switch (cmd.kind) {
    case CMD_BLANK:
    case CMD_SAMPLE:
        if (c->fault) return fail(c, c->last_error);
        if (cmd.kind == CMD_SAMPLE && !c->blank.valid) return fail(c, ERR_NO_BLANK);
        memset(&c->meas, 0, sizeof c->meas);
        c->meas.type = cmd.kind == CMD_BLANK ? MEAS_BLANK : MEAS_SAMPLE;
        snprintf(c->meas.label, LABEL_LEN, "%s", cmd.label);
        c->meas.known_conc = cmd.conc;
        return STATE_GET_MEASUREMENT;
    case CMD_STATUS:
        c->status_requested = true;
        return STATE_UPDATE_USER;
    case CMD_HW_TEST:
        hw_test_run(c);              /* prints its own HWTEST line; lamp off after */
        return STATE_IDLE;
    case CMD_CALIBRATE:
        if (c->fault) return fail(c, c->last_error);
        calibrate_start(c, cmd.arg);
        return STATE_CALIBRATE;
    case CMD_RESET:
        return reset_to_init(c);
    case CMD_LOG:
        logbook_dump_csv();
        return STATE_IDLE;
    case CMD_ERASE_LOG:
        logbook_erase();
        c->log_count = 0;
        c->status_requested = true;
        return STATE_UPDATE_USER;
    default:                         /* not recognised: keep polling */
        printf("# commands: BLANK, SAMPLE [label [conc]], STATUS, HWTEST, CALIBRATE [n], LOG, ERASE_LOG, RESET\n");
        return STATE_IDLE;
    }
}
