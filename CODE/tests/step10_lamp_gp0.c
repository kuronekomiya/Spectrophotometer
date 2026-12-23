/*
 * step10_lamp_gp0.c - standalone lamp test for the Pico 1 (RP2040).
 *
 * Only touches GP0 (the lamp) and GP25 (the on-board LED). Nothing else is set up,
 * so no screen, SD, sensor or button code can interfere with the lamp pin.
 *
 * Wiring: GP0 (pin 1) -> 1 k -> 2N3904 base; emitter -> GND;
 *         collector -> LED cathode; LED anode -> 27 ohm -> VBUS (pin 40, 5 V).
 *
 *   1. HOLD:  GP0 high for 10 s (on-board LED on too). Measure with a meter now.
 *   2. BLINK: 2 s on / 2 s off, for ever. The on-board LED copies the lamp pin.
 *
 * Serial Monitor (any time):  1 = lamp on and stay on,  0 = lamp off and stay off,
 *                             b = back to slow blinking
 * Every change prints the pin's output level AND the level read back from the pad.
 * If "set 1" but "pad reads 0", the pin is being pulled down hard (short, or a
 * damaged pin). If both are 1 but the LED stays dark, the fault is after the Pico.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"

#define LAMP_PIN    0
#define BOARD_LED  PICO_DEFAULT_LED_PIN   /* GP25 */
#define HOLD_MS    10000
#define BLINK_MS   2000

static void lamp(bool on, const char *why) {
    gpio_put(LAMP_PIN, on);
    gpio_put(BOARD_LED, on);
    sleep_us(50);
    printf("%8lu ms  %-6s GP0 set %d, pad reads %d   (%s)\n",
           (unsigned long)to_ms_since_boot(get_absolute_time()), on ? "ON" : "off",
           gpio_get_out_level(LAMP_PIN), gpio_get(LAMP_PIN), why);
}

int main(void) {
    gpio_init(LAMP_PIN);
    gpio_set_dir(LAMP_PIN, GPIO_OUT);
    gpio_set_drive_strength(LAMP_PIN, GPIO_DRIVE_STRENGTH_12MA);
    gpio_disable_pulls(LAMP_PIN);
    gpio_init(BOARD_LED);
    gpio_set_dir(BOARD_LED, GPIO_OUT);

    stdio_init_all();

    /* lamp ON straight away, so the hold works even without the Serial Monitor */
    lamp(true, "start");
    absolute_time_t hold_end = make_timeout_time_ms(HOLD_MS);
    absolute_time_t next_note = make_timeout_time_ms(1000);
    bool announced = false;

    enum { HOLD, BLINK, FORCE_ON, FORCE_OFF } mode = HOLD;
    bool on = true;
    absolute_time_t next_toggle = hold_end;

    for (;;) {
        if (!announced && stdio_usb_connected()) {
            announced = true;
            printf("\n# step10_lamp_gp0: lamp test on GP0 (pin 1), Pico 1\n");
            printf("# 10 s hold ON, then 2 s on / 2 s off. Type 1 = on, 0 = off, b = blink\n");
            printf("# Meter, black probe on GND: GP0 (pin 1) ~3.3 V when ON, 0 V when off;\n");
            printf("#   2N3904 base ~0.7 V when ON; collector ~0.1-0.2 V when ON.\n");
        }

        int ch = getchar_timeout_us(0);
        if (ch == '1') { mode = FORCE_ON;  on = true;  lamp(true,  "you typed 1: stays on"); }
        if (ch == '0') { mode = FORCE_OFF; on = false; lamp(false, "you typed 0: stays off"); }
        if (ch == 'b' || ch == 'B') {
            mode = BLINK; on = true; lamp(true, "you typed b: blinking");
            next_toggle = make_timeout_time_ms(BLINK_MS);
        }

        if (mode == HOLD) {
            if (time_reached(next_note) && !time_reached(hold_end)) {
                printf("# hold: lamp ON, %lu s left\n",
                       (unsigned long)(absolute_time_diff_us(get_absolute_time(), hold_end) / 1000000 + 1));
                next_note = make_timeout_time_ms(1000);
            }
            if (time_reached(hold_end)) {
                mode = BLINK; on = false; lamp(false, "hold over: blinking 2 s on / 2 s off");
                next_toggle = make_timeout_time_ms(BLINK_MS);
            }
        } else if (mode == BLINK && time_reached(next_toggle)) {
            on = !on;
            lamp(on, "blink");
            next_toggle = make_timeout_time_ms(BLINK_MS);
        }
        sleep_ms(5);
    }
}
