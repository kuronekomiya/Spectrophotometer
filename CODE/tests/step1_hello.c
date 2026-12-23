/*
 * STEP 1 - is the Pico alive and talking to the laptop?
 * Blinks the on-board LED (GP25 on a plain Pico 2) and prints "hello N"
 * over USB once a second. Nothing else is used: no sensor, no OLED, no lamp.
 * Pass: LED blinks, and the Serial Monitor shows hello 1, hello 2, ...
 */
#include <stdio.h>
#include "pico/stdlib.h"

int main(void) {
    stdio_init_all();
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    for (int n = 1; ; n++) {
        gpio_put(PICO_DEFAULT_LED_PIN, 1);
        sleep_ms(500);
        gpio_put(PICO_DEFAULT_LED_PIN, 0);
        sleep_ms(500);
        printf("hello %d\n", n);
    }
}
