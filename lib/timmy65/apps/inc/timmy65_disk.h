#ifndef TIMMY65_DISK_H
#define TIMMY65_DISK_H

/* A "disk" is a 48KB block (96 sector) of data
 * but only can store 95 sectors worth of data.
 *
 * Basically a "disk" is just a 47.5KB block on SD
 * that an application can use for whatever it wants.  The
 * API supports upto 256 "disks" in a flat directory structure.
 * Technically the rest of the SD is still accessible but here we are.
 */
#define DISKSIZE_PAYLOAD  (95u * 512)
#define DISKSIZE_SECTORS  96 

extern uint8_t diskbuf[]; // 512-byte sector buffer can be reused when not doing disk activities
extern uint8_t disk_bank; // default bank2

// find a disk with a given name, if name is "" it finds the first empty sector
// returns 0xFFFF on error, or sector start of disk
uint16_t disk_find_disk(char *name);

// delete a disk, returns 0 on success
uint8_t disk_delete_disk(char *name);

// create a new disk, returns sector start of disk
uint16_t disk_create_disk(char *name);

// read buffer from inside the DISKSIZE_PAYLOAD sized disk at offset 'offset'
uint16_t disk_read_buf(uint16_t base_sector, uint32_t offset, uint8_t *dst, uint16_t len);

// write buffer to DISKSIZE_PAYLOAD sized disk at offset 'offset'
uint16_t disk_write_buf(uint16_t base_sector, uint32_t offset, const uint8_t *src, uint16_t len);


#endif