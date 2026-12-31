#include "timmy65.h"

static uint8_t diskbuf[512];
uint8_t disk_bank = 2; // default bank2

uint16_t disk_find_disk(char *name)
{
    uint16_t sector;
    
    for (sector = 0; sector < (256u * 96); sector += 96) {
        sd_read_sector(disk_bank, sector, diskbuf);
        if (name[0]) {
            if (!diskbuf[0]) return 0xFFFF; // end of directory
            if (diskbuf[0] == 0xE5) continue; // deleted entry
        } else {
            // searching for a free sector
            if (!diskbuf[0] || diskbuf[0] == 0xE5) return sector;
        }
        diskbuf[31] = 0; // force to 32 byte string
        if (!strcmp(diskbuf, name)) return sector;
    }
    return 0xFFFF;
}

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