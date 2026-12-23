/*
 * io_usb.c - commands in and JSON messages out over the USB serial link.
 *
 * Input, one per line, either JSON or plain words (case-insensitive):
 *   {"cmd":"BLANK"}                         BLANK
 *   {"cmd":"SAMPLE"}                        SAMPLE
 *   {"cmd":"SAMPLE","label":"D1"}           SAMPLE D1          reference calibration
 *   {"cmd":"SAMPLE","label":"orange","conc":20}  SAMPLE orange 20  juice calibration
 *   {"cmd":"STATUS"}  {"cmd":"LOG"}  {"cmd":"ERASE_LOG"}
 *   {"cmd":"HWTEST"}                        HWTEST             wiring check (lamp, INT, sensor)
 *   CALIBRATE [n]     guided calibration-data run (from sample n, default 1)
 *   during it: NEXT (= SAMPLE / Sample button), REDO (= BLANK / Blank button), ABORT
 * Output: one JSON object per line. BLANK_STORED and RESULT also carry the
 * reading itself ("dark", "raw": 18 averaged counts each, read-out order
 * FZ FY FXL NIR VIS VIS F2 F3 F4 F6 VIS VIS F1 F7 F8 F5 VIS VIS; gain_code,
 * atime, astep) for host/collect_spectra.py. Anything else printed (the CSV from LOG,
 * lines starting with '#') is not JSON, so the laptop app can skip it.
 */
#include "user_io.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include "pico/stdlib.h"

static char line[128];
static size_t len;

static void upper(char *s) { for (; *s; s++) *s = (char)toupper((unsigned char)*s); }

/* value of "key": in a flat JSON object, copied into out (string or number) */
static bool json_get(const char *js, const char *key, char *out, size_t n) {
    char pat[24];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(js, pat);
    if (!p) return false;
    p = strchr(p + strlen(pat), ':');
    if (!p) return false;
    p++;
    while (*p == ' ') p++;
    bool quoted = *p == '"';
    if (quoted) p++;
    size_t i = 0;
    while (*p && i + 1 < n && (quoted ? *p != '"' : (*p != ',' && *p != '}' && *p != ' '))) out[i++] = *p++;
    out[i] = '\0';
    return i > 0;
}

static void parse(const char *s, command_t *c) {
    char cmd[16] = "", a[LABEL_LEN] = "", b[16] = "";
    c->label[0] = '\0';
    c->conc = NAN;
    c->arg = 1;
    if (s[0] == '{') {
        json_get(s, "cmd", cmd, sizeof cmd);
        json_get(s, "label", a, sizeof a);
        json_get(s, "conc", b, sizeof b);
    } else {
        sscanf(s, "%15s %15s %15s", cmd, a, b);
    }
    upper(cmd);
    if      (!strcmp(cmd, "BLANK"))     c->kind = CMD_BLANK;
    else if (!strcmp(cmd, "SAMPLE"))    c->kind = CMD_SAMPLE;
    else if (!strcmp(cmd, "STATUS"))    c->kind = CMD_STATUS;
    else if (!strcmp(cmd, "LOG"))       c->kind = CMD_LOG;
    else if (!strcmp(cmd, "ERASE_LOG")) c->kind = CMD_ERASE_LOG;
    else if (!strcmp(cmd, "HWTEST"))    c->kind = CMD_HW_TEST;
    else if (!strcmp(cmd, "CALIBRATE")) c->kind = CMD_CALIBRATE;
    else if (!strcmp(cmd, "NEXT"))      c->kind = CMD_SAMPLE;
    else if (!strcmp(cmd, "REDO"))      c->kind = CMD_BLANK;
    else if (!strcmp(cmd, "ABORT"))     c->kind = CMD_ABORT;
    else if (!strcmp(cmd, "RESET"))     c->kind = CMD_RESET;
    else                                c->kind = CMD_BAD;
    if (c->kind == CMD_CALIBRATE && a[0]) c->arg = atoi(a);
    if (c->kind == CMD_SAMPLE) {
        strncpy(c->label, a, LABEL_LEN - 1);
        c->label[LABEL_LEN - 1] = '\0';
        if (b[0]) c->conc = strtof(b, NULL);
    }
}

