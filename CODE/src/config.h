/*
 * config.h - every pin, setting and threshold. No magic numbers elsewhere.
 */
#ifndef CONFIG_H
#define CONFIG_H

#define FIRMWARE_VERSION   "3.1"

/* ---- Pins (prototype wiring, 17 Dec 2026). Board: Raspberry Pi Pico 1 (RP2040, no wireless chip)
 * Same 40-pin layout as the Pico 2, so every pin below is unchanged. ----
 * Full pin map: wiring/pinout_adafruit_color_oled_sd.md (revision 5)
 *
 * Pico                        goes to
 *   pin 40 VBUS (5 V)  -> lamp LED anode (via 27 ohm, in-line)
 *   pin 36 3V3(OUT)    -> AS7343 VIN, and the common side of both buttons
 *   pin 39 VSYS (~4.7 V on USB) -> OLED/SD board VCC (the board has its own 3.3 V regulator)
 *   GND                -> GND rail
 *   AS7343:  pin 26 GP20 SDA, pin 27 GP21 SCL, pin 24 GP18 INT, pin 25 GP19 GPIO   (I2C0)
 *   Lamp:    pin 1 GP0 -> 1 k -> 2N3904 base; emitter GND; collector -> LED cathode
 *   Buttons (to 3V3, internal pull-downs, press = 1): pin 4 GP2 Blank, pin 5 GP3 Sample
 *   Adafruit 0.96" colour OLED (SSD1331, 96x64) + microSD breakout, on SPI1,
 *   wired in the breakout's header order down Pico pins 17 -> 8:
 *     CD   -> pin 17 GP13   card detect (input, pull-up)
 *     MISO -> pin 16 GP12   SPI1 RX (only the SD card drives it)
 *     MOSI -> pin 15 GP11   SPI1 TX
 *     SCK  -> pin 14 GP10   SPI1 SCK
 *     (pin 13 is a Pico GND: skipped)
 *     D/C  -> pin 12 GP9    OLED data / command
 *     RST  -> pin 11 GP8    OLED reset (active low)
 *     OCS  -> pin 10 GP7    OLED chip select
 *     SDCS -> pin 9  GP6    SD card chip select
 *     GND  -> pin 8         VCC -> pin 39 (VSYS)
 * The old I2C OLED (GP0/GP1) and the RGB status LED are gone: GP0 is now the lamp, GP1 is free.
 */
#define I2C_PORT           i2c0
#define I2C_SDA_PIN        20       /* GP20, pin 26: AS7343 SDA */
#define I2C_SCL_PIN        21       /* GP21, pin 27: AS7343 SCL */
#define I2C_BAUD           100000   /* 100 kHz, same as the step tests: safest on a breadboard */
#define AS_INT_PIN         18       /* GP18, pin 24: AS7343 INT (low = data ready) */
#define AS_GPIO_PIN        19       /* GP19, pin 25: AS7343 GPIO (unused, pulled up) */

#define LAMP_PIN            0       /* GP0, pin 1: high = 2N3904 on = lamp on */
#define LAMP_PWM_HZ        10000    /* lamp brightness by PWM: 500 cycles per 50 ms integration */
#define LAMP_LEVEL_MAX     7        /* dimmest level: 100 / 2^7 = 0.78 % */
#define BTN_BLANK_PIN      2        /* GP2, pin 4: Blank button (left) to 3V3 */
#define BTN_SAMPLE_PIN     3        /* GP3, pin 5: Sample button to 3V3 */
/* Buttons close to 3V3 (stripboard, 17 Dec): internal pull-DOWNs, press = 1.
 * Set BTN_ACTIVE_HIGH 0 for buttons to GND with pull-ups (press = 0). */
#define BTN_ACTIVE_HIGH    1
#define BTN_DOWN(pin)      (gpio_get(pin) == BTN_ACTIVE_HIGH)   /* true while pressed */
/* Hold BOTH buttons this long = reset: back to init (start-up check), clears a fault */
#define RESET_HOLD_MS      2000
#define BOTH_PRESS_GRACE_MS 300     /* time allowed between pressing the first and second button */

