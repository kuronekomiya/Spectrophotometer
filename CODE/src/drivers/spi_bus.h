/*
 * spi_bus.h - SPI1 shared by the colour OLED and the SD card (one breakout).
 * Both chip selects are plain GPIOs, idle high; only one is ever low.
 * Each device sets its own clock when it takes the bus (OLED ~6 MHz,
 * SD 400 kHz while waking up, then 12 MHz).
 */
#ifndef SPI_BUS_H
#define SPI_BUS_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

void spi_bus_init(void);                 /* SPI1 pins, both CS high, OLED RST high, CD input */
void spi_bus_select(int cs_pin, uint32_t hz);   /* deselects the other device first */
void spi_bus_set_hz(uint32_t hz);        /* clock only, chip selects unchanged */
void spi_bus_deselect(void);             /* both CS high, plus 8 clocks so the SD card lets go of MISO */
void spi_bus_write(const uint8_t *b, size_t n);
void spi_bus_read(uint8_t *b, size_t n);  /* clocks out 0xFF */
uint8_t spi_bus_xfer(uint8_t b);         /* write one byte, return the byte read */
bool spi_bus_card_detect(void);          /* CD pin says a card is in (SD_CD_CARD_IN_LEVEL) */
int  spi_bus_cd_level(void);             /* raw CD pin level, for HWTEST */
#endif
