/*
 * states.h - one function per state. Each does its job using ctx, then
 * returns the next state. main.c only runs this loop.
 */
#ifndef STATES_H
#define STATES_H
#include "ctx.h"
state_t state_init(ctx_t *c);
state_t state_idle(ctx_t *c);
state_t state_get_measurement(ctx_t *c);
state_t state_analyse_data(ctx_t *c);
state_t state_save_data(ctx_t *c);
state_t state_update_user(ctx_t *c);
state_t state_error(ctx_t *c);
state_t state_calibrate(ctx_t *c);
void    calibrate_start(ctx_t *c, int first_sample);   /* calibrate.c: called from idle */
const char *state_name(state_t s);
state_t reset_to_init(ctx_t *c);  /* idle.c: reset gesture (both buttons held) */
void hw_test_run(ctx_t *c);        /* hw_test.c: HWTEST command */

/* shared helper: set the error and go to the error state */
static inline state_t fail(ctx_t *c, error_code_t e) {
    c->error = e;
    c->error_state = c->state;
    return STATE_ERROR;
}
#endif
