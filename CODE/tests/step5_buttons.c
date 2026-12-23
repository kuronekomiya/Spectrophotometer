/*
 * STEP 5 - are the two buttons wired?
 * Wiring (stripboard, 17 Dec): Blank (left) button between GP2 (pin 4) and 3V3,
 *                              Sample button between GP3 (pin 5) and 3V3.
 * The Pico's internal pull-downs hold each pin at 0; pressing pulls it to 1.
 * Each press prints "BLANK pressed" or "SAMPLE pressed" and flashes the LED.
 * Pass: one message per press, none when you are not touching them.
 * It also prints the live level of both pins twice a second: 0 = released,
 * 1 = pressed. If the number never changes when you press, the wiring is off.
 */
#include <stdio.h>
#include "pico/stdlib.h"

#define BTN_BLANK  2
#define BTN_SAMPLE 3

int main(void) {
    stdio_init_all();
    const int pins[2] = {BTN_BLANK, BTN_SAMPLE};
    for (int i = 0; i < 2; i++) { gpio_init(pins[i]); gpio_set_dir(pins[i], GPIO_IN); gpio_pull_down(pins[i]); }
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    sleep_ms(2000);
    printf("Step 5: press the buttons (now: blank=%d sample=%d, 0 = not pressed)\n",
           gpio_get(BTN_BLANK), gpio_get(BTN_SAMPLE));

    bool last[2] = {false, false};
    int count[2] = {0, 0};
    const char *name[2] = {"BLANK", "SAMPLE"};
    while (true) {
        for (int i = 0; i < 2; i++) {
            bool now = gpio_get(pins[i]);
            if (!last[i] && now) {                 /* just pressed */
                sleep_ms(30);                       /* debounce */
                if (gpio_get(pins[i])) {
                    printf("%s pressed (%d)\n", name[i], ++count[i]);
                    gpio_put(PICO_DEFAULT_LED_PIN, 1); sleep_ms(100); gpio_put(PICO_DEFAULT_LED_PIN, 0);
                }
            }
            last[i] = now;
        }
        static int tick = 0;
        if (++tick >= 100) {                        /* every ~0.5 s: live pin levels */
            tick = 0;
            printf("live: GP2(pin4)=%d  GP3(pin5)=%d\n", gpio_get(BTN_BLANK), gpio_get(BTN_SAMPLE));
        }
        sleep_ms(5);
    }
}
