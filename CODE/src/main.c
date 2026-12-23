/*
 * main.c - juice spectrophotometer firmware, Raspberry Pi Pico (RP2040) + AS7343, C / Pico SDK.
 * Screen: Adafruit 0.96" colour OLED + microSD on SPI1 (config.h).
 * Sets up the hardware and the user I/O, then runs the state machine:
 *
 *   init -> update_user(READY) -> idle
 *   idle -> get_measurement -> analyse_data -> save_data -> update_user -> idle
 *   idle -> calibrate (CALIBRATE command: guided calibration-data run) -> idle
 *   any state -> error -> update_user (user problem) | init (hardware, retry)
 */
#include <string.h>
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "config.h"
#include "ctx.h"
#include "states/states.h"
#include "drivers/lamp.h"
#include "drivers/i2c_bus.h"
#include "io/user_io.h"
#include "drivers/spi_bus.h"

static ctx_t ctx;

int main(void) {
    lamp_init();                         /* lamp OFF before anything else */
    stdio_init_all();
    /* Screen first, so the colour-bar screen test is visible straight away */
    i2c_bus_init();                      /* I2C0: AS7343 only */
    spi_bus_init();                      /* SPI1: OLED and SD card, both chip selects high */
    io_init();                           /* USB, LED, buttons, screen (shows the colour-bar test) */

    /* Wait up to 10 s for the Serial Monitor, blinking the LED fast meanwhile,
     * so the start-up messages below can be seen. Either button skips the wait. */
    for (int i = 0; i < 100 && !stdio_usb_connected(); i++) {
        gpio_put(PICO_DEFAULT_LED_PIN, i & 1);
        if (BTN_DOWN(BTN_BLANK_PIN) || BTN_DOWN(BTN_SAMPLE_PIN)) break;
        sleep_ms(100);
    }
    gpio_put(PICO_DEFAULT_LED_PIN, 0);
    for (int i = 0; i < 300 && (BTN_DOWN(BTN_BLANK_PIN) || BTN_DOWN(BTN_SAMPLE_PIN)); i++)
        sleep_ms(10);                    /* let go of the button (not taken as a BLANK / SAMPLE) */
    sleep_ms(500);
    printf("# boot: juice_spectro v%s\n", FIRMWARE_VERSION);
    printf("# boot: I2C (sensor), SPI1 (screen + SD card), buttons, LED ready\n");

    /* AS7343 INT and GPIO are open-drain: inputs with pull-ups */
    gpio_init(AS_INT_PIN);
    gpio_set_dir(AS_INT_PIN, GPIO_IN);
    gpio_pull_up(AS_INT_PIN);
    gpio_init(AS_GPIO_PIN);
    gpio_set_dir(AS_GPIO_PIN, GPIO_IN);
    gpio_pull_up(AS_GPIO_PIN);
    printf("# boot: starting state machine\n");

    memset(&ctx, 0, sizeof ctx);
    ctx.state = STATE_INIT;

    for (;;) {
        state_t next;
        switch (ctx.state) {
        case STATE_INIT:            next = state_init(&ctx); break;
        case STATE_IDLE:            next = state_idle(&ctx); break;
        case STATE_GET_MEASUREMENT: next = state_get_measurement(&ctx); break;
        case STATE_ANALYSE_DATA:    next = state_analyse_data(&ctx); break;
        case STATE_SAVE_DATA:       next = state_save_data(&ctx); break;
        case STATE_UPDATE_USER:     next = state_update_user(&ctx); break;
        case STATE_ERROR:           next = state_error(&ctx); break;
        case STATE_CALIBRATE:       next = state_calibrate(&ctx); break;
        default:                 next = STATE_IDLE; break;
        }
        if (next != ctx.state && next != STATE_IDLE) printf("# state -> %s\n", state_name(next));
        ctx.state = next;
        if (next == STATE_IDLE || next == STATE_CALIBRATE) sleep_ms(10);   /* waiting states poll every ~10 ms */
    }
}
