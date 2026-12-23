#include "sdcard_filesystem.h"
#include <stdlib.h>
#include <string.h>
#include "diskio.h"

#define NAME_LENGTH 11
#define DATA_ALIGNMENT 8192 /* sectors: 4 MB, a multiple of the erase block of usual cards */

/* f_setlabel() turns the name into capitals, so the entry is written here. The root directory
 * is still empty: the name is its first entry. */
static FRESULT write_name(const FATFS *fs, const char *name, BYTE *sector)
{
    const LBA_t root = fs->fs_type == FS_FAT32
        ? fs->database + (LBA_t)fs->csize * (fs->dirbase - 2) : fs->dirbase;
    if (disk_read(fs->pdrv, sector, root, 1) != RES_OK) return FR_DISK_ERR;
    memset(sector, ' ', NAME_LENGTH);
    memcpy(sector, name, strlen(name));
    sector[NAME_LENGTH] = 0x08; /* attribute: volume name */
    if (disk_write(fs->pdrv, sector, root, 1) != RES_OK) return FR_DISK_ERR;
    return disk_ioctl(fs->pdrv, CTRL_SYNC, NULL) == RES_OK ? FR_OK : FR_DISK_ERR;
}

FRESULT sdcard_create_filesystem(BYTE drive, const char *name, void *work, UINT size)
{
    if (!name[0] || strlen(name) > NAME_LENGTH) return FR_INVALID_PARAMETER;
    const char path[] = {(char)('0' + drive), ':', 0};
    if (size < 2 * FF_MIN_SS) return FR_INVALID_PARAMETER;
    /* f_mkfs() writes the partition table last. Without the old one, a format that stops half way
     * leaves a card that does not mount, not one that mounts with damaged data. The second sector
     * holds the header of a GPT, which f_mkfs() would leave behind. */
    memset(work, 0, 2 * FF_MIN_SS);
    if (disk_initialize(drive) & STA_NOINIT) return FR_NOT_READY;
    if (disk_write(drive, work, 0, 2) != RES_OK) return FR_DISK_ERR;
    /* The drive has no fixed partition number, so f_mkfs() writes a new partition table. */
    const MKFS_PARM options = {.fmt = FM_FAT | FM_FAT32, .n_fat = 2, .align = DATA_ALIGNMENT};
    FRESULT result = f_mkfs(path, &options, work, size);
    if (result != FR_OK) return result;

    FATFS *fs = calloc(1, sizeof(*fs));
    if (!fs) return FR_NOT_ENOUGH_CORE;
    result = f_mount(fs, path, 1);
    if (result == FR_OK) result = write_name(fs, name, work);
    f_mount(NULL, path, 0);
    free(fs);
    return result;
}
