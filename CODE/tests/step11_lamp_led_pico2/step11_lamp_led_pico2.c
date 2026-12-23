/*
 * step11_lamp_led_pico2.c - simple light test for a Pico 2 (RP2350) on a breadboard.
 *
 * Wiring (same lamp pinout as the spectrophotometer):
 *   Lamp:      GP0 (pin 1) -> 1 k -> 2N3904 base; emitter -> GND;
 *              collector -> lamp LED cathode; lamp LED anode -> 27 ohm -> VBUS (pin 40, 5 V)
 *   Test LED:  GP14 (pin 19) -> LED anode (long leg); LED cathode -> 220-330 ohm -> GND (pin 18)
 *   The on-board LED (GP25) always copies the lamp pin.
 *
 * It repeats a 4-step cycle, 1 s each, so you can see which part works:
 *   1. test LED only    2. lamp only    3. both on    4. both off
 *   - test LED lights, lamp never does  -> Pico is fine, fault is in the transistor/lamp wiring
 *   - neither lights (on-board LED does) -> check the breadboard GND rail goes to a Pico GND pin
 *
 * Serial Monitor (any time):
 *   l = lamp on/off   e = test LED on/off   1 = both on   0 = both off   c = back to the cycle
 * Every change prints what each pin was set to and what the pad reads back.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"

#define LAMP_PIN    0                    /* pin 1 */
#define LED_PIN    14                    /* pin 19 */
#define BOARD_LED  PICO_DEFAULT_LED_PIN  /* GP25 on the Pico 2 */
#define STEP_MS    1000

static bool lamp_on_now, led_on_now;

static void out_pin(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_disable_pulls(pin);
    gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_12MA);
    gpio_put(pin, 0);
}

static void set(bool lamp, bool led, const char *why) {
    lamp_on_now = lamp;
    led_on_now = led;
    gpio_put(LAMP_PIN, lamp);
    gpio_put(BOARD_LED, lamp);
    gpio_put(LED_PIN, led);
    sleep_us(50);
    printf("%8lu ms  lamp GP0 %-3s (pad %d)   LED GP14 %-3s (pad %d)   %s\n",
           (unsigned long)to_ms_since_boot(get_absolute_time()),
           lamp ? "ON" : "off", gpio_get(LAMP_PIN),
           led ? "ON" : "off", gpio_get(LED_PIN), why);
}

int main(void) {
    out_pin(LAMP_PIN);
    out_pin(LED_PIN);
    out_pin(BOARD_LED);
    stdio_init_all();

    static const struct { bool lamp, led; const char *name; } cycle[] = {
        { false, true,  "1/4 test LED only" },
        { true,  false, "2/4 lamp only"     },
        { true,  true,  "3/4 both on"       },
        { false, false, "4/4 both off"      },
    };
    int step = 0;
    bool cycling = true, announced = false;
    absolute_time_t next = get_absolute_time();

    for (;;) {
        if (!announced && stdio_usb_connected()) {
            announced = true;
            printf("\n# step11: Pico 2 light test. Lamp on GP0 (pin 1), test LED on GP14 (pin 19)\n");
            printf("# Cycle: LED only, lamp only, both, off (1 s each)\n");
            printf("# Type l = lamp, e = LED, 1 = both on, 0 = both off, c = cycle\n");
        }

        int ch = getchar_timeout_us(0);
        if (ch == 'l' || ch == 'L') { cycling = false; set(!lamp_on_now, led_on_now, "you typed l"); }
        if (ch == 'e' || ch == 'E') { cycling = false; set(lamp_on_now, !led_on_now, "you typed e"); }
        if (ch == '1')              { cycling = false; set(true,  true,  "you typed 1: both on"); }
        if (ch == '0')              { cycling = false; set(false, false, "you typed 0: both off"); }
        if (ch == 'c' || ch == 'C') { cycling = true;  step = 0; next = get_absolute_time(); }

        if (cycling && time_reached(next)) {
            set(cycle[step].lamp, cycle[step].led, cycle[step].name);
            step = (step + 1) % 4;
            next = make_timeout_time_ms(STEP_MS);
        }
        sleep_ms(5);
    }
}
