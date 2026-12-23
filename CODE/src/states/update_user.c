/*
 * update_user - the only state that talks to the user.
 *  pick_event    ERROR first (never hidden behind an old result), then
 *                BLANK_OK / RESULT / READY, then STATUS
 *  build_payload one plain data record, no wording or formatting
 *  io_notify     every enabled output formats it its own way
 *  clear         reset the per-message fields, back to idle
 */
#include "states.h"
#include "analysis/identify.h"
#include "io/user_io.h"
#include "storage/logbook.h"
#include "storage/sd_log.h"
#include <string.h>
#include "pico/stdlib.h"

static event_t pick_event(const ctx_t *c) {
    if (c->error != ERR_NONE) return EVT_ERROR;
    if (c->event != EVT_NONE) return c->event;
    if (c->status_requested) return EVT_STATUS;
    return EVT_READY;
}

static void build_payload(const ctx_t *c, event_t ev, payload_t *p) {
    memset(p, 0, sizeof *p);
    p->event = ev;
    p->id = c->last_id;
    p->time_ms = to_ms_since_boot(get_absolute_time());
    p->warnings = c->warnings;
    if (ev == EVT_RESULT || ev == MSG_BLANK_STORED) {   /* the reading itself, for the PC logger */
        p->raw = c->meas.raw;
        p->dark = c->meas.dark;
        p->gain_code = c->meas.gain;
        p->atime = c->meas.atime;
        p->astep = c->meas.astep;
    }
    switch (ev) {
    case EVT_RESULT: {
        const result_t *r = &c->result;
        p->is_calibration = r->is_calibration;
        p->label = c->meas.label;
        p->known_conc = c->meas.known_conc;
        p->juice = r->unknown ? "UNKNOWN" : identify_name(r->match.juice);
        p->best_guess = r->unknown ? identify_name(r->match.juice) : NULL;
        p->conc_pct = r->match.conc_pct;
        p->confidence = r->match.confidence;
        p->s = r->s;
        p->A = r->A;
        break;
    }
    case MSG_BLANK_STORED:
        p->gain = c->blank.gain;
        p->weak_mask = c->blank.weak_mask;
        break;
    case EVT_ERROR:
        p->code = c->error;
        p->state = state_name(c->error_state);
        p->retries = c->retries;
        p->fault = c->fault;
        break;
    default:                                 /* READY, STATUS */
        p->has_blank = c->blank.valid;
        p->blank_age_s = c->blank.valid ? (p->time_ms - c->blank.time_ms) / 1000 : 0;
        p->log_count = c->log_count;
        p->free_rows = logbook_free_rows();
        p->calibrated = identify_n_juice() > 0;
        p->n_juice = identify_n_juice();
        p->sd_ok = sd_log_ok();
        p->sd_text = sd_status_text(sd_status());
        break;
    }
}

/* send one message straight away, from any state (io_notify(MSG_...) in the diagrams) */
void notify_now(ctx_t *c, event_t ev) {
    payload_t p;
    build_payload(c, ev, &p);
    io_notify(&p);
}

state_t state_update_user(ctx_t *c) {
    payload_t p;
    event_t ev = pick_event(c);
    build_payload(c, ev, &p);
    io_notify(&p);

    c->event = EVT_NONE;
    c->error = ERR_NONE;
    c->status_requested = false;
    c->warnings = 0;
    c->have_result = false;
    return STATE_IDLE;
}
