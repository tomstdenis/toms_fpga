#if !defined(TOP_H) && defined(ENABLE)
#define TOP_H

#include <stdint.h>
#include <string.h>

// enable tracing
//#define TRACE

// disable cache (makes entire region non-cacheable)
// #define DISABLE_CACHE

//Board we're doing
//#define BOARD_APPLE1
//#define BOARD_APPLE2
//#define BOARD_RISCV
// ... other boards here

#if defined(BOARD_APPLE1) || defined(BOARD_APPLE2) || defined(BOARD_RISCV)  // .. add others here
#define USING_BOARD
#endif

// CPU core to use
//#define CPU_6502

// ADD peripherals here
// if you comment out a _BASE that periph won't be used
//#define ACIA6551_BASE 0x7F00
//#define APPLE1_PIA_BASE 0xD000
//#define APPLE2_KBD_BASE 0xC000
//#define PLATFORM_BASE 0xC0FF

#ifdef BOARD_APPLE1
	#define CPU_6502
	#define APPLE1_PIA_BASE 0xD000
	#define APPLE_PLATFORM_BASE 0xD020		// the platform responds to this for commands to the emulator from inside the emulated environment
#endif

#ifdef BOARD_APPLE2
	#define CPU_6502
	#define APPLE2_KBD_BASE     0xC000
	#define APPLE2_DSK_BASE     0xC0E0      // dsk in #6
	#define APPLE_PLATFORM_BASE 0xC0FF		// on apple2 we stick this in SLOT#8 space at the end should be unused.
#endif

#ifdef BOARD_RISCV
	#define MEMORY_TOP ((128UL << 10) + (128UL << 10))
	#define CPU_RISCV32IM
	#define USE32BIT
	#define RISCV_PLATFORM_BASE (MEMORY_TOP)
#endif

#ifdef USE32BIT
typedef uint32_t cache_addr_t;
#define INVALID_TAG 0xFFFFFFFFUL
#else
#define INVALID_TAG 0xFFFFU
typedef uint16_t cache_addr_t;
#endif

// MEMORY subsystem (1MBit SRAM)
#define SPI_SRAM_TOP (128UL << 10) // 128 KB

int mem_init(void);
void mem_init_remaps(void);
// read a block of SRAM into RAM
void mem_read_block(uint32_t addr, uint16_t len, uint8_t *dst);
// write a block of RAM into SRAM
void mem_write_block(uint32_t addr, uint16_t len, uint8_t *src);
// remap addresses in the region [start,end] to an offset of target-start (use target==0 to delete the mapping)
void mem_remap(uint32_t start, uint32_t end, uint32_t read_target, uint32_t write_target);
// translate an address into an SRAM address
uint32_t mem_translate(uint32_t addr, uint8_t wr_en);

// mem helpers
// copy from one non-overlapping region of SRAM to another
void mem_memcpy(uint32_t src, uint32_t dst, uint16_t len);

// these are for non caching regions
uint8_t mem_read_byte(uint32_t addr);
void mem_write_byte(uint32_t addr, uint8_t val);
uint16_t mem_read_word(uint32_t addr);
void mem_write_word(uint32_t addr, uint16_t val);

