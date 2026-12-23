/*
 * sd_spi.h - microSD card in SPI mode on the shared SPI1 bus (spi_bus.c).
 * 512-byte blocks; SDSC, SDHC and SDXC cards. Used by FatFs (storage/diskio.c).
 */
#ifndef SD_SPI_H
#define SD_SPI_H
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SDC_OK = 0,
    SDC_NO_ANSWER,      /* CMD0 got no reply: no card, or a wire (MISO / MOSI / SCK / SDCS / power) */
    SDC_NOT_STARTED,    /* the card answered but never finished starting up */
    SDC_UNSUPPORTED,    /* very old or damaged card */
} sdc_status_t;

sdc_status_t sd_spi_init(void);
bool sd_spi_ready(void);                 /* initialised and no read/write has failed since */
bool sd_spi_read(uint8_t *buf, uint32_t sector, uint32_t count);
bool sd_spi_write(const uint8_t *buf, uint32_t sector, uint32_t count);
bool sd_spi_sync(void);                  /* wait until the card has finished writing */
#endif
