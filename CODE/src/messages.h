/*
 * messages.h - error codes and the plain-language text shown to the user.
 * Every error has a long text (USB) and a short text that fits the 96x64
 * colour screen (16 characters x 6 lines, word-wrapped).
 */
#ifndef MESSAGES_H
#define MESSAGES_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    ERR_NONE = 0,
    /* user / sample problems: explain, back to idle */
    ERR_NO_BLANK, ERR_BAD_CMD, ERR_SATURATED, ERR_GAIN_LIMIT, ERR_BLANK_WEAK, ERR_TOO_DILUTE, ERR_UNKNOWN,
    ERR_STRAY_LIGHT, ERR_UNEXPECTED_VALUE,
    /* SD card problems: explain, keep measuring (the flash log still keeps a copy) */
    ERR_SD_NO_CARD, ERR_SD_NO_ANSWER, ERR_SD_NOT_STARTED, ERR_SD_NOT_FAT, ERR_SD_WRITE,
    /* hardware problems: retry through init, then fault */
    ERR_SENSOR_NOT_FOUND, ERR_DEVICE_ID, ERR_SENSOR_CONFIG, ERR_RESET, ERR_I2C_COMMS, ERR_FLASH,
    /* lamp gives no light (start-up check): explain, then idle (a blank is refused until it works) */
    ERR_NO_LAMP,
    ERR_COUNT
} error_code_t;

const char *msg_code(error_code_t e);     /* "NO_BLANK" (at most 16 characters) */
const char *msg_text(error_code_t e);     /* "Measure a water blank first." */
const char *msg_screen(error_code_t e);   /* short version for the screen */
bool        msg_is_hardware(error_code_t e);

/* warning bits (ctx.h WARN_*) as short screen labels; returns how many were written */
int         msg_warnings(uint32_t warnings, const char *out[], int max);
#endif
