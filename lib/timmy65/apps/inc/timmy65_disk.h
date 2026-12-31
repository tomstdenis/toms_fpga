#ifndef TIMMY65_DISK_H
#define TIMMY65_DISK_H

#define DISK_SECTORS        96UL
#define APP_SLOTS           256UL
#define DATA_BASE_SECTOR    (APP_SLOTS * DISK_SECTORS) /* 24576 */
#define DISK_INVALID_SECTOR 0xFFFFFFFFUL

extern uint8_t diskbuf[]; // 512-byte sector buffer can be reused when not doing disk activities
extern uint8_t disk_bank; // default: bank2

uint8_t disk_init_data_region(void);

// find a disk with a given name, if name is "" it finds the first empty sector
// returns 0xFFFF on error, or sector start of disk
uint32_t disk_find_disk(const char *name);

// delete a disk, returns 0 on success
uint8_t disk_delete_disk(const char *name);

// create a new disk, returns sector start of disk
uint32_t disk_create_disk(const char *name);

// read buffer from inside the DISKSIZE_PAYLOAD sized disk at offset 'offset'
uint16_t disk_read_buf(uint32_t base_sector, uint32_t offset, uint8_t *dst, uint16_t len);

// write buffer to DISKSIZE_PAYLOAD sized disk at offset 'offset'
uint16_t disk_write_buf(uint32_t base_sector, uint32_t offset, const uint8_t *src, uint16_t len);


#endif