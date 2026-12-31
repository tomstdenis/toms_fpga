#include "timmy65.h"

uint16_t disk_read_buf(uint32_t base_sector, uint32_t offset, uint8_t *dst, uint16_t len)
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

        sd_read_sector(disk_bank, sec, diskbuf);
        memcpy(dst + done, diskbuf + off, chunk);
        done += chunk;
    }
    return done;
}
