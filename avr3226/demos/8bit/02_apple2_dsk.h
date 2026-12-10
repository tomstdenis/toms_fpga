#if !defined(APPLE2_DSK_H) && defined(ENABLE)
#define APPLE2_DSK_H

#ifdef APPLE2_DSK_BASE

struct {
    uint8_t htrack,             // which half track are we on
            sector,             // which sector  are we on
            last_phase,         // last phase that was switched on
            restart_read;       // Does the next read need to restart because we moved tracks?
    uint16_t
            sector_offset;      // where in the sector are we (out of 512)
    uint32_t
            disk_sector_start;  // where does the disk start on the SD card
} apple2_dsk = { 0 };

void apple2_dsk_switch(uint16_t disk)
{
    memset(&apple2_dsk, 0, sizeof apple2_dsk);
    apple2_dsk.restart_read      = 1;
    apple2_dsk.disk_sector_start = (uint32_t)disk * 560;  // # of sectors per disk image
}

void apple2_dsk_phase(uint16_t phase)
{
    // only react to odd addresses (ON)
    if (!(phase & 1)) return;
    // now a shift right to get the phase num
    phase >>= 1;
    if (((apple2_dsk.last_phase + 1) & 3) == phase) {
        if (apple2_dsk.htrack < 68) {
            ++apple2_dsk.htrack;
        }
    } else if (((apple2_dsk.last_phase + 3) & 3) == phase) {
        if (apple2_dsk.htrack) {
            --apple2_dsk.htrack;
        }
    }
    apple2_dsk.last_phase    = phase;
    apple2_dsk.restart_read  = 1;            // changing track means we should restart reading sectors
    apple2_dsk.sector        = 0;
    apple2_dsk.sector_offset = 0;
    Serial.print("DSK: htrack = "); Serial.println(apple2_dsk.htrack, DEC);
}

uint8_t apple2_dsk_next_byte(void)
{
    if (apple2_dsk.sector_offset == 512 || apple2_dsk.restart_read) {
        if (!apple2_dsk.restart_read) {
            // we hit the end of a sector
            apple2_dsk.sector_offset = 0;
            apple2_dsk.sector = (apple2_dsk.sector + 1) & 0xF;
        }
        apple2_dsk.restart_read = 0;
        // TODO: 
        // cache_reuse()
        // read from disk_sector_start + (htrack/2) * 16 + sector
        // read sector into memory
        // blast it out to SRAM at MEM_PAGE_APPLE2_DSK
        // re init the cache
    }
    // return the sector byte from SRAM
    Serial.print("DSK: read from track = ");
    Serial.print(apple2_dsk.htrack >> 1, DEC);
    Serial.print(", sector = ");
    Serial.print(apple2_dsk.sector >> 1, DEC);
    Serial.print(", sectoroff = ");
    Serial.println(apple2_dsk.sector_offset >> 1, DEC);
    return mem_read_byte(MEM_PAGE_APPLE2_DSK + apple2_dsk.sector_offset++);
}

uint8_t read_apple2_dsk(uint16_t addr) {
    switch ((addr - APPLE2_DSK_BASE) & 0xF) { // Masking for 0xC0xx
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
        case 7: apple2_dsk_phase(addr); return 0x00;
        case 0xC: return apple2_dsk_next_byte();        // read data latch
    }
    return 0;
}

void write_apple2_dsk(uint16_t addr, uint8_t data)
{
    switch ((addr - APPLE2_DSK_BASE) & 0xF) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
        case 7: apple2_dsk_phase(addr);
    }
}

#endif

#endif