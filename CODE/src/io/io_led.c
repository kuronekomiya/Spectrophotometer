/*
 * io_led.c - status on the on-board LED. On a Pico W / Pico 2 W the LED is wired to
 * the CYW43 wireless chip (not a GPIO), so it is switched through cyw43_arch.
 * On a plain Pico (1 or 2) it is GP25. Same blinks either way:
 *   READY / BLANK_OK / RESULT: one long blink.  ERROR: three short blinks.
 *   Fault: LED left on.
 */
#include "user_io.h"
#include "pico/stdlib.h"
#ifdef CYW43_WL_GPIO_LED_PIN
#include "pico/cyw43_arch.h"
static bool ok;
static void led(bool on) { if (ok) cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, on); }
static void led_init(void) { ok = cyw43_arch_init() == 0; led(false); }
#else
static void led(bool on) { gpio_put(PICO_DEFAULT_LED_PIN, on); }
static void led_init(void) {
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    led(false);
}
#endif

static void led_notify(const payload_t *p) {
    if (p->event == EVT_ERROR) {
        if (p->fault) { led(true); return; }
        for (int i = 0; i < 3; i++) { led(true); sleep_ms(80); led(false); sleep_ms(80); }
    } else if (p->event == EVT_READY || p->event == MSG_BLANK_STORED || p->event == EVT_RESULT) {
        led(true); sleep_ms(300); led(false);
    }
}

const io_backend_t IO_LED = { "led", led_init, NULL, led_notify };
