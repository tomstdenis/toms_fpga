#include "timmy65.h"

uint16_t disk_write_buf(uint32_t base_sector, uint32_t offset, const uint8_t *src, uint16_t len)
{
    uint16_t done = 0;
    const uint32_t max_bytes = 95UL * 512UL;

    if (offset >= max_bytes || len == 0) return 0;
    if ((uint32_t)len > max_bytes - offset) {
        len = (uint16_t)(max_bytes - offset);
    }

    while (done < len) {
        uint32_t pos = offset + done;
        uint32_t sec = (uint32_t)(base_sector + 1UL + (pos >> 9));
        uint16_t off = (uint16_t)(pos & 511u);
        uint16_t chunk = 512u - off;

        if (chunk > (len - done)) chunk = len - done;

        if (off != 0 || chunk != 512u) {
            sd_read_sector(disk_bank, sec, diskbuf);
        }
        memcpy(diskbuf + off, src + done, chunk);
        sd_write_sector(disk_bank, sec, diskbuf);
        done += chunk;
    }
    return done;
}