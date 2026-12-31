#include "timmy65.h"

uint8_t disk_delete_disk(char *name)
{
    uint16_t sector;
    // cannot delete empty names
    if (!name[0]) return 0;
    sector = disk_find_disk(name);
    if (sector != 0xFFFF) {
        diskbuf[0] = 0xE5;
        sd_write_sector(disk_bank, sector, diskbuf);
        return 0;
    }
    return 1;
}
