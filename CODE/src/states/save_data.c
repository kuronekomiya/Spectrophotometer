/*
 * STATE_SAVE_DATA - append one row (raw + dark counts, settings, result) to the
 * flash log after every sample, and the same row to LOG.CSV on the SD card
 * (blanks go to the SD card from get_measurement). A failed save never
 * discards the result: it is still reported, with the NOT_SAVED (flash) or
 * SD_UNAVAILABLE ("SD: not saved" on the screen) warning.
 */
#include "states.h"
#include "analysis/identify.h"
#include "storage/logbook.h"
#include "storage/sd_log.h"
#include "config.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "pico/stdlib.h"

void fill_row(const ctx_t *c, log_row_t *row, row_type_t type) {
    memset(row, 0, sizeof *row);
    row->id = c->last_id + 1;
    row->time_ms = to_ms_since_boot(get_absolute_time());
    row->type = (uint8_t)type;
    row->gain = c->meas.gain;
    row->atime = c->meas.atime;
    row->astep = c->meas.astep;
    snprintf(row->label, sizeof row->label, "%s", c->meas.label);
    row->known_conc = c->meas.known_conc;
    row->conc = row->confidence = row->s = NAN;
    memcpy(row->dark, c->meas.dark, sizeof row->dark);
    memcpy(row->raw, c->meas.raw, sizeof row->raw);
    row->warnings = c->warnings;
    if (type == ROW_SAMPLE && c->have_result) {
        const result_t *r = &c->result;
        row->s = r->s;
        row->conc = r->match.conc_pct;
        row->confidence = r->match.confidence;
        if (r->unknown)
            strncpy(row->juice, "UNKNOWN", sizeof row->juice - 1);
        else if (r->match.juice >= 0)
            strncpy(row->juice, identify_name(r->match.juice), sizeof row->juice - 1);
    }
}

state_t state_save_data(ctx_t *c) {
    log_row_t row;
    fill_row(c, &row, ROW_SAMPLE);       /* blanks are stored in get_measurement and go straight to idle */
    if (logbook_append(&row)) {
        c->log_count++;
        c->last_id = row.id;
    } else {
        c->warnings |= WARN_NOT_SAVED;
    }
    if (!sd_log_append(&row)) c->warnings |= WARN_SD_UNAVAILABLE;
    c->retries = 0;                       /* a full measurement worked */
    c->event = EVT_RESULT;
    return STATE_UPDATE_USER;
}