// memory layouts
// each enum slot represents a 1KB page of SPI SRAM
#if defined(BOARD_APPLE2) || defined(BOARD_APPLE1)
enum mem_pages_t {
	// CPU must be first 64KB of SPI SRAM for now...
	MEM_PAGE_CPU0=0,						// first KB of CPU bound memory
	MEM_PAGE_CPUn=MEM_PAGE_CPU0+63,			// last KB of CPU bound memory (64KB)
// peripherals
#ifdef BOARD_APPLE2
	MEM_PAGE_SHADOW_TEXT,				   // Video memory page 1 shadow (used for dirty region)
	MEM_PAGE2_SHADOW_TEXT,                 // and page 2 of vid mem
	MEM_PAGE_APPLE2_DSK,                   // bounce buffer for SD card read/writes
// Language card memory (16KB of banked memory)
	MEM_PAGE_D000_BANK1_0,                 // first KB of BANK1 for D000
	MEM_PAGE_D000_BANK1_1,                 // 
	MEM_PAGE_D000_BANK1_2,                 // 
	MEM_PAGE_D000_BANK1_3,                 // last KB of BANK1 for D000
	MEM_PAGE_D000_BANK2_0,                 // first KB of BANK2 for D000
	MEM_PAGE_D000_BANK2_1,                 // 
	MEM_PAGE_D000_BANK2_2,                 // 
	MEM_PAGE_D000_BANK2_3,                 // last KB of BANK2 for D000
	MEM_PAGE_E000_BANK_0,                  // first KB of BANK for E000.FFFF
	MEM_PAGE_E000_BANK_1,                  // 
	MEM_PAGE_E000_BANK_2,                  // 
	MEM_PAGE_E000_BANK_3,                  // 
	MEM_PAGE_E000_BANK_4,                  // 
	MEM_PAGE_E000_BANK_5,                  // 
	MEM_PAGE_E000_BANK_6,                  // 
	MEM_PAGE_E000_BANK_7,                  // last KB of BANK for E000.FFFF
// 80col memory
	MEM_PAGE_80COL_SHADOW,				   // shadow of 80col AUX memory
	MEM_PAGE_AUX_MEM_0,					   // first KB of AUX mem (0000..03FF)
	MEM_PAGE_AUX_MEM_END=MEM_PAGE_AUX_MEM_0+63, // last page
// Auxiliary Language card memory (16KB of banked memory)
	MEM_PAGE_AUX_D000_BANK1_0,             // first KB of AUX BANK1 for D000
	MEM_PAGE_AUX_D000_BANK1_1,
	MEM_PAGE_AUX_D000_BANK1_2,
	MEM_PAGE_AUX_D000_BANK1_3,             // last KB of AUX BANK1 for D000
	MEM_PAGE_AUX_D000_BANK2_0,             // first KB of AUX BANK2 for D000
	MEM_PAGE_AUX_D000_BANK2_1,
	MEM_PAGE_AUX_D000_BANK2_2,
	MEM_PAGE_AUX_D000_BANK2_3,             // last KB of AUX BANK2 for D000
	MEM_PAGE_AUX_E000_BANK_0,              // first KB of AUX BANK for E000..FFFF
	MEM_PAGE_AUX_E000_BANK_1,
	MEM_PAGE_AUX_E000_BANK_2,
	MEM_PAGE_AUX_E000_BANK_3,
	MEM_PAGE_AUX_E000_BANK_4,
	MEM_PAGE_AUX_E000_BANK_5,
	MEM_PAGE_AUX_E000_BANK_6,
	MEM_PAGE_AUX_E000_BANK_7,              // last KB of AUX BANK for E000..FFFF
#endif
};

// convert a MEM_PAGE enum to a 32-bit address into the SPI SRAM
#define MEM_PAGE_TO_OFFSET(x) (((uint32_t)x) << 10UL)

#ifdef BOARD_APPLE2
#define SHADOW_TEXT_BUF      MEM_PAGE_TO_OFFSET(MEM_PAGE_SHADOW_TEXT)
#define SHADOW_80COL_BUF     MEM_PAGE_TO_OFFSET(MEM_PAGE_80COL_SHADOW)
#define AUX_MEM_BUF          MEM_PAGE_TO_OFFSET(MEM_PAGE_AUX_MEM_0)
#define LC_D000_BANK1_BUF    MEM_PAGE_TO_OFFSET(MEM_PAGE_D000_BANK1_0)
#define LC_D000_BANK2_BUF    MEM_PAGE_TO_OFFSET(MEM_PAGE_D000_BANK2_0)
#define LC_E000_BANK_BUF     MEM_PAGE_TO_OFFSET(MEM_PAGE_E000_BANK_0)
#define AUX_LC_D000_BANK1_BUF MEM_PAGE_TO_OFFSET(MEM_PAGE_AUX_D000_BANK1_0)
#define AUX_LC_D000_BANK2_BUF MEM_PAGE_TO_OFFSET(MEM_PAGE_AUX_D000_BANK2_0)
#define AUX_LC_E000_BANK_BUF  MEM_PAGE_TO_OFFSET(MEM_PAGE_AUX_E000_BANK_0)
#endif
#endif

// CACHE subsystem

// access to memory occurs at the CACHE layer.  All writes/reads
// are from the 0'th line of the cache meaning sequential accesses
// to the same cache line will be fastest, followed by access
// to a byte in the cache anywhere

// The two parameters we control are the size of the cache not
// including tags, and the number of bits in the line offset (e.g.
// 2**BITS is the line size).  A larger cache line lowers
// the chance of line swapping but also increases the penalty of
// an eviction.  A larger overall cache reduces MEMORY layer
// accesses (which could be much slower).

// While in general 512..1024 bytes cache seems to work well in applesoft
// and wozmon/etc, if there's a 1KB display refreshing 30 times a second
// it might be a good idea to have it mostly cached.  So we can use 1.5KB
// as a good starting point

#define CACHE_LINE_BITS  6 // log2() of cache line size
#define CACHE_LINES      24
#define CACHE_LINE_BYTES (1U<<CACHE_LINE_BITS)
#define CACHE_SIZE (CACHE_LINES*(1U<<CACHE_LINE_BITS))

