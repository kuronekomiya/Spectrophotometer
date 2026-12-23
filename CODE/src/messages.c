#include "messages.h"
#include "ctx.h"

static const struct { const char *code, *text, *screen; bool hw; } M[ERR_COUNT] = {
    [ERR_NONE]             = {"NONE", "OK.", "OK.", false},
    [ERR_NO_BLANK]         = {"NO_BLANK", "Measure a water blank first.",
                              "Measure a water blank first: insert water, press Blank.", false},
    [ERR_BAD_CMD]          = {"BAD_CMD", "Unknown command. Use BLANK, SAMPLE, STATUS, LOG, HWTEST or CALIBRATE.",
                              "Unknown command from the laptop.", false},
    [ERR_SATURATED]        = {"SATURATED", "Sample brighter than the blank: check the cuvette is in and the lid closed, then retake the blank.",
                              "Sample brighter than blank. Check cuvette and lid, retake blank.", false},
    [ERR_GAIN_LIMIT]       = {"GAIN_LIMIT", "Light level outside the sensor range: check the lamp and the cuvette.",
                              "Light outside sensor range. Check lamp and cuvette.", false},
    [ERR_BLANK_WEAK]       = {"BLANK_WEAK", "Blank too dim (lamp off or blocked?): check the lamp lights up and the cuvette is clean water. Blank not stored.",
                              "Blank too dim. Check lamp is on and cuvette is clean water.", false},
    [ERR_TOO_DILUTE]       = {"TOO_DILUTE", "Sample too dilute to identify.",
                              "Sample too dilute to identify.", false},
    [ERR_UNKNOWN]          = {"UNKNOWN", "Juice not recognised: not one of the calibrated juices.",
                              "Juice not recognised.", false},
    [ERR_STRAY_LIGHT]      = {"STRAY_LIGHT", "Light is getting in with the lamp off: close the lid and measure again.",
                              "Light gets in with lamp off. Close the lid, measure again.", false},
    [ERR_UNEXPECTED_VALUE] = {"UNEXPECTED_VALUE", "Reading out of range (saturated, or lit below dark): check the cuvette and lid, then measure again.",
                              "Reading out of range. Check cuvette and lid, measure again.", false},
    [ERR_SD_NO_CARD]       = {"SD_NO_CARD", "No SD card: insert a FAT32 microSD card. Readings are kept in flash until then.",
                              "No SD card. Insert a FAT32 card. Readings kept in flash.", false},
    [ERR_SD_NO_ANSWER]     = {"SD_NO_ANSWER", "SD card does not answer: check SDCS (GP6), MISO (GP12), MOSI (GP11), SCK (GP10) and that the card is pushed in.",
                              "SD card no answer. Check card is in, SDCS MISO MOSI SCK wires.", false},
    [ERR_SD_NOT_STARTED]   = {"SD_NOT_STARTED", "SD card answered but would not start: try another card.",
                              "SD card would not start. Try another card.", false},
    [ERR_SD_NOT_FAT]       = {"SD_NOT_FAT", "SD card is not formatted: format it as FAT32 on a laptop.",
                              "SD card not FAT32. Format it on a laptop.", false},
    [ERR_SD_WRITE]         = {"SD_WRITE", "Could not write to the SD card (full, locked or removed). Readings are kept in flash.",
                              "SD write failed: card full, locked or out. Kept in flash.", false},
    [ERR_SENSOR_NOT_FOUND] = {"SENSOR_NOT_FOUND", "Sensor not found: check its four wires.",
                              "Sensor not found. Check its 4 wires: SDA GP20, SCL GP21.", true},
    [ERR_DEVICE_ID]        = {"DEVICE_ID", "Wrong chip on the sensor bus.",
                              "Wrong chip on the sensor bus.", true},
    [ERR_SENSOR_CONFIG]    = {"SENSOR_CONFIG", "Sensor did not accept its settings.",
                              "Sensor did not accept its settings.", true},
    [ERR_RESET]            = {"RESET", "Sensor did not restart.",
                              "Sensor did not restart.", true},
    [ERR_I2C_COMMS]        = {"I2C_COMMS", "Lost contact with the sensor.",
                              "Lost contact with the sensor. Check its wires.", true},
    [ERR_FLASH]            = {"FLASH", "Log memory problem.",
                              "Log memory (flash) problem.", true},
    [ERR_NO_LAMP]          = {"NO_LAMP", "Lamp gives no light: the sensor sees no change when the lamp is switched on. Check the LED, the 2N3904 transistor and the GP0 wire (pin 1).",
                              "Lamp gives no light. Check LED, transistor, GP0.", false},
};

const char *msg_code(error_code_t e)   { return e < ERR_COUNT ? M[e].code : "?"; }
const char *msg_text(error_code_t e)   { return e < ERR_COUNT ? M[e].text : "?"; }
const char *msg_screen(error_code_t e) { return e < ERR_COUNT ? M[e].screen : "?"; }
bool msg_is_hardware(error_code_t e)   { return e < ERR_COUNT && M[e].hw; }

int msg_warnings(uint32_t w, const char *out[], int max) {
    static const struct { uint32_t bit; const char *txt; } W[] = {
        {WARN_SD_UNAVAILABLE, "SD: not saved"},
        {WARN_NOT_SAVED,      "Flash: not saved"},
        {WARN_STRAY_LIGHT,    "Stray light"},
        {WARN_LOG_CORRUPT,    "Flash log bad"},
        {WARN_WEAK_CH,        "Weak channels"},
        {WARN_TOO_DARK,       "Sample too dark"},
        {WARN_OUT_OF_RANGE,   "Out of cal range"},
        {WARN_CONC_UNRELIABLE, "Conc. uncertain"},
        {WARN_TOO_DILUTE,     "Too dilute"},
        {WARN_UNKNOWN,        "Unknown juice"},
    };
    int n = 0;
    for (unsigned i = 0; i < sizeof W / sizeof W[0] && n < max; i++)
        if (w & W[i].bit) out[n++] = W[i].txt;
    return n;
}
