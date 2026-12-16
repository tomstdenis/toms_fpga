#if !defined(APPLE2_DSK_H) && defined(ENABLE)
#define APPLE2_DSK_H

#ifdef APPLE2_DSK_BASE

struct {
    uint8_t htrack,             // which half track are we on
            sector,             // which sector  are we on
            last_phase,         // last phase that was switched on
            restart_read;       // Does the next read need to restart because we moved tracks?
    uint32_t
            sector_offset;      // where in the sector are we (out of 512)
    uint32_t
            disk_sector_start;  // where does the disk start on the SD card
} apple2_dsk = { 0 };

#ifdef HOSTPC
#define SD_DSK_START_SECTOR 0
#else
#define SD_DSK_START_SECTOR (0x10000UL>>9)                // DSK images start after the ROM
#endif

void apple2_dsk_switch(uint16_t disk)
{
    memset(&apple2_dsk, 0, sizeof apple2_dsk);
    apple2_dsk.restart_read      = 1;
    apple2_dsk.disk_sector_start = SD_DSK_START_SECTOR + (uint32_t)disk * 560;  // # of sectors per disk image
#if defined(HOSTPC) && defined(TRACE)
    fprintf(logfile, "Changed disk to %d, sector start == %u\n", disk, apple2_dsk.disk_sector_start);
#endif    
}

void apple2_dsk_phase(uint16_t phase)
{
    uint8_t changed = 0;
    // only react to odd addresses (ON)
    if (!(phase & 1)) return;
    // now a shift right to get the phase num
    phase >>= 1;
    if (((apple2_dsk.last_phase + 1) & 3) == phase) {
        if (apple2_dsk.htrack < 68) {
            ++apple2_dsk.htrack;
            changed = 1;
        }
    } else if (((apple2_dsk.last_phase + 3) & 3) == phase) {
        if (apple2_dsk.htrack) {
            --apple2_dsk.htrack;
            changed = 1;
        }
    }
    apple2_dsk.last_phase        = phase;
    if (changed) {
        apple2_dsk.restart_read  = 1;            // changing track means we should restart reading sectors
        apple2_dsk.sector        = 0;
        apple2_dsk.sector_offset = 0;
    #ifdef TRACE
        #ifdef HOSTPC
            fprintf(logfile, "DSK: htrack = %u\n", apple2_dsk.htrack);
        #else
            Serial.print("DSK: htrack = "); Serial.println(apple2_dsk.htrack, DEC);
        #endif
    #endif
    }
}

uint8_t apple2_dsk_next_byte(void)
{
    uint8_t ch;
    if (apple2_dsk.sector_offset == 512 || apple2_dsk.restart_read) {
        //uint8_t buf[512];
        uint8_t *buf;
        if (!apple2_dsk.restart_read) {
            // we hit the end of a sector
            apple2_dsk.sector_offset = 0;
            apple2_dsk.sector = (apple2_dsk.sector + 1) & 0xF;
        }
        apple2_dsk.restart_read = 0;
        // use cache as buffer 
        buf = cache_reuse();
        // read from disk_sector_start + (htrack/2) * 16 + sector
        sd_read_sector(
            apple2_dsk.disk_sector_start + 
            16*(apple2_dsk.htrack >> 1) +
            apple2_dsk.sector, buf);
        // blast it out to SRAM at MEM_PAGE_APPLE2_DSK
        mem_write_block(MEM_PAGE_TO_OFFSET(MEM_PAGE_APPLE2_DSK), 512, buf);
        // re init the cache
        cache_init();
    }
    // return the sector byte from SRAM
    ch = mem_read_byte(MEM_PAGE_TO_OFFSET(MEM_PAGE_APPLE2_DSK) + apple2_dsk.sector_offset++);
#ifdef TRACE
    #if defined(HOSTPC)
            fprintf(logfile, "DSK: read from track = %u, sector = %u, off = %u, byte == 0x%02x\n", apple2_dsk.htrack >> 1, apple2_dsk.sector, apple2_dsk.sector_offset, mem_read_byte(MEM_PAGE_TO_OFFSET(MEM_PAGE_APPLE2_DSK) + apple2_dsk.sector_offset));
    #else
        Serial.print("DSK: read from track = ");
        Serial.print(apple2_dsk.htrack >> 1, DEC);
        Serial.print(", sector = ");
        Serial.print(apple2_dsk.sector, DEC);
        Serial.print(", sectoroff = ");
        Serial.print(apple2_dsk.sector_offset, DEC);
        Serial.print(", byte = ");
        Serial.println(ch, HEX);
    #endif
#endif
    return ch;
}

uint8_t read_apple2_dsk(cache_addr_t addr) {
#if defined(HOSTPC) && defined(TRACE)
    fprintf(logfile, "DSK: read from MMIO 0x%04x\n", addr);
#endif    
    switch ((addr - APPLE2_DSK_BASE) & 0xF) { // Masking for 0xC0xx
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
        case 7: apple2_dsk_phase((addr - APPLE2_DSK_BASE) & 0xF); return 0xFF;
        case 0xC: return apple2_dsk_next_byte();        // read data latch
    }
    return 0;
}

void write_apple2_dsk(cache_addr_t addr, uint8_t data)
{
#if defined(HOSTPC) && defined(TRACE)
    fprintf(logfile, "DSK: write 0x%02x to MMIO 0x%04x\n", data, addr);
#endif
    switch ((addr - APPLE2_DSK_BASE) & 0xF) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
        case 7: apple2_dsk_phase((addr - APPLE2_DSK_BASE) & 0xF);
    }
}

#endif

#endif