/*
 * io_buttons.c - Blank and Sample buttons. Now wired GPIO -> button -> 3V3 with
 * internal pull-downs (press = 1); BTN_ACTIVE_HIGH 0 in config.h = old wiring to GND. A press creates exactly the command the laptop
 * would send (Blank -> BLANK, Sample -> SAMPLE), so the laptop keeps working
 * alongside: whichever input speaks first is served (io_poll).
 * Both buttons held together for RESET_HOLD_MS = RESET (back to init); pressing
 * both does not start a measurement.
 */
#include "user_io.h"
#include "config.h"
#include <math.h>
#include "pico/stdlib.h"
#include <stdio.h>

#define DEBOUNCE_MS 30

static bool last_b, last_s;                  /* true = was pressed */

static void btn_init(void) {
    const int pins[2] = {BTN_BLANK_PIN, BTN_SAMPLE_PIN};
    for (int i = 0; i < 2; i++) {
        gpio_init(pins[i]);
        gpio_set_dir(pins[i], GPIO_IN);
#if BTN_ACTIVE_HIGH
        gpio_pull_down(pins[i]);
#else
        gpio_pull_up(pins[i]);
#endif
    }
}

static bool both_down(void) { return BTN_DOWN(BTN_BLANK_PIN) && BTN_DOWN(BTN_SAMPLE_PIN); }

/* Both buttons down: held for RESET_HOLD_MS -> true (reset). Let go early -> false
 * (nothing happens: neither BLANK nor SAMPLE is sent). */
static bool held_for_reset(void) {
    printf("# both buttons: keep holding %d s to reset\n", RESET_HOLD_MS / 1000);
    absolute_time_t end = make_timeout_time_ms(RESET_HOLD_MS);
    while (!time_reached(end)) {
        if (!both_down()) { printf("# both buttons: let go early, no reset\n"); return false; }
        sleep_ms(10);
    }
    return true;
}

static bool btn_poll(command_t *c) {
    bool b = BTN_DOWN(BTN_BLANK_PIN), s = BTN_DOWN(BTN_SAMPLE_PIN);
    bool pb = !last_b && b, ps = !last_s && s;   /* released -> pressed = a press */
    last_b = b; last_s = s;
    if (!pb && !ps) return false;
    sleep_ms(DEBOUNCE_MS);
    if (!BTN_DOWN(pb ? BTN_BLANK_PIN : BTN_SAMPLE_PIN)) return false;   /* glitch, not a press */

    /* a short wait for the other button: both together = reset gesture, not a measurement */
    absolute_time_t grace = make_timeout_time_ms(BOTH_PRESS_GRACE_MS);
    while (!both_down() && !time_reached(grace)) {
        if (!BTN_DOWN(pb ? BTN_BLANK_PIN : BTN_SAMPLE_PIN)) break;   /* quick tap: a normal press */
        sleep_ms(5);
    }
    if (both_down()) {
        bool reset = held_for_reset();
        last_b = BTN_DOWN(BTN_BLANK_PIN);        /* a button still held is not a new press */
        last_s = BTN_DOWN(BTN_SAMPLE_PIN);
        if (!reset) return false;
        c->kind = CMD_RESET;
        c->label[0] = '\0';
        c->conc = NAN;
        c->arg = 0;
        return true;
    }
    c->kind = pb ? CMD_BLANK : CMD_SAMPLE;
    c->label[0] = '\0';
    c->conc = NAN;
    c->arg = 0;
    /* the measurement takes seconds; the release is seen next poll, no repeat */
    return true;
}

const io_backend_t IO_BUTTONS = { "buttons", btn_init, btn_poll, NULL };
