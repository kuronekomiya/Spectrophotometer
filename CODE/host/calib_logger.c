/*
 * calib_logger.c - saves a CALIBRATE run from the spectrophotometer to files
 * on the laptop. Windows, macOS and Linux; plain C, no libraries.
 *
 *   calib_logger <port> [start_sample] [--no-start]
 *     Windows: calib_logger.exe COM5        macOS: ./calib_logger /dev/cu.usbmodem1101
 *
 * It opens the Pico's USB serial port, sends "CALIBRATE [start_sample]" and
 * then writes, in the current folder:
 *   calib_<date>_<time>.csv          every data row, in order (header once)
 *   calib_<date>_<time>_session.txt  EVERYTHING the device printed (prompts,
 *                                    settings "# meta", spectra, warnings),
 *                                    each line stamped with the laptop time
 * Everything is also shown in this window. Lines you type here (NEXT, REDO,
 * STATUS, ABORT, ...) are sent to the device; the buttons work as well.
 * Each line is flushed to disk as it arrives, so nothing is lost if the
 * cable is pulled. It exits after the run ends (CALEND) or with Ctrl+C.
 *
 * Close the VS Code Serial Monitor first: only one program can open the port.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <conio.h>
typedef HANDLE port_t;
#else
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/ioctl.h>
typedef int port_t;
#endif

/* ---------- serial port ---------- */

#ifdef _WIN32
static port_t port_open(const char *name) {
    char path[64];
    snprintf(path, sizeof path, "\\\\.\\%s", name);          /* needed for COM10 and above */
    HANDLE h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    DCB d = {0};
    d.DCBlength = sizeof d;
    GetCommState(h, &d);
    d.BaudRate = 115200; d.ByteSize = 8; d.Parity = NOPARITY; d.StopBits = ONESTOPBIT;
    d.fDtrControl = DTR_CONTROL_ENABLE;                      /* the Pico only sends when DTR is set */
    d.fRtsControl = RTS_CONTROL_ENABLE;
    d.fOutxCtsFlow = FALSE; d.fOutX = FALSE; d.fInX = FALSE;
    SetCommState(h, &d);
    COMMTIMEOUTS t = {0};
    t.ReadIntervalTimeout = MAXDWORD;
    t.ReadTotalTimeoutMultiplier = MAXDWORD;
    t.ReadTotalTimeoutConstant = 50;                         /* read returns after <= 50 ms */
    t.WriteTotalTimeoutConstant = 1000;
    SetCommTimeouts(h, &t);
    EscapeCommFunction(h, SETDTR);
    return h;
}
static int port_read(port_t h, char *buf, int n) {
    DWORD got = 0;
    if (!ReadFile(h, buf, (DWORD)n, &got, NULL)) return -1;
    return (int)got;
}
static void port_write(port_t h, const char *s) { DWORD w; WriteFile(h, s, (DWORD)strlen(s), &w, NULL); }
static void port_close(port_t h) { CloseHandle(h); }
#define PORT_BAD(h) ((h) == NULL)
#else
static port_t port_open(const char *name) {
    int fd = open(name, O_RDWR | O_NOCTTY);
    if (fd < 0) return -1;
    struct termios t;
    tcgetattr(fd, &t);
    cfmakeraw(&t);
    cfsetispeed(&t, B115200);
    cfsetospeed(&t, B115200);
    t.c_cflag |= CLOCAL | CREAD;
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    tcsetattr(fd, TCSANOW, &t);
    int dtr = TIOCM_DTR;
    ioctl(fd, TIOCMBIS, &dtr);                               /* the Pico only sends when DTR is set */
    return fd;
}
static int port_read(port_t fd, char *buf, int n) {
    fd_set r;
    FD_ZERO(&r);
    FD_SET(fd, &r);
    struct timeval tv = {0, 50000};
    if (select(fd + 1, &r, NULL, NULL, &tv) <= 0) return 0;
    int got = (int)read(fd, buf, (size_t)n);
    return got == 0 ? -1 : got;                              /* 0 after select = unplugged */
}
static void port_write(port_t fd, const char *s) { if (write(fd, s, strlen(s)) < 0) perror("write"); }
static void port_close(port_t fd) { close(fd); }
#define PORT_BAD(h) ((h) < 0)
#endif

/* ---------- keyboard: one typed line at a time, without blocking ---------- */

static char kb[128];
#ifdef _WIN32
static size_t kb_len;
#endif

