#include "timmy65.h"

uint16_t disk_create_disk(char *name)
{
    uint16_t sector;
    // cannot create empty names
    if (!name[0]) return 0xFFFF;
    sector = disk_find_disk("");
    if (sector != 0xFFFF) {
        uint8_t x;
        for (x = 0; name[x] && x < 31; x++) {
            diskbuf[x] = name[x];
        }
        diskbuf[x] = 0;
        sd_write_sector(disk_bank, sector, diskbuf);
    }
    return sector;
}