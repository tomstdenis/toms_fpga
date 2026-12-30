#ifndef TIMMY65_SD_H
#define TIMMY65_SD_H

extern uint8_t  sd_is_init;
extern uint32_t sd_sectors;

void sd_init_card(uint8_t bank);
void sd_read_sector(uint8_t bank, uint32_t sector, uint8_t *buf);
void sd_write_sector(uint8_t bank, uint32_t sector, uint8_t *buf);

#endif
