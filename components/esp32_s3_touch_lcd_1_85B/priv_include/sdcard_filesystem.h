/* Creates the filesystem of the SD card. Needs only FatFs, so it also runs on a computer. */
#pragma once
#include "ff.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Replaces everything on the registered drive with one partition, FAT32 or FAT16 by size, and
 * gives it a name of 1 to 11 ASCII characters, kept in its letter case. No volume of the drive
 * may be mounted. work: a buffer of whole sectors, for a card one that suits DMA. */
FRESULT sdcard_create_filesystem(BYTE drive, const char *name, void *work, UINT size);

#ifdef __cplusplus
}
#endif
