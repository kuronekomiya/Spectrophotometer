/*
 * as7343.h - minimal AS7343 driver for the Pico SDK.
 * Register map: ams OSRAM DS001046 v6-00, section 10.
 */
#ifndef AS7343_H
#define AS7343_H

#include <stdbool.h>
#include <stdint.h>
#include "hardware/i2c.h"

#define AS7343_ADDR    0x39
#define AS7343_CHIP_ID 0x81
#define AS7343_N_RAW   18

typedef struct {
    i2c_inst_t *i2c;
    int      int_pin;       /* Pico GPIO wired to INT, or -1 to poll only */
    bool     int_fired;     /* INT went low during the last as7343_read */
    uint8_t  gain_code;
    uint8_t  atime;
    uint16_t astep;
} as7343_t;

/* reset, ID check, PON, 18-ch SMUX, spectral interrupt on INT.
 * int_pin: Pico GPIO wired to INT (open-drain, needs the pull-up set in main.c), or -1. */
bool     as7343_init(as7343_t *s, i2c_inst_t *i2c, int int_pin);   /* = reset + check_id + configure */
void     as7343_reset(as7343_t *s, i2c_inst_t *i2c, int int_pin);  /* soft reset, wait 200 ms */
bool     as7343_check_id(as7343_t *s);                              /* ID reg 0x5A (bank 1) == 0x81 */
bool     as7343_configure(as7343_t *s);                             /* PON, LED off, 18-ch SMUX, INT */
bool     as7343_set_gain(as7343_t *s, uint8_t code);       /* 0..12 */
bool     as7343_set_timing(as7343_t *s, uint8_t atime, uint16_t astep);
uint32_t as7343_full_scale(const as7343_t *s);             /* min(65535,(ATIME+1)(ASTEP+1)) */
float    as7343_tint_ms(const as7343_t *s);
/* One 18-channel measurement. raw[18] in SMUX order; *saturated set from STATUS2. */
bool     as7343_read(as7343_t *s, uint16_t raw[AS7343_N_RAW], bool *saturated);
void     as7343_stop(as7343_t *s);                         /* clear SP_EN, ignore errors */

#endif
