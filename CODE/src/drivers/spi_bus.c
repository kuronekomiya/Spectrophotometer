#include "spi_bus.h"
#include "config.h"
#include "pico/stdlib.h"
#include "hardware/spi.h"

static bool ready;

static void out_high(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, 1);
}

void spi_bus_init(void) {
    if (ready) return;
    out_high(OLED_CS_PIN);                /* CS high before the clock starts */
    out_high(SD_CS_PIN);
    out_high(OLED_DC_PIN);
    out_high(OLED_RST_PIN);
    spi_init(DISP_SPI_PORT, SD_SPI_HZ_INIT);
    spi_set_format(DISP_SPI_PORT, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);   /* mode 0 */
    gpio_set_function(DISP_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(DISP_MOSI_PIN, GPIO_FUNC_SPI);
    gpio_set_function(DISP_MISO_PIN, GPIO_FUNC_SPI);
    gpio_pull_up(DISP_MISO_PIN);          /* MISO floats while no card answers */
    gpio_init(SD_CD_PIN);
    gpio_set_dir(SD_CD_PIN, GPIO_IN);
    gpio_pull_up(SD_CD_PIN);
    ready = true;
}

void spi_bus_deselect(void) {
    gpio_put(OLED_CS_PIN, 1);
    gpio_put(SD_CS_PIN, 1);
    uint8_t ff = 0xFF;
    spi_write_blocking(DISP_SPI_PORT, &ff, 1);
}

void spi_bus_set_hz(uint32_t hz) { spi_bus_init(); spi_set_baudrate(DISP_SPI_PORT, hz); }

void spi_bus_select(int cs_pin, uint32_t hz) {
    spi_bus_init();
    gpio_put(cs_pin == OLED_CS_PIN ? SD_CS_PIN : OLED_CS_PIN, 1);
    spi_set_baudrate(DISP_SPI_PORT, hz);
    gpio_put(cs_pin, 0);
}

void spi_bus_write(const uint8_t *b, size_t n) { spi_write_blocking(DISP_SPI_PORT, b, n); }

void spi_bus_read(uint8_t *b, size_t n) { spi_read_blocking(DISP_SPI_PORT, 0xFF, b, n); }

uint8_t spi_bus_xfer(uint8_t b) {
    uint8_t r;
    spi_write_read_blocking(DISP_SPI_PORT, &b, &r, 1);
    return r;
}

int  spi_bus_cd_level(void) { spi_bus_init(); return gpio_get(SD_CD_PIN); }
bool spi_bus_card_detect(void) { return spi_bus_cd_level() == SD_CD_CARD_IN_LEVEL; }
