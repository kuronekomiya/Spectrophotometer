/*
 * diskio.c - connects FatFs (lib/fatfs) to the SD card driver (drivers/sd_spi.c).
 * One drive (0) = the microSD card.
 */
#include "ff.h"
#include "diskio.h"
#include "drivers/sd_spi.h"

DSTATUS disk_status(BYTE pdrv) {
    return pdrv == 0 && sd_spi_ready() ? 0 : STA_NOINIT;
}

DSTATUS disk_initialize(BYTE pdrv) {
    if (pdrv != 0) return STA_NOINIT;
    if (!sd_spi_ready()) sd_spi_init();
    return disk_status(pdrv);
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !sd_spi_ready()) return RES_NOTRDY;
    return sd_spi_read(buff, sector, count) ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !sd_spi_ready()) return RES_NOTRDY;
    return sd_spi_write(buff, sector, count) ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    (void)buff;
    if (pdrv != 0 || !sd_spi_ready()) return RES_NOTRDY;
    if (cmd == CTRL_SYNC) return sd_spi_sync() ? RES_OK : RES_ERROR;
    return RES_PARERR;                         /* nothing else is needed (no f_mkfs) */
}