static int keyboard_line(void) {          /* 1 = kb holds a complete line */
#ifdef _WIN32
    while (_kbhit()) {
        int ch = _getch();
        if (ch == '\r' || ch == '\n') { putchar('\n'); kb[kb_len] = 0; kb_len = 0; return 1; }
        if (ch == '\b') { if (kb_len) { kb_len--; printf("\b \b"); } continue; }
        if (kb_len + 1 < sizeof kb) { kb[kb_len++] = (char)ch; putchar(ch); }
    }
    return 0;
#else
    fd_set r;
    FD_ZERO(&r);
    FD_SET(0, &r);
    struct timeval tv = {0, 0};
    if (select(1, &r, NULL, NULL, &tv) <= 0) return 0;
    if (!fgets(kb, sizeof kb, stdin)) return 0;
    kb[strcspn(kb, "\r\n")] = 0;
    return 1;
#endif
}

/* ---------- main ---------- */

static void sleep_ms(int ms) {
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    usleep((useconds_t)ms * 1000);
#endif
}

static void stamp(char *buf, size_t n, const char *fmt) {
    time_t now = time(NULL);
    strftime(buf, n, fmt, localtime(&now));
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <port> [start_sample 1-5] [--no-start]\n"
                        "  Windows: %s COM5      macOS: %s /dev/cu.usbmodem1101\n", argv[0], argv[0], argv[0]);
        return 1;
    }
    const char *port_name = argv[1];
    int start = 1, send_start = 1;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--no-start")) send_start = 0;
        else start = atoi(argv[i]);
    }

    port_t port = port_open(port_name);
    if (PORT_BAD(port)) {
        fprintf(stderr, "Cannot open %s. Is the Pico plugged in, and the Serial Monitor closed?\n", port_name);
        return 1;
    }

    char base[64], csv_name[96], log_name[96];
    stamp(base, sizeof base, "calib_%Y%m%d_%H%M%S");
    snprintf(csv_name, sizeof csv_name, "%s.csv", base);
    snprintf(log_name, sizeof log_name, "%s_session.txt", base);
    FILE *csv = fopen(csv_name, "w"), *log = fopen(log_name, "w");
    if (!csv || !log) { fprintf(stderr, "Cannot create the output files in this folder.\n"); return 1; }
    printf("Saving data rows to   %s\nSaving everything to  %s\n", csv_name, log_name);
    printf("Type NEXT / REDO / STATUS / ABORT here, or use the buttons.\n\n");

    sleep_ms(1500);                                     /* let the Pico see the connection */
    if (send_start) {
        char cmd[32];
        snprintf(cmd, sizeof cmd, "CALIBRATE %d\n", start);
        port_write(port, cmd);
        fprintf(log, "[laptop] sent: %s", cmd);
    }

    char line[1024];
    size_t len = 0;
    long rows = 0;
    int header_done = 0, finished = 0;
    while (!finished) {
        char buf[512];
        int n = port_read(port, buf, sizeof buf);
        if (n < 0) { printf("\nThe device disconnected. Files are saved.\n"); break; }
        for (int i = 0; i < n; i++) {
            char ch = buf[i];
            if (ch == '\r') continue;
            if (ch != '\n') { if (len + 1 < sizeof line) line[len++] = ch; continue; }
            line[len] = 0;
            len = 0;

            char t[16];
            stamp(t, sizeof t, "%H:%M:%S");
            fprintf(log, "[%s] %s\n", t, line);
            fflush(log);

            if (!strncmp(line, "CALH,", 5)) {           /* header: written once per file */
                if (!header_done) { fprintf(csv, "%s\n", line + 5); fflush(csv); header_done = 1; }
                continue;
            }
            if (!strncmp(line, "CAL,", 4)) {            /* one data row */
                fprintf(csv, "%s\n", line + 4);
                fflush(csv);
                rows++;
                continue;                               /* rows go to the files, not the screen */
            }
            if (!strcmp(line, "CALEND")) { finished = 1; continue; }
            printf("%s\n", line);                       /* prompts, spectra, messages */
        }
        if (keyboard_line() && kb[0]) {
            char out[140];
            snprintf(out, sizeof out, "%s\n", kb);
            port_write(port, out);
            fprintf(log, "[laptop] sent: %s", out);
            fflush(log);
        }
    }
    printf("\n%ld data rows saved in %s\n", rows, csv_name);
    fclose(csv);
    fclose(log);
    port_close(port);
    return 0;
}
