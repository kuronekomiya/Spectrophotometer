/*
 * logbook.h - the measurement log, kept in the last LOG_FLASH_BYTES of the
 * Pico's flash. One row = one 256-byte flash page, appended, never rewritten.
 * Raw counts are stored (not just A), so old measurements can be re-analysed
 * after the calibration improves. LOG dumps it as CSV over USB.
 * Every row is also appended to LOG.CSV on the SD card (sd_log.c); the flash
 * copy stays as a backup and is what LOG prints.
 */
#ifndef LOGBOOK_H
#define LOGBOOK_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "analysis/channels.h"

typedef enum { ROW_BLANK = 0, ROW_SAMPLE = 1, ROW_ERROR = 2 } row_type_t;

typedef struct {
    uint32_t magic;
    uint32_t id, time_ms;
    uint8_t  type, gain, atime, _pad;
    uint16_t astep, error_code;
    char     label[16];         /* calibration tag, "" for normal samples */
    char     juice[16];
    float    known_conc, conc, confidence, s;
    uint32_t warnings;
    float    dark[N_RAW], raw[N_RAW];
} log_row_t;

bool     log_mount(uint32_t *count, uint32_t *last_id);  /* false = corrupt */
bool     logbook_append(log_row_t *row);                      /* false = full / failed */
uint32_t logbook_free_rows(void);
void     logbook_dump_csv(void);                              /* header + every row */
void     logbook_print_header(FILE *f);
void     logbook_print_row(FILE *f, const log_row_t *r);
void     logbook_erase(void);

#define LOG_LINE_MAX 1024
/* one CSV line (with '\n') into buf; returns its length */
size_t   logbook_format_header(char *buf, size_t cap);
size_t   logbook_format_row(char *buf, size_t cap, const log_row_t *r);

#endif