/* Screen + SD card: one SPI bus, two chip selects (drivers/spi_bus.c) */
#define DISP_SPI_PORT      spi1
#define DISP_SCK_PIN       10       /* GP10, pin 14 */
#define DISP_MOSI_PIN      11       /* GP11, pin 15 */
#define DISP_MISO_PIN      12       /* GP12, pin 16 */
#define SD_CS_PIN          6        /* GP6,  pin 9  (SDCS) */
#define OLED_CS_PIN        7        /* GP7,  pin 10 (OCS) */
#define OLED_RST_PIN       8        /* GP8,  pin 11 (RST) */
#define OLED_DC_PIN        9        /* GP9,  pin 12 (D/C) */
#define SD_CD_PIN          13       /* GP13, pin 17 (CD), optional */
#define SD_CD_CARD_IN_LEVEL 1       /* level CD reads with a card in (step9 read 1 with a card in) */
#define OLED_SPI_HZ        6000000  /* SSD1331: clock period >= 150 ns */
#define SD_SPI_HZ_INIT     100000   /* SD card wake-up (step9: starts in ~120 ms at 100 kHz) */
#define SD_SPI_HZ          6000000  /* same as the screen: safe through the breakout's level shifter */
#define OLED_FLIP          0        /* 1 = rotate the picture 180 degrees */

/* ---- Which user inputs/outputs are active (user_io.c) ---- */
#define IO_USE_USB         1
#define IO_USE_LED         1        /* on-board LED (GP25) */
#define IO_USE_BUTTONS     1        /* Blank + Sample buttons */
#define IO_USE_DISPLAY     1        /* colour OLED: every message and every error is shown on it */
#define BOOT_CHECK_SHOW_MS 2500     /* start-up check results stay on the screen this long */

/* ---- Sensor ---- */
#define GAIN_DEFAULT         3        /* 0=0.5x 1=1x 2=2x 3=4x ... 9=256x 12=2048x */
#define GAIN_TEST     9        /* 256x for the init light-leak test */
#define SENSOR_ATIME       29       /* t_int = (ATIME+1)(ASTEP+1) x 2.78 us */
#define SENSOR_ASTEP       599      /* -> 50 ms, full scale 18000 counts */
#define N_AVG              5        /* readings averaged per dark / lit read */
#define LAMP_SETTLE_MS     200
#define AS_POLL_MS         20       /* poll STATUS2 at least this often even if INT stays high */

/* ---- Auto-gain (blank only; samples reuse the blank's gain) ----
 * Note: with full scale = (ATIME+1)(ASTEP+1) < 65535, a longer integration
 * time raises counts AND full scale equally, so gain is the lever that moves
 * the signal within the ADC range.                                          */
#define BLANK_TARGET_HIGH  0.85f    /* brightest channel above this -> gain down */
#define BLANK_TARGET_LOW   0.30f    /* brightest channel below this -> gain up   */
#define GAIN_LOOP_MAX      12
#define SAT_FRACTION       0.98f    /* counts above this x full scale = saturated */

/* ---- Calibration run (states/calibrate.c; samples and dilutions in cal_plan.h) ---- */
#define CAL_N_READINGS     10       /* readings per dark and per lit measurement; every one is logged */
#define CAL_INSERTIONS     3        /* cuvette taken out and put back this many times per dilution */
#define CAL_BLANK_INSERTIONS 1      /* water blank insertions before each juice series */
#define CAL_DARK_SETTLE_MS 100      /* lamp off -> first dark reading */
#define CAL_LAMP_SETTLE_MS 1000     /* lamp on -> first lit reading (lamp off again straight after) */

/* ---- Checks ---- */
#define DARK_LEAK_FRACTION 0.05f    /* dark above this x FS = stray light (init: warning; measurement: retry) */
#define DARK_RETRIES_MAX   3        /* get_measurement: dark re-reads before ERR_STRAY_LIGHT */
#define STRAY_LIGHT_WAIT_MS 2000    /* "Close the lid", then wait this long before reading again */
#define RANGE_NOISE_COUNTS 20.0f    /* "dark <= raw" check allows this much read noise */
#define CONF_MIN           0.0f     /* analyse_data: below this the juice is UNKNOWN. 0 = off: on the
                                     * calibration data confidence did not separate right from wrong answers */
#define BLANK_MIN_NET      200.0f   /* brightest blank channel net counts minimum  */
#define WEAK_CH_NET        50.0f    /* channel below this is flagged (kept, not dropped) */
#define T_MIN              0.001f   /* clamp T so A never exceeds 3 */

/* ---- Errors ---- */
#define HW_RETRY_MAX       3

/* ---- Log in flash ---- */
#define LOG_FLASH_BYTES    (1024u * 1024u)   /* last 1 MB of flash: ~4000 rows (backup copy) */

/* ---- Log on the SD card (storage/sd_log.c), FAT32 card ----
 * LOG.CSV       every blank, sample and error row (same columns as the LOG command)
 * CALnnnn.CSV   one file per calibration run (same rows as host/calib_logger saves) */
#define SD_LOG_FILE        "LOG.CSV"
#define SD_CAL_PREFIX      "CAL"

#endif