// profiling
#ifdef TRACE
void cache_trace(void);
#endif
void cache_init(void);
void cache_flush(void);
void cache_video_flush(void);
uint8_t *cache_reuse(void);
void cache_invalidate(void);
uint8_t cache_read_byte(cache_addr_t addr);
uint16_t cache_read_word(cache_addr_t addr);

void cache_write_byte(cache_addr_t addr, uint8_t val);
void cache_write_word(cache_addr_t addr, uint16_t val);

// CPU subsystem
void cpu_init();
void cpu_step(uint16_t steps);
void cpu_int(uint8_t sig);
void cpu_reset(void);
void cpu_jump(cache_addr_t addr);
// cpu clock cycle counter
// this counter is a "rough" count of clock cycles executed thus far
// this is for when peripherals need to be loosely timing accurate though on 8-bit hosts we should probably make this a uint16_t
// the idea being is you'd reset cpu_cycles to zero and then your peripheral would wait until enough cycles had passed before
// doing whatever it does.  This way for things that are timing based (like tape/disk access) you can feed data at the right rate
extern uint32_t cpu_cycles;
extern uint32_t cpu_micros;

// various interrupt pins...
#define CPU_SIG_RESET 0x01
#define CPU_SIG_IRQ   0x02
#define CPU_SIG_NMI   0x04

// DISPLAY subsystem
void display_init(void);
void display_draw(void);
extern uint32_t display_micros;

// SD subsystem
void sd_init_card(void);
void sd_read_sector(uint32_t sector, uint8_t *buf);
void sd_write_sector(uint32_t sector, uint8_t *buf);
extern uint8_t sd_card_active;

#ifdef BOARD_APPLE2
void display_apple2_init(void);
void display_apple2_draw(void);
extern uint8_t apple2_display_dirty, apple2_display_dirty_matrix[];
#endif

// PLATFORM subsystem
#define TICKS_PER_FPS 32 // how many platform ticks per display call (a platform tick has multiple cpu ticks...)
void platform_init();
void platform_reset(void);
void platform_step();
uint8_t read_platform(cache_addr_t addr);
void write_platform(cache_addr_t addr, uint8_t val);
#ifdef HOSTPC
extern uint32_t platform_cycles;
extern FILE *logfile;
#endif

// cpus
#ifdef CPU_6502
#ifdef TRACE
void trace_6502();
#endif
void init_6502();
void int_6502(uint8_t sig);
void step_6502(uint16_t steps);
void reset_6502(void);
void jump_6502(cache_addr_t addr);
extern uint8_t cpu6502_zero_page[];
#endif

#ifdef CPU_RISCV32IM
#ifdef TRACE
void trace_riscv();
#endif
void init_riscv();
void int_riscv(uint8_t sig);
void step_riscv(uint16_t steps);
void reset_riscv(void);
void jump_riscv(cache_addr_t addr);
uint16_t save_riscv(uint16_t offset);
uint16_t load_riscv(uint16_t offset);
#endif

// peripherals
#ifdef ACIA6551_BASE
uint8_t read_6551(cache_addr_t addr);
void write_6551(cache_addr_t addr, uint8_t data);
#endif
#ifdef APPLE1_PIA_BASE
uint8_t read_apple1_pia(cache_addr_t addr);
void write_apple1_pia(cache_addr_t addr, uint8_t data);
#endif
#ifdef APPLE2_KBD_BASE
uint8_t read_apple2_kbd(cache_addr_t addr);
void write_apple2_kbd(cache_addr_t addr, uint8_t data);
extern uint8_t apple2_kbd_langcard_last_access;			// which latch was accessed last
extern uint8_t apple2_kbd_langcard_write_enabled;		// are writes to D000.FFFF valid?
#endif
#ifdef APPLE2_DSK_BASE
uint8_t read_apple2_dsk(cache_addr_t addr);
void write_apple2_dsk(cache_addr_t addr, uint8_t data);
void apple2_dsk_switch(uint16_t disk);
#endif
#include "01_cache.h"
#include "01_cpu.h"
#include "01_display.h"
#include "01_mem.h"
#include "01_platform.h"
#include "01_sd.h"
#include "02_apple_host.h"
#include "02_apple1_pia.h"
#include "02_apple2_display.h"
#include "02_apple2_kbd.h"
#include "02_apple2_dsk.h"
#include "02_riscv_host.h"
#include "03_cpu_6502.h"
#include "03_cpu_riscv.h"
#include "04_ics_6551.h"

#endif
