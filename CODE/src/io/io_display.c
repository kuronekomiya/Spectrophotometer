/*
 * io_display.c - every message on the 96x64 colour OLED (drivers/ssd1331.c):
 * 8 lines of 16 characters, colour per line (red = error, yellow = warning,
 * green = OK, cyan = title). Each screen is also echoed over USB as "#OLEDn"
 * lines, so the wording can be checked with no screen attached.
 *
 * The screen cannot be detected by the Pico (it only receives), so at
 * start-up io_screen_test() shows colour bars: if you see them, it works.
 */
#include "user_io.h"
#include "config.h"
#include "drivers/ssd1331.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>

_Static_assert(SCREEN_LINES == OLED_LINES && SCREEN_CHARS == OLED_CHARS, "screen_t must match the OLED");

void screen_clear(screen_t *s) {
    memset(s, 0, sizeof *s);
    for (int r = 0; r < SCREEN_LINES; r++) s->colour[r] = COL_TEXT;
}

void screen_line(screen_t *s, int row, uint16_t colour, const char *fmt, ...) {
    if (row < 0 || row >= SCREEN_LINES) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s->line[row], sizeof s->line[row], fmt, ap);
    va_end(ap);
    s->colour[row] = colour;
}

/* word-wrap text over rows row..last_row; returns the first row not used */
int screen_wrap(screen_t *s, int row, int last_row, uint16_t colour, const char *t) {
    while (*t == ' ') t++;
    for (; row <= last_row && row < SCREEN_LINES && *t; row++) {
        int n = 0, cut = 0;
        while (t[n] && n < SCREEN_CHARS) { if (t[n] == ' ') cut = n; n++; }
        if (t[n] && t[n] != ' ' && cut > 0) n = cut;   /* break at the last space */
        screen_line(s, row, colour, "%.*s", n, t);
        t += n;
        while (*t == ' ') t++;
    }
    return row;
}

void io_screen(const screen_t *s) {
#if IO_USE_DISPLAY
    ssd1331_clear();
    for (int r = 0; r < SCREEN_LINES; r++)
        if (s->line[r][0]) ssd1331_text(r, 0, s->line[r], s->colour[r]);
    ssd1331_show();
#endif
    for (int r = 0; r < SCREEN_LINES; r++)
        if (s->line[r][0]) printf("#OLED%d %s\n", r + 1, s->line[r]);
}

void io_screen_test(void) {
#if IO_USE_DISPLAY
    ssd1331_clear();
    ssd1331_text(0, 0, "Spectro v" FIRMWARE_VERSION, C_CYAN);
    ssd1331_text(1, 0, "Screen test:", C_WHITE);
    ssd1331_text(2, 0, "red green blue", C_WHITE);
    ssd1331_fill(0, 26, 32, 18, C_RED);
    ssd1331_fill(32, 26, 32, 18, C_GREEN);
    ssd1331_fill(64, 26, 32, 18, C_BLUE);
    ssd1331_text(7, 0, "Starting...", C_YELLOW);
    ssd1331_show();
#endif
    printf("#OLED screen test: colour bars (red, green, blue) - check you can see them\n");
}

/* warnings into the empty rows from `row` down */
static void add_warnings(screen_t *s, int row, uint32_t w) {
    const char *t[SCREEN_LINES];
    int n = msg_warnings(w, t, SCREEN_LINES);
    for (int i = 0; i < n && row < SCREEN_LINES; row++)
        if (!s->line[row][0]) screen_line(s, row, COL_WARN, "%s", t[i++]);
}

static void disp_init(void) {
#if IO_USE_DISPLAY
    ssd1331_init();
#endif
    io_screen_test();
}

