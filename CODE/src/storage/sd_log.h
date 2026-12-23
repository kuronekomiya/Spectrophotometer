/*
 * sd_log.h - readings logged to the microSD card (FAT32), on the shared SPI1 bus.
 *   LOG.CSV       every blank, sample and error row, same columns as the LOG
 *                 command (logbook.c), header written when the file is new.
 *                 The flash log keeps a backup copy of the sample and error rows.
 *   CALnnnn.CSV   one file per calibration run: the same rows (and header) that
 *                 host/calib_logger saves from the "CAL," lines over USB.
 * A card put in after start-up is picked up at the next write.
 */
#ifndef SD_LOG_H
#define SD_LOG_H
#include <stdbool.h>
#include "logbook.h"

typedef enum {
    SD_OK = 0,
    SD_NO_CARD,         /* no answer and the CD pin says the slot is empty */
    SD_NO_ANSWER,       /* no answer although CD says a card is in: wiring or a dead card */
    SD_NOT_STARTED,     /* card answered but would not start (or is too old) */
    SD_NOT_FAT,         /* card works but has no FAT32 file system: format it */
    SD_WRITE_FAIL,      /* file could not be created / written / read back (locked, full, removed) */
} sd_status_t;

sd_status_t sd_mount(void);              /* card start, mount, write + read-back test, open LOG.CSV */
sd_status_t sd_status(void);             /* result of the last mount or write */
const char *sd_status_text(sd_status_t s);   /* short, fits the screen: "OK", "no card", ... */
bool sd_log_ok(void);                    /* = sd_status() == SD_OK */
bool sd_log_append(const log_row_t *row);    /* false = not written (remounts once if needed) */

/* calibration run file */
bool sd_cal_open(char name[13]);         /* new CALnnnn.CSV; name = "CAL0007.CSV" */
bool sd_cal_write(const char *line);     /* one CSV line including '\n' */
bool sd_cal_sync(void);                  /* flush to the card (after each insertion) */
void sd_cal_close(void);
#endif
