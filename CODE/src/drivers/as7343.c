/*
 * as7343.c - minimal AS7343 driver for the Pico SDK.
 * Follows the same register use as Code/as7343.py and Hardware_check.c.
 */
#include "as7343.h"
#include "pico/stdlib.h"
#include "config.h"

#define REG_ID       0x5A   /* bank 1 */
#define REG_ENABLE   0x80
#define REG_ATIME    0x81
#define REG_STATUS2  0x90
#define REG_STATUS   0x93
#define REG_ASTATUS  0x94
#define REG_DATA0_L  0x95
#define REG_CFG0     0xBF
#define REG_CFG1     0xC6
#define REG_LED      0xCD
#define REG_PERS     0xCF
#define REG_ASTEP_L  0xD4
#define REG_CFG20    0xD6
#define REG_INTENAB  0xF9
#define REG_CONTROL  0xFA

#define PON      0x01
#define SP_EN    0x02
#define AVALID   0x40
#define DSAT     0x10
#define ASAT     0x08
#define BANK_BIT 0x10
#define SP_IEN   0x08   /* INTENAB: spectral interrupt */

#define TIMEOUT_US 5000

static bool wr(as7343_t *s, uint8_t reg, uint8_t val) {
    uint8_t b[2] = {reg, val};
    return i2c_write_timeout_us(s->i2c, AS7343_ADDR, b, 2, false, TIMEOUT_US) == 2;
}

static bool rd(as7343_t *s, uint8_t reg, uint8_t *dst, size_t n) {
    if (i2c_write_timeout_us(s->i2c, AS7343_ADDR, &reg, 1, true, TIMEOUT_US) != 1) return false;
    return i2c_read_timeout_us(s->i2c, AS7343_ADDR, dst, n, false, TIMEOUT_US * 4) == (int)n;
}

static bool set_bits(as7343_t *s, uint8_t reg, uint8_t mask, bool on) {
    uint8_t v;
    if (!rd(s, reg, &v, 1)) return false;
    return wr(s, reg, on ? (uint8_t)(v | mask) : (uint8_t)(v & ~mask));
}

/* soft reset: CONTROL (0xFA) <- 0x08, wait 200 ms. The chip may NAK while it resets. */
void as7343_reset(as7343_t *s, i2c_inst_t *i2c, int int_pin) {
    s->i2c = i2c;
    s->int_pin = int_pin;
    s->int_fired = false;
    wr(s, REG_CONTROL, 0x08);
    sleep_ms(200);
}

/* ID register 0x5A in bank 1 must read 0x81 */
bool as7343_check_id(as7343_t *s) {
    uint8_t id = 0;
    if (!set_bits(s, REG_CFG0, BANK_BIT, true)) return false;
    bool ok = rd(s, REG_ID, &id, 1);
    set_bits(s, REG_CFG0, BANK_BIT, false);
    return ok && id == AS7343_CHIP_ID;
}

/* power on (PON), on-board LED off, auto-SMUX 18 channels, data-ready interrupt on INT */
bool as7343_configure(as7343_t *s) {
    if (!wr(s, REG_ENABLE, PON)) return false;      /* power on, SP_EN = 0 */
    sleep_ms(5);
    if (!wr(s, REG_LED, 0x00)) return false;        /* breakout's own LED off */

    uint8_t v;                                      /* auto_smux = 3: 18 channels */
    if (!rd(s, REG_CFG20, &v, 1)) return false;
    if (!wr(s, REG_CFG20, (uint8_t)((v & 0x9F) | (3 << 5)))) return false;

    /* INT pulls low at the end of each spectral cycle (APERS = 0: every cycle,
     * thresholds unused). Cleared by writing STATUS back. Harmless if INT is
     * not wired: as7343_read still polls STATUS2. */
    if (!rd(s, REG_PERS, &v, 1)) return false;
    if (!wr(s, REG_PERS, (uint8_t)(v & 0xF0))) return false;
    return wr(s, REG_INTENAB, s->int_pin >= 0 ? SP_IEN : 0x00);
}

