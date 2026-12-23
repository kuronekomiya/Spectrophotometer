#include "lamp.h"
#include "config.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"

static uint slice, chan;
static uint32_t top;        /* PWM counter wraps at top: period = top + 1 counts */
static int level;           /* 0 = 100 %, n = 100 / 2^n % */
static bool on;

static void apply(void) {
    uint32_t lvl = on ? (top + 1) >> level : 0;   /* level 0: top + 1 = output always high */
    pwm_set_chan_level(slice, chan, (uint16_t)(lvl > 0xFFFF ? 0xFFFF : lvl));
}

void lamp_init(void) {
    slice = pwm_gpio_to_slice_num(LAMP_PIN);
    chan  = pwm_gpio_to_channel(LAMP_PIN);
    top   = clock_get_hz(clk_sys) / LAMP_PWM_HZ - 1;   /* 125 MHz / 10 kHz -> 12499 */
    if (top > 0xFFFE) top = 0xFFFE;
    pwm_config cfg = pwm_get_default_config();
    pwm_config_set_clkdiv(&cfg, 1.0f);
    pwm_config_set_wrap(&cfg, (uint16_t)top);
    pwm_init(slice, &cfg, false);
    on = false; level = 0;
    apply();                                           /* level 0 = off before the pin is connected */
    gpio_set_function(LAMP_PIN, GPIO_FUNC_PWM);
    pwm_set_enabled(slice, true);
}
void lamp_on(void)  { on = true;  apply(); sleep_ms(LAMP_SETTLE_MS); }
void lamp_off(void) { on = false; apply(); }
bool lamp_is_on(void) { return on; }
void lamp_set_level(int l) {
    if (l < 0) l = 0;
    if (l > LAMP_LEVEL_MAX) l = LAMP_LEVEL_MAX;
    level = l;
    apply();
}
int   lamp_get_level(void) { return level; }
float lamp_pct(void) { return 100.0f / (float)(1u << level); }
