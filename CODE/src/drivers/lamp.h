/* lamp.h - the warm-white LED, 2N3904 low-side switch on LAMP_PIN (GP0, high = on). Off is always safe.
 * Brightness: the pin is PWM at LAMP_PWM_HZ (far faster than the sensor's 50 ms
 * integration, so the sensor sees the average). Level 0 = 100 %, level n = 100/2^n %.
 * The blank's auto-gain (and the CALIBRATE gain step) dims the lamp when the sensor
 * saturates even at the lowest gain. */
#ifndef LAMP_H
#define LAMP_H
#include <stdbool.h>
void  lamp_init(void);          /* configure pin (PWM), lamp OFF, level 0 (100 %) */
void  lamp_on(void);            /* on at the current level + settle wait */
void  lamp_off(void);           /* output low: works even if I2C is dead */
bool  lamp_is_on(void);
void  lamp_set_level(int level);   /* 0..LAMP_LEVEL_MAX, applied at once if the lamp is on */
int   lamp_get_level(void);
float lamp_pct(void);              /* brightness of the current level, % */
#endif