static bool usb_poll(command_t *c) {
    int ch;
    while ((ch = getchar_timeout_us(0)) != PICO_ERROR_TIMEOUT) {
        if (ch == '\r' || ch == '\n') {
            if (!len) continue;
            line[len] = '\0';
            len = 0;
            parse(line, c);
            return true;
        }
        if (len + 1 < sizeof line) line[len++] = (char)ch;
    }
    return false;
}

static void jf(const char *key, float v) {
    if (isfinite(v)) printf(",\"%s\":%.4g", key, v); else printf(",\"%s\":null", key);
}

static void jarr(const char *key, const float *v, int n) {
    printf(",\"%s\":[", key);
    for (int k = 0; k < n; k++) printf(k ? ",%.1f" : "%.1f", v[k]);
    printf("]");
}

static void usb_notify(const payload_t *p) {
    static const char *EV[] = {"NONE", "READY", "BLANK_STORED", "RESULT", "STATUS", "ERROR", "LOG", "STRAY_LIGHT"};
    if (p->event == EVT_LOG) return;            /* the CSV itself was already printed */
    printf("{\"event\":\"%s\",\"id\":%lu,\"time_ms\":%lu,\"warnings\":%lu",
           EV[p->event], (unsigned long)p->id, (unsigned long)p->time_ms, (unsigned long)p->warnings);
    switch (p->event) {
    case EVT_RESULT:
        if (p->is_calibration) {
            printf(",\"calibration\":true,\"label\":\"%s\"", p->label);
            jf("known_conc", p->known_conc);
        }
        printf(",\"juice\":%s%s%s", p->juice ? "\"" : "", p->juice ? p->juice : "null", p->juice ? "\"" : "");
        if (p->best_guess) printf(",\"best_guess\":\"%s\"", p->best_guess);
        jf("conc_pct", p->conc_pct);
        jf("confidence", p->confidence); jf("s", p->s);
        printf(",\"A\":[");
        for (int k = 0; k < N_A; k++) printf(k ? ",%.4f" : "%.4f", p->A[k]);
        printf("]");
        break;
    case MSG_BLANK_STORED:
        printf(",\"gain\":%u,\"weak_channels\":[", p->gain);
        for (int k = 0, first = 1; k < N_A; k++)
            if (p->weak_mask & (1u << k)) { printf(first ? "\"%s\"" : ",\"%s\"", CH[k].name); first = 0; }
        printf("]");
        break;
    case MSG_STRAY_LIGHT:
        printf(",\"message\":\"Close the lid: light reaches the sensor with the lamp off. Reading again in 2 s.\"");
        break;
    case EVT_ERROR:
        printf(",\"code\":\"%s\",\"message\":\"%s\",\"state\":\"%s\",\"retries\":%d,\"fault\":%s",
               msg_code(p->code), msg_text(p->code), p->state, p->retries, p->fault ? "true" : "false");
        break;
    case EVT_STATUS:
    case EVT_READY:
        printf(",\"has_blank\":%s,\"blank_age_s\":%lu,\"log_count\":%lu,\"free_rows\":%lu,\"calibrated\":%s,\"juices\":%d,\"sd\":%s",
               p->has_blank ? "true" : "false", (unsigned long)p->blank_age_s, (unsigned long)p->log_count,
               (unsigned long)p->free_rows, p->calibrated ? "true" : "false", p->n_juice, p->sd_ok ? "true" : "false");
        break;
    default: break;
    }
    if (p->raw && p->dark) {                    /* full reading: 18 values in read-out order (channels.h) */
        printf(",\"gain_code\":%u,\"atime\":%u,\"astep\":%u", p->gain_code, p->atime, p->astep);
        jarr("dark", p->dark, N_RAW);
        jarr("raw", p->raw, N_RAW);
    }
    printf("}\n");
}

const io_backend_t IO_USB = { "usb", NULL, usb_poll, usb_notify };
