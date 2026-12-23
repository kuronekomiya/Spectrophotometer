#include "logbook.h"
#include "config.h"
#include <string.h>
#include <math.h>
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"

#define ROW_MAGIC  0x4C4F4731u                     /* "LOG1" */
#define LOG_START  (PICO_FLASH_SIZE_BYTES - LOG_FLASH_BYTES)
#define N_ROWS     (LOG_FLASH_BYTES / FLASH_PAGE_SIZE)

_Static_assert(sizeof(log_row_t) <= FLASH_PAGE_SIZE, "log row must fit one flash page");

static uint32_t next_row;                           /* index of the first free page */

static const log_row_t *row_at(uint32_t i) {
    return (const log_row_t *)(XIP_BASE + LOG_START + i * FLASH_PAGE_SIZE);
}

bool log_mount(uint32_t *count, uint32_t *last_id) {
    next_row = 0;
    *last_id = 0;
    while (next_row < N_ROWS && row_at(next_row)->magic == ROW_MAGIC) {
        *last_id = row_at(next_row)->id;
        next_row++;
    }
    *count = next_row;
    /* the page after the last row must be blank, otherwise the log is damaged */
    return next_row == N_ROWS || row_at(next_row)->magic == 0xFFFFFFFFu;
}

uint32_t logbook_free_rows(void) { return N_ROWS - next_row; }

bool logbook_append(log_row_t *row) {
    if (next_row >= N_ROWS) return false;
    static uint8_t page[FLASH_PAGE_SIZE];
    row->magic = ROW_MAGIC;
    memset(page, 0xFF, sizeof page);
    memcpy(page, row, sizeof *row);

    uint32_t off = LOG_START + next_row * FLASH_PAGE_SIZE;
    uint32_t irq = save_and_disable_interrupts();   /* code runs from flash (XIP) */
    if (off % FLASH_SECTOR_SIZE == 0) flash_range_erase(off, FLASH_SECTOR_SIZE);
    flash_range_program(off, page, FLASH_PAGE_SIZE);
    restore_interrupts(irq);

    if (row_at(next_row)->magic != ROW_MAGIC) return false;   /* verify */
    next_row++;
    return true;
}

void logbook_erase(void) {
    uint32_t irq = save_and_disable_interrupts();
    flash_range_erase(LOG_START, LOG_FLASH_BYTES);
    restore_interrupts(irq);
    next_row = 0;
}

/* CSV text is built in a buffer so the same text goes to USB and the SD card */
#define CAT(...) do { if (n < cap) n += snprintf(buf + n, cap - n, __VA_ARGS__); } while (0)

size_t logbook_format_header(char *buf, size_t cap) {
    size_t n = 0;
    CAT("id,time_ms,type,label,known_conc,juice,conc_pct,confidence,s,gain,atime,astep");
    for (int i = 0; i < N_RAW; i++) CAT(",D%d", i);
    for (int i = 0; i < N_RAW; i++) CAT(",raw%d", i);
    CAT(",warnings,error\n");
    return n < cap ? n : cap - 1;
}

size_t logbook_format_row(char *buf, size_t cap, const log_row_t *r) {
    static const char *T[] = {"blank", "sample", "error"};
    size_t n = 0;
#define PF(v, fmt) do { if (isfinite(v)) CAT(fmt, (double)(v)); else CAT(","); } while (0)
    CAT("%lu,%lu,%s,%s", (unsigned long)r->id, (unsigned long)r->time_ms,
        r->type <= 2 ? T[r->type] : "?", r->label);
    PF(r->known_conc, ",%.3f");
    CAT(",%s", r->juice);
    PF(r->conc, ",%.2f");
    PF(r->confidence, ",%.3f");
    PF(r->s, ",%.4f");
    CAT(",%u,%u,%u", r->gain, r->atime, r->astep);
    for (int i = 0; i < N_RAW; i++) CAT(",%.1f", (double)r->dark[i]);
    for (int i = 0; i < N_RAW; i++) CAT(",%.1f", (double)r->raw[i]);
    CAT(",%lu,%u\n", (unsigned long)r->warnings, r->error_code);
#undef PF
    return n < cap ? n : cap - 1;
}

void logbook_print_header(FILE *f) {
    char buf[LOG_LINE_MAX];
    logbook_format_header(buf, sizeof buf);
    fputs(buf, f);
}

void logbook_print_row(FILE *f, const log_row_t *r) {
    char buf[LOG_LINE_MAX];
    logbook_format_row(buf, sizeof buf, r);
    fputs(buf, f);
}

void logbook_dump_csv(void) {
    printf("#LOG_BEGIN rows=%lu\n", (unsigned long)next_row);
    logbook_print_header(stdout);
    for (uint32_t i = 0; i < next_row; i++) logbook_print_row(stdout, row_at(i));
    printf("#LOG_END\n");
}