static void disp_notify(const payload_t *p) {
    screen_t s;
    screen_clear(&s);
    switch (p->event) {
    case EVT_READY:
        screen_line(&s, 0, COL_OK, "Ready");
        screen_line(&s, 2, COL_TEXT, "Insert water,");
        screen_line(&s, 3, COL_TEXT, "press Blank");
        screen_line(&s, 5, COL_TEXT, "Calibrated: %s", p->calibrated ? "yes" : "no");
        screen_line(&s, 6, COL_TEXT, "Log: %lu rows", (unsigned long)p->log_count);
        screen_line(&s, 7, p->sd_ok ? COL_OK : COL_WARN, "SD: %s", p->sd_text ? p->sd_text : "?");
        add_warnings(&s, 1, p->warnings & ~WARN_SD_UNAVAILABLE);
        break;
    case MSG_BLANK_STORED:
        screen_line(&s, 0, COL_OK, "Blank stored");
        screen_line(&s, 2, COL_TEXT, "Insert sample,");
        screen_line(&s, 3, COL_TEXT, "press Sample");
        screen_line(&s, 5, COL_TEXT, "gain code %u", p->gain);
        if (p->weak_mask) screen_line(&s, 6, COL_WARN, "Weak channels");
        add_warnings(&s, 6, p->warnings);
        break;
    case EVT_RESULT:
        if (p->is_calibration) {
            screen_line(&s, 0, COL_OK, "Cal. saved");
            screen_line(&s, 2, COL_TEXT, "%s", p->label ? p->label : "");
            if (isfinite(p->known_conc)) screen_line(&s, 3, COL_TEXT, "%.0f %% v/v", p->known_conc);
        } else {
            screen_line(&s, 0, COL_TITLE, "Result");
            screen_line(&s, 1, COL_TEXT, "%s", p->juice ? p->juice : "Not identified");
            if (isfinite(p->conc_pct)) screen_line(&s, 2, COL_TEXT, "%.0f %% juice", p->conc_pct);
            if (isfinite(p->confidence)) screen_line(&s, 3, COL_TEXT, "conf. %.0f %%", 100 * p->confidence);
        }
        add_warnings(&s, 4, p->warnings);
        break;
    case MSG_STRAY_LIGHT:
        screen_line(&s, 0, COL_WARN, "Close the lid");
        screen_wrap(&s, 2, 5, COL_TEXT, "Light gets in with the lamp off.");
        screen_line(&s, 7, COL_WARN, "Reading again...");
        break;
    case EVT_ERROR:
        screen_line(&s, 0, COL_ERROR, "%s", msg_code(p->code));
        screen_wrap(&s, 1, 6, COL_TEXT, msg_screen(p->code));
        if (p->fault)
            screen_line(&s, 7, COL_ERROR, "FAULT: restart");
        else if (msg_is_hardware(p->code))
            screen_line(&s, 7, COL_WARN, "Retry %d of %d", p->retries, HW_RETRY_MAX);
        else if (p->code >= ERR_SD_NO_CARD && p->code <= ERR_SD_WRITE)
            screen_line(&s, 7, COL_WARN, "Still measures");
        break;
    case EVT_STATUS:
        screen_line(&s, 0, COL_TITLE, "Status");
        if (p->has_blank) screen_line(&s, 1, COL_TEXT, "Blank: %lus old", (unsigned long)p->blank_age_s);
        else              screen_line(&s, 1, COL_WARN, "Blank: none");
        screen_line(&s, 2, COL_TEXT, "Log: %lu rows", (unsigned long)p->log_count);
        screen_line(&s, 3, COL_TEXT, "Free: %lu rows", (unsigned long)p->free_rows);
        screen_line(&s, 4, COL_TEXT, "Calibrated: %s", p->calibrated ? "yes" : "no");
        screen_line(&s, 5, p->sd_ok ? COL_OK : COL_WARN, "SD: %s", p->sd_text ? p->sd_text : "?");
        add_warnings(&s, 6, p->warnings & ~WARN_SD_UNAVAILABLE);
        break;
    default: return;
    }
    io_screen(&s);
}

const io_backend_t IO_DISPLAY = { "display", disp_init, NULL, disp_notify };