bool as7343_init(as7343_t *s, i2c_inst_t *i2c, int int_pin) {
    as7343_reset(s, i2c, int_pin);
    return as7343_check_id(s) && as7343_configure(s);
}

bool as7343_set_gain(as7343_t *s, uint8_t code) {
    if (code > 12) return false;
    uint8_t v;
    if (!rd(s, REG_CFG1, &v, 1)) return false;
    if (!wr(s, REG_CFG1, (uint8_t)((v & 0xE0) | code))) return false;
    s->gain_code = code;
    return true;
}

bool as7343_set_timing(as7343_t *s, uint8_t atime, uint16_t astep) {
    if (astep == 0xFFFF || (atime == 0 && astep == 0)) return false;
    uint8_t b[3] = {REG_ASTEP_L, (uint8_t)(astep & 0xFF), (uint8_t)(astep >> 8)};
    if (!wr(s, REG_ATIME, atime)) return false;
    if (i2c_write_timeout_us(s->i2c, AS7343_ADDR, b, 3, false, TIMEOUT_US) != 3) return false;
    s->atime = atime;
    s->astep = astep;
    return true;
}

uint32_t as7343_full_scale(const as7343_t *s) {
    uint32_t fs = (uint32_t)(s->atime + 1) * (uint32_t)(s->astep + 1);
    return fs > 65535u ? 65535u : fs;
}

float as7343_tint_ms(const as7343_t *s) {
    return (float)(s->atime + 1) * (float)(s->astep + 1) * 0.00278f;
}

bool as7343_read(as7343_t *s, uint16_t raw[AS7343_N_RAW], bool *saturated) {
    uint8_t v;
    if (!set_bits(s, REG_ENABLE, SP_EN, false)) return false;
    if (rd(s, REG_STATUS, &v, 1)) wr(s, REG_STATUS, v);   /* clear flags */
    rd(s, REG_ASTATUS, &v, 1);
    if (!set_bits(s, REG_ENABLE, SP_EN, true)) return false;

    /* three SMUX cycles of t_int each, plus margin. Wait for INT to go low
     * (no I2C traffic while waiting), but check STATUS2 every AS_POLL_MS too,
     * so a loose INT wire only costs a little latency. AVALID is the truth. */
    s->int_fired = false;
    uint32_t timeout_ms = (uint32_t)(3.0f * as7343_tint_ms(s)) + 500u;
    absolute_time_t until = make_timeout_time_ms(timeout_ms);
    absolute_time_t next_poll = make_timeout_time_ms(AS_POLL_MS);
    v = 0;
    do {
        bool int_low = s->int_pin >= 0 && !gpio_get((uint)s->int_pin);
        if (int_low || absolute_time_diff_us(get_absolute_time(), next_poll) <= 0) {
            if (int_low) s->int_fired = true;
            if (!rd(s, REG_STATUS2, &v, 1)) return false;
            if (v & AVALID) break;
            if (int_low) {                            /* one SMUX cycle done: release INT */
                uint8_t st;
                if (rd(s, REG_STATUS, &st, 1)) wr(s, REG_STATUS, st);
            }
            next_poll = make_timeout_time_ms(AS_POLL_MS);
        }
        sleep_ms(1);
    } while (absolute_time_diff_us(get_absolute_time(), until) > 0);
    if (!(v & AVALID)) { set_bits(s, REG_ENABLE, SP_EN, false); return false; }

    if (saturated) *saturated = (v & (DSAT | ASAT)) != 0;
    rd(s, REG_ASTATUS, &v, 1);                       /* latch data */
    uint8_t buf[2 * AS7343_N_RAW];
    bool ok = rd(s, REG_DATA0_L, buf, sizeof buf);
    set_bits(s, REG_ENABLE, SP_EN, false);
    if (rd(s, REG_STATUS, &v, 1)) wr(s, REG_STATUS, v);   /* release INT */
    if (!ok) return false;
    for (int i = 0; i < AS7343_N_RAW; i++)
        raw[i] = (uint16_t)(buf[2 * i] | (buf[2 * i + 1] << 8));
    return true;
}

void as7343_stop(as7343_t *s) {
    set_bits(s, REG_ENABLE, SP_EN, false);
}
