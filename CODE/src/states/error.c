/*
 * error - make safe, record, then recover.
 *  1. lamp off (direct GPIO) and stop the sensor, first, every time
 *  2. log an error row (with the raw data of the failed measurement, if any)
 *  3. user/sample/SD problem   -> update_user explains it on the screen -> idle
 *     hardware problem         -> shown on the screen ("Retry n of 3"), then
 *                                 restart through init, up to HW_RETRY_MAX
 *     retries used up          -> fault: shown on the screen, lamp stays off,
 *                                 BLANK and SAMPLE refused until power-cycled
 */
#include "states.h"
#include "config.h"
#include "drivers/lamp.h"
#include "storage/logbook.h"
#include "storage/sd_log.h"
#include <stdio.h>
#include "pico/stdlib.h"

void fill_row(const ctx_t *c, log_row_t *row, row_type_t type);   /* save_data.c */
void notify_now(ctx_t *c, event_t ev);                             /* update_user.c */

state_t state_error(ctx_t *c) {
    lamp_off();
    as7343_stop(&c->sensor);
    if (c->cal.active) {                     /* a calibration run cannot continue after an error */
        c->cal.active = false;
        sd_cal_close();                      /* rows so far stay in the CALnnnn.CSV file */
        printf("# CALIBRATION STOPPED by an error. Rows logged so far are kept.\n"
               "# Restart from a sample with: CALIBRATE <n>  (n = 1..5, the juice it stopped on)\n");
    }

    log_row_t row;
    fill_row(c, &row, ROW_ERROR);
    row.error_code = (uint16_t)c->error;
    if (c->error != ERR_FLASH && logbook_append(&row)) { c->log_count++; c->last_id = row.id; }
    bool sd_error = c->error >= ERR_SD_NO_CARD && c->error <= ERR_SD_WRITE;
    if (!sd_error) sd_log_append(&row);      /* best effort: error rows on the card too */

    c->last_error = c->error;
    if (msg_is_hardware(c->error) && !c->fault) {
        if (c->retries < HW_RETRY_MAX) {
            c->retries++;
            notify_now(c, EVT_ERROR);        /* on the screen now: init takes a few seconds */
            sleep_ms(1500);                  /* long enough to read it */
            c->blank.valid = false;          /* the sensor restarts: old blank is stale */
            c->error = ERR_NONE;
            return STATE_INIT;
        }
        c->fault = true;
    }
    return STATE_UPDATE_USER;
}

const char *state_name(state_t s) {
    static const char *N[] = {"init", "idle", "get_measurement", "analyse_data",
                              "save_data", "update_user", "error", "calibrate", "fault"};
    return s <= STATE_FAULT ? N[s] : "?";
}
