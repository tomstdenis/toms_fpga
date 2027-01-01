#include "timmy65.h"

uint8_t diskbuf[512];
uint8_t disk_bank = 2; /* default bank 2 */

static uint8_t is_data_name(const char *name)
{
    return (name && name[0] == '~') ? 1u : 0u;
}

static uint32_t region_start(const char *name)
{
    return is_data_name(name) ? DATA_BASE_SECTOR : 0UL;
}

static uint32_t region_limit(const char *name)
{
    /* App region is capped at 256 bootable slots; data region runs up to card end (if known) */
    if (!is_data_name(name)) {
        return DATA_BASE_SECTOR;
    }
    if (sd_sectors > DATA_BASE_SECTOR + DISK_SECTORS) {
        return sd_sectors - DISK_SECTORS;
    }
    return 0xFFFFFF00UL;
}

uint8_t disk_init_data_region(void)
{
    memset(diskbuf, 0, sizeof(diskbuf));
    sd_write_sector(disk_bank, DATA_BASE_SECTOR, diskbuf);
    return 0;
}

uint32_t disk_find_disk(const char *name)
{
    uint32_t sector;
    uint32_t start = region_start(name);
    uint32_t limit = region_limit(name);
    uint8_t  want_free = (name[0] == '\0' || (name[0] == '~' && name[1] == 0)) ? 1u : 0u;

    for (sector = start; sector < limit; sector += DISK_SECTORS) {
        sd_read_sector(disk_bank, sector, diskbuf);

        if (!want_free) {
            if (diskbuf[0] == 0x00u) return DISK_INVALID_SECTOR; /* end of region */
            if (diskbuf[0] == 0xE5u) continue;                    /* tombstone */
        } else {
            if (diskbuf[0] == 0x00u || diskbuf[0] == 0xE5u) return sector;
        }

        diskbuf[31] = 0;
        if (!want_free && strcmp((char *)diskbuf, name) == 0) {
            return sector;
        }
    }
    return DISK_INVALID_SECTOR;
}

uint32_t disk_create_disk(const char *name)
{
    uint32_t sector;
    uint8_t  x;
    uint8_t  was_end;

    if (!name || !name[0]) return DISK_INVALID_SECTOR;

    sector = disk_find_disk(name[0] == '~' ? "~" : "");
    if (sector == DISK_INVALID_SECTOR) return DISK_INVALID_SECTOR;

    /* disk_find_disk("") left the candidate sector in diskbuf */
    was_end = (diskbuf[0] == 0x00u) ? 1u : 0u;

    memset(diskbuf, 0, 32);
    for (x = 0; name[x] && x < 31u; x++) {
        diskbuf[x] = (uint8_t)name[x];
    }
    diskbuf[31] = 0;
    sd_write_sector(disk_bank, sector, diskbuf);

    /* Push the end-of-directory sentinel forward when claiming a 0x00 slot */
    if (was_end && (sector + DISK_SECTORS) < region_limit(name)) {
        memset(diskbuf, 0, sizeof(diskbuf));
        sd_write_sector(disk_bank, sector + DISK_SECTORS, diskbuf);
    }

    return sector;
}

uint8_t disk_delete_disk(const char *name)
{
    uint32_t sector;
    if (!name || !name[0]) return 1;

    sector = disk_find_disk(name);
    if (sector != DISK_INVALID_SECTOR) {
        sd_read_sector(disk_bank, sector, diskbuf);
        diskbuf[0] = 0xE5u;
        sd_write_sector(disk_bank, sector, diskbuf);
        return 0;
    }
    return 1;
}

