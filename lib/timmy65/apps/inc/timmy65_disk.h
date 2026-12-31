#ifndef TIMMY65_DISK_H
#define TIMMY65_DISK_H

// A "disk" is a 48KB block (96 sector) of data
#define DISKSIZE          (48U << 10)
#define DISKSIZE_SECTORS  96 

extern uint8_t disk_bank; // default bank2

// find a disk with a given name, if name is "" it finds the first empty sector
// returns 0xFFFF on error, or sector start of disk
uint16_t disk_find_disk(char *name);

// delete a disk, returns 0 on success
uint8_t disk_delete_disk(char *name);

// create a new disk, returns sector start of disk
uint16_t disk_create_disk(char *name);

#endif