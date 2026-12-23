#include "user_io.h"
#include "config.h"

static const io_backend_t *const BACKENDS[] = {
#if IO_USE_USB
    &IO_USB,
#endif
#if IO_USE_LED
    &IO_LED,
#endif
#if IO_USE_BUTTONS
    &IO_BUTTONS,
#endif
    &IO_DISPLAY,              /* OLED if IO_USE_DISPLAY, "#OLEDn" echo over USB either way */
};
#define N_BACKENDS (sizeof BACKENDS / sizeof BACKENDS[0])

void io_init(void) {
    for (unsigned i = 0; i < N_BACKENDS; i++)
        if (BACKENDS[i]->init) BACKENDS[i]->init();
}

bool io_poll(command_t *cmd) {
    for (unsigned i = 0; i < N_BACKENDS; i++)
        if (BACKENDS[i]->poll && BACKENDS[i]->poll(cmd)) return true;
    return false;
}

void io_notify(const payload_t *p) {
    for (unsigned i = 0; i < N_BACKENDS; i++)
        if (BACKENDS[i]->notify) BACKENDS[i]->notify(p);
}
