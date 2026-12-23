#include "sd_log.h"
#include "config.h"
#include "ff.h"
#include "drivers/sd_spi.h"
#include "drivers/spi_bus.h"
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"

static FATFS fs;
static FIL   log_f, cal_f;
static bool  mounted, log_open, cal_open;
static sd_status_t status = SD_NO_CARD;

static void unmount(void) {
    if (log_open) f_close(&log_f);
    if (cal_open) f_close(&cal_f);
    log_open = cal_open = false;
    if (mounted) f_unmount("");
    mounted = false;
}

static bool write_str(FIL *f, const char *s) {
    UINT n = 0, len = (UINT)strlen(s);
    return f_write(f, s, len, &n) == FR_OK && n == len;
}

/* write a small file, read it back, compare, delete it */
static bool write_test(void) {
    FIL f;
    char w[40], r[40];
    snprintf(w, sizeof w, "spectro SD test %lu\n", (unsigned long)to_ms_since_boot(get_absolute_time()));
    if (f_open(&f, "SDTEST.TXT", FA_CREATE_ALWAYS | FA_WRITE | FA_READ) != FR_OK) return false;
    UINT n = 0;
    bool ok = write_str(&f, w) && f_sync(&f) == FR_OK && f_lseek(&f, 0) == FR_OK
              && f_read(&f, r, (UINT)strlen(w), &n) == FR_OK && n == strlen(w) && !memcmp(w, r, n);
    f_close(&f);
    f_unlink("SDTEST.TXT");
    return ok;
}

static sd_status_t fail_write(void) { unmount(); return status = SD_WRITE_FAIL; }

sd_status_t sd_mount(void) {
    unmount();
    switch (sd_spi_init()) {
    case SDC_OK: break;
    case SDC_NO_ANSWER: return status = spi_bus_card_detect() ? SD_NO_ANSWER : SD_NO_CARD;
    default:            return status = SD_NOT_STARTED;
    }
    FRESULT fr = f_mount(&fs, "", 1);
    if (fr == FR_NO_FILESYSTEM) return status = SD_NOT_FAT;
    if (fr != FR_OK) return status = SD_NOT_STARTED;
    mounted = true;
    if (!write_test()) return fail_write();

    if (f_open(&log_f, SD_LOG_FILE, FA_OPEN_APPEND | FA_WRITE) != FR_OK) return fail_write();
    log_open = true;
    if (f_size(&log_f) == 0) {                     /* new file: header first */
        char buf[LOG_LINE_MAX];
        logbook_format_header(buf, sizeof buf);
        if (!write_str(&log_f, buf) || f_sync(&log_f) != FR_OK) return fail_write();
    }
    return status = SD_OK;
}

sd_status_t sd_status(void) { return status; }
bool sd_log_ok(void) { return status == SD_OK; }

const char *sd_status_text(sd_status_t s) {
    static const char *T[] = {"OK", "no card", "no answer", "won't start", "not FAT32", "write fail"};
    return s <= SD_WRITE_FAIL ? T[s] : "?";
}

bool sd_log_append(const log_row_t *row) {
    if (!log_open && sd_mount() != SD_OK) return false;   /* card put in later: picked up here */
    char buf[LOG_LINE_MAX];
    logbook_format_row(buf, sizeof buf, row);
    if (write_str(&log_f, buf) && f_sync(&log_f) == FR_OK) return true;
    /* card pulled out, or a stale handle after a swap: one fresh mount, one more try */
    sd_status_t m = sd_mount();
    if (m == SD_OK && write_str(&log_f, buf) && f_sync(&log_f) == FR_OK) return true;
    if (m == SD_OK) fail_write();                  /* else: status says why (no card, ...) */
    return false;
}

bool sd_cal_open(char name[13]) {
    name[0] = '\0';
    if (!log_open && sd_mount() != SD_OK) return false;
    if (cal_open) { f_close(&cal_f); cal_open = false; }
    FILINFO fi;
    for (int i = 1; i <= 9999; i++) {
        char n[13];
        snprintf(n, sizeof n, SD_CAL_PREFIX "%04d.CSV", i);
        if (f_stat(n, &fi) == FR_NO_FILE) {
            if (f_open(&cal_f, n, FA_CREATE_NEW | FA_WRITE) != FR_OK) break;
            cal_open = true;
            strcpy(name, n);
            return true;
        }
    }
    fail_write();
    return false;
}

bool sd_cal_write(const char *line) {
    if (!cal_open) return false;
    if (write_str(&cal_f, line)) return true;
    fail_write();
    return false;
}

bool sd_cal_sync(void) {
    if (!cal_open) return false;
    if (f_sync(&cal_f) == FR_OK) return true;
    fail_write();
    return false;
}

void sd_cal_close(void) {
    if (cal_open) f_close(&cal_f);
    cal_open = false;
}
