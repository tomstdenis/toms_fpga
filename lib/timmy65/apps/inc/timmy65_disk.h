/**
 * @file timmy65_disk_layout.h
 * @brief Partitioned SD "DOS-lite" disk layout and naming conventions for Timmy65.
 *
 * Disk geometry:
 *   - Each "disk" is 96 sectors (48 KB total):
 *       * Sector 0: 32-byte NUL-terminated ASCII name (max 31 chars + '\0').
 *         - 0x00 at byte 0: end-of-directory sentinel (stop scanning).
 *         - 0xE5 at byte 0: tombstone / deleted entry (reusable slot).
 *       * Sectors 1..95: 95 payload sectors (47.5 KB / 48,640 bytes).
 *     File handles in sd_disk.c are the starting LBA sector number; byte
 *     offsets map to (base_sector + 1 + (offset >> 9)) with offset & 511.
 *
 * Region partitioning (32-bit sector LBAs):
 *   - App region (BIOS-bootable):
 *       * Slots 0..255, sectors 0..24575 (256 * 96).
 *       * Names that do NOT start with '~' target this region.
 *       * Currently scanned by the graphical loader for bootable images.
 *   - Data region (bump-allocated / non-bootable):
 *       * Slots 256+, starting at sector 24576 (256 * 96).
 *       * Names starting with '~' route here in both sd_disk.c and uploader.
 *       * Initialized with `uploader <dev> init-data` (zeroes sector 24576).
 *       * Creating a disk at a 0x00 sentinel claims that slot and zeroes the
 *         next disk's sector 0 to advance the end marker.
 *
 * Naming conventions:
 *   - App disks:     <appname>          (e.g., "loader", "gbtris", "rpg demo")
 *   - Data disks:    ~<appname>.<asset> (e.g., "~rpg.lvl01", "~rpg.tiles", "~rpg.sav0")
 *     * Prefixing with '~' is mandatory for routing to the data region.
 *     * Grouping assets under <appname>.<asset> keeps multi-disk games organized
 *       and avoids collisions in the flat data directory.
 *     * Keep names <= 31 characters (32-byte metadata field).
 *
 * Tooling notes (uploader):
 *   - `list` shows app disks by default; pass `-d` or `list all` / `list data`
 *     to inspect `~` entries.
 *   - `upload`, `download`, and `delete` select the region automatically from
 *     the leading '~' character.
 *   - Sector 0 bytes 32..511 are unused/uninitialized today; do not rely on
 *     them for metadata until a format version is introduced.
 */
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