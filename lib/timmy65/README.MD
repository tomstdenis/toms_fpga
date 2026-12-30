# Timmy65 SoC

An 8-bit 65C02-based System-on-Chip written in Verilog-2001, pairing one or two `cpu_65c02` cores with 48 KB of true dual-port main RAM, 2 KB of secondary-core private RAM, a selectable 2 KB BIOS ROM (SD Disk Bootloader or Wozmon + disassembler/assembler), dual VGA video engines (80×50 textmode and a 256×224 tile/sprite `tilemode_v2` engine), 32-bit GPIO with atomic bit-manipulation registers, a 16-bit timer, a 5-source interrupt controller, and a buffered UART. Includes a C/assembly runtime SDK targeting `cc65`.

---

## Features

* **Single or Dual 65C02 Cores:** Instantiates `cpu_65c02` (`65c02_x2.v`) as Core 1 (`mrpeddle`) with an optional Core 2 (`mrpeddle_brother`) enabled via the `DUALCORE` parameter. Core 2 has its own 2 KB private RAM (zero page/stack), shares the upper 46 KB of main RAM (`$0800–$BFFF`), and communicates with Core 1 via a hardware doorbell interrupt and control register.
* **Memory:**
  * 48 KB true dual-port on-chip Main RAM (`$0000–$BFFF`, backed by 32 KB `main_ram` + 16 KB `main2_ram`), clocked on `ram_clk`.
  * 2 KB true dual-port Core 2 Private RAM (`$D800–$DFFF` on Core 1; `$0000–$07FF` on Core 2).
  * 4 KB dual-clocked VGA Text RAM (`$E000–$EFFF`; available as spare RAM for Core 1 when running in tilemode).
  * 20 KB indirect Tilemode VRAM (accessed via MMIO pointer + auto-incrementing stride).
  * 2 KB BIOS ROM (`$F800–$FFFF`).
* **Dual Video Engines:** Runtime-switchable via `VIDEO_CTRL` (`$F026`, with display-off blanking), outputting 12-bit RGB (`4:4:4`) plus sync, blanking, and active-video (`DE`) signals suitable for VGA or DVI:
  * **Textmode (`textmode.v`):** 80×50 monochrome VGA text controller clocked on `vga_clk`.
  * **Tilemode v2 (`tilemode_v2.v`):** 256×224 logical (512×448 2× pixel-doubled in 640×480 VGA) RGB332 engine with two independently scrollable 33×29 8×8 tile layers (BG/FG), per-tile FG and per-sprite compositing effects (copy, 50/50 blend, saturated add/sub), full-frame saturated add/sub color grading, and up to 64 hardware sprites (8×8 or 16×16) across two depth layers.
* **Peripherals:**
  * **UART:** 16-byte TX/RX FIFOs with configurable baud rate (default `115200` at `10 MHz`).
  * **GPIO:** 32-bit bidirectional I/O (`4 × 8-bit` banks) with per-pin direction control (`gpio_oe`) and atomic Write-1-to-Clear (`W1C`), Write-1-to-Set (`W1S`), and Write-1-to-Toggle (`W1T`) registers for both data and direction.
  * **Timer:** 16-bit auto-reloading down-counter clocked on `cpu_phase`.
  * **Interrupt Controller:** Maskable `IRQ` aggregator with `W1C` pending bits for UART RX, Timer, VGA VBLANK, VGA HBLANK, and Core 2 Doorbell.
* **Selectable BIOS ROM (`WOZBIOS`):** Defaults to the SD Disk Bootloader (`bios_rom.vh`), with a compile-time `WOZBIOS` define to build the Wozmon serial monitor + 65C02 disassembler/assembler (`wozbios_rom.vh`). Both support RAM-indirect `IRQ`/`NMI` vectoring.
* **C SDK (`timmy65.h`):** `cc65` headers and libraries for MMIO registers, VGA console output, blocking UART I/O, Tilemode v2 helpers, bit-banged SPI, SD card sector I/O, NES/SNES controllers, and QPI SRAM.

---

## Module Interface (`timmy65_soc`)

### Parameters

| Parameter | Default | Description |
| :--- | :--- | :--- |
| `CPU_FREQ_KHZ` | `10_000` | Effective 65C02 bus clock in kHz (used to compute `BAUD_DIV = (CPU_FREQ_KHZ * 2000) / UART_BAUD`) |
| `UART_BAUD` | `115_200` | Target UART baud rate in bps |
| `TEXTMODE_CLK_REG` | `1'b1` | Passed to `textmode`'s `CLK_REG` (`1'b1` = 25 MHz `vga_clk`, `1'b0` = 50 MHz `vga_clk`) |
| `DUALCORE` | `1'b0` | `1'b1` enables Core 2 (`mrpeddle_brother`); `1'b0` holds Core 2 in reset with bus outputs disabled |
| `CPU65C02_TCI` | `1'b0` | Passed to `CPU65C02_TCI` on both `cpu_65c02` core instances |

### Ports

| Port | Direction | Width | Description |
| :--- | :--- | :--- | :--- |
| `vga_clk` | Input | 1 | Pixel clock for the VGA textmode and tilemode engines |
| `cpu_clk` | Input | 1 | CPU/bus clock (2× `cpu_phase` clock for `65c02_x2.v`) |
| `ram_clk` | Input | 1 | Synchronous BSRAM clock for Main RAM, Core 2 Private RAM, ROM, and VGA Text RAM |
| `rst_n` | Input | 1 | Active-low synchronous reset for the CPU(s) and bus fabric |
| `vrst_n` | Input | 1 | Active-low reset for the VGA clock domain (`textmode`, `tilemode_v2`, and video mode mux) |
| `uart_rx` | Input | 1 | UART receive pin |
| `uart_tx` | Output | 1 | UART transmit pin |
| `gpio_in` | Input | 32 | Sampled external GPIO pin states |
| `gpio_out` | Output | 32 | Driven GPIO output values (resets to `32'hFFFF_FFFF`) |
| `gpio_oe` | Output | 32 | GPIO output enables (`1` = output, `0` = input; resets to `32'h0000_0000`) |
| `o_vga_r/g/b` | Output | 4 each | 4-bit per channel RGB video outputs |
| `o_vga_h_pulse` | Output | 1 | Horizontal sync pulse |
| `o_vga_v_pulse` | Output | 1 | Vertical sync pulse |
| `o_vga_h_blank` | Output | 1 | Horizontal blanking indicator |
| `o_vga_v_blank` | Output | 1 | Vertical blanking indicator |
| `o_vga_active` | Output | 1 | Active display region (`DE` strobe for DVI) |

---

## Memory Map

### Core 1 (`mrpeddle`)

| Address Range | Size | Region | Notes |
| :--- | :--- | :--- | :--- |
| `$0000 – $7FFF` | 32 KB | Main RAM (Bank 1) | True dual-port BSRAM. `$0000–$07FF` private to Core 1; `$0800–$7FFF` shared with Core 2 |
| `$8000 – $BFFF` | 16 KB | Main RAM (Bank 2) | True dual-port BSRAM, shared with Core 2. `$BFF6–$BFFB` Core 2 hardware vectors, `$BFFC` Core 1 NMI vector, `$BFFE` Core 1 IRQ vector |
| `$C000 – $D7FF` | 6 KB | Unmapped | Reads return `$00` |
| `$D800 – $DFFF` | 2 KB | Core 2 Private RAM | Window into Core 2's private zero page/stack RAM (`$0000–$07FF` on Core 2) |
| `$E000 – $EFFF` | 4 KB | VGA Text RAM | 80×50 character buffer (4,000 bytes active); CPU write / VGA read (usable as spare RAM in tilemode) |
| `$F000 – $F7FF` | 2 KB | MMIO | Core 1 peripheral register space |
| `$F800 – $FFFF` | 2 KB | BIOS ROM | Initialized from `bios_rom.vh` (or `wozbios_rom.vh` when `WOZBIOS` is defined); hardware vectors at `$FFFA–$FFFF` |

### Core 2 (`mrpeddle_brother`, when `DUALCORE == 1'b1`)

| Address Range | Size | Region | Notes |
| :--- | :--- | :--- | :--- |
| `$0000 – $07FF` | 2 KB | Private RAM | Dedicated zero page, stack, and local scratch (accessible by Core 1 at `$D800–$DFFF`) |
| `$0800 – $BFFF` | 46 KB | Shared Main RAM | Shared directly with Core 1 (`$0800–$BFFF`). Hardware vectors: `$BFF6` NMI, `$BFF8` RESET, `$BFFA` IRQ |
| `$C000 – $EFFF` | 12 KB | Unmapped | Reads return `$00` |
| `$F000 – $F7FF` | 2 KB | Core 2 MMIO | `$F000` (`CORE2_DOORBELL`): write any value to assert `INT_CORE2_DOORBELL` on Core 1 |
| `$F800 – $FFFF` | 2 KB | Unmapped | Reads return `$00` |

---

## MMIO Register Map (`$F000 – $F7FF`, Core 1)

All MMIO reads are combinational; writes are committed synchronously on `posedge cpu_clk` when `cpu_phase` is high.

| Address | Name | Access | Description |
| :--- | :--- | :--- | :--- |
| `$F000` | `UART_DATA` | R/W | **Read:** Returns latched RX byte and clears RX ready. **Write:** Pushes byte into 16-byte TX FIFO (dropped if full). |
| `$F001` | `UART_STATUS` | R | `[7]` TX FIFO empty, `[6]` TX FIFO full, `[0]` RX latched byte ready. |
| `$F002 – $F005` | `GPIO_DATA0..3` | R/W | **Read:** Samples `gpio_in[31:0]`. **Write:** Drives `gpio_out[31:0]` (4 × 8-bit banks). |
| `$F006 – $F009` | `GPIO_DATA0..3_W1C` | R/W1C | **Read:** Samples `gpio_in`. **Write:** Clears bits in `gpio_out` where written bit is `1`. |
| `$F00A – $F00D` | `GPIO_DATA0..3_W1S` | R/W1S | **Read:** Samples `gpio_in`. **Write:** Sets bits in `gpio_out` where written bit is `1`. |
| `$F00E – $F011` | `GPIO_DATA0..3_W1T` | R/W1T | **Read:** Samples `gpio_in`. **Write:** Toggles bits in `gpio_out` where written bit is `1`. |
| `$F012 – $F015` | `GPIO_DIR0..3` | R/W | Reads/writes `gpio_oe[31:0]` (`1` = output, `0` = input). |
| `$F016 – $F019` | `GPIO_DIR0..3_W1C` | R/W1C | **Read:** Returns `gpio_oe`. **Write:** Clears bits in `gpio_oe` where written bit is `1`. |
| `$F01A – $F01D` | `GPIO_DIR0..3_W1S` | R/W1S | **Read:** Returns `gpio_oe`. **Write:** Sets bits in `gpio_oe` where written bit is `1`. |
| `$F01E – $F021` | `GPIO_DIR0..3_W1T` | R/W1T | **Read:** Returns `gpio_oe`. **Write:** Toggles bits in `gpio_oe` where written bit is `1`. |
| `$F022` | `INT_ENABLE` | R/W | Interrupt enable mask (`[0]` UART RX, `[1]` Timer, `[2]` VGA VSYNC/VBLANK, `[3]` VGA HSYNC/HBLANK, `[4]` Core 2 Doorbell). |
| `$F023` | `INT_PENDING` | R/W1C | Pending interrupt flags (same bit layout as `INT_ENABLE`). Write `1` to clear a bit. |
| `$F024` | `TIMER_LO` | R/W | 16-bit timer reload value, low byte. |
| `$F025` | `TIMER_HI` | R/W | 16-bit timer reload value, high byte. **Writing reloads `timer_counter` and clears `INT_TIMER`.** |
| `$F026` | `VIDEO_CTRL` | R/W | Video control (2-FF synchronized into `vga_clk`): `[0]` `0` = `textmode`, `1` = `tilemode`; `[1]` `1` = display off (zeros all VGA outputs/syncs). Resets to `0`. |
| `$F027` | `TILE_ADDR_LO` | R/W | Low byte of the 16-bit indirect pointer into `tilemode` VRAM (`0x0000–0x4FFF`). |
| `$F028` | `TILE_ADDR_HI` | R/W | High byte of the 16-bit indirect pointer into `tilemode` VRAM. |
| `$F029` | `TILE_ADDR_STRIDE` | R/W | Auto-increment step added to `TILE_ADDR` after every `TILE_DATA` read or write (resets to `0x01`). |
| `$F02A` | `TILE_DATA` | R/W | Indirect read/write port to `tilemode` VRAM at `TILE_ADDR`; post-increments `TILE_ADDR` by `TILE_ADDR_STRIDE`. |
| `$F02B` | `SCPU_CTRL` | R/W | Core 2 control (`[0]` `scpu_rst_n`, `[1]` `scpu_irq_n`, `[2]` `scpu_nmi_n`; active-low). Resets to `8'b0000_0110` (held in reset). |

### Interrupts, Timer & Dual-Core Notes

* **IRQ Aggregation:** `cpu_irq_n` is asserted whenever `(int_enable & int_pending) != 0`.
  * `INT_VGA_VSYNC` (`[2]`) and `INT_VGA_HSYNC` (`[3]`) trigger on the rising edge of `o_vga_v_blank` and `o_vga_h_blank`, respectively (synchronized into `cpu_clk`).
  * `INT_CORE2_DOORBELL` (`[4]`) is set whenever Core 2 writes to `$F000`.
* **RAM-Indirect Vectors (Core 1):** On reset, the BIOS installs `RTI` stubs into `$BFFC` (`NMI_VECTOR`) and `$BFFE` (`IRQ_VECTOR`), and the hardware vectors at `$FFFA`/`$FFFE` jump through them (`JMP ($BFFC)` / `JMP ($BFFE)`).
* **Timer:** Always write `TIMER_LO` before `TIMER_HI` (provided by `TIMER_SET_RELOAD(val)` in `timmy65_regs.h`). The counter decrements once per `cpu_phase` cycle and reloads automatically on `0`, setting `INT_PENDING[1]`.
* **Booting Core 2:** With `DUALCORE == 1'b1`, Core 2 starts held in reset (`SCPU_CTRL = 0x06`). Core 1 should load Core 2's private code into `$D800–$DFFF` (and any shared code/data into `$0800–$BFFF`), write Core 2's `RESET` vector to `$BFF8–$BFF9` (via `SCPU_SET_RESET_VECTOR(val)`) and `NMI`/`IRQ` vectors to `$BFF6`/`$BFFA`, and then write `0x07` to `SCPU_CTRL` (`$F02B`) to release reset.

---

## Tilemode Graphics Engine (`tilemode_v2.v`)

When `VIDEO_CTRL[0]` is set to `1`, VGA output switches to `tilemode_v2`, which renders a **256×224** logical surface (2× pixel-doubled to **512×448** inside 640×480 VGA) in **RGB332** format (`8'hE3` = transparent).

Both foreground tiles (via `VRAM_FG_TILE_ATTR[1:0]`) and sprites (via OAM byte 3 `[7:6]`) support four compositing modes:
* `2'b00`: Copy source to destination
* `2'b01`: 50/50 blend of source and destination
* `2'b10`: Saturated RGB332 addition of source to destination
* `2'b11`: Saturated RGB332 subtraction of source from destination

Its 20 KB VRAM is accessed indirectly through `TILE_ADDR_LO/HI` (`$F027–$F028`), `TILE_ADDR_STRIDE` (`$F029`), and `TILE_DATA` (`$F02A`):

| VRAM Range | Size | Region |
| :--- | :--- | :--- |
| `0x0000 – 0x0FFF` | 4 KB | FG Tile Art (64 × 8×8 tiles, 64 B each) |
| `0x1000 – 0x1FFF` | 4 KB | BG Tile Art (64 × 8×8 tiles, 64 B each) |
| `0x2000 – 0x23BC` | 957 B | BG Tile Map (33×29 bytes; `[5:0]` index, `[6]` X-flip, `[7]` Y-flip) |
| `0x2400 – 0x27BC` | 957 B | FG Tile Map (33×29 bytes; `[5:0]` index, `[6]` X-flip, `[7]` Y-flip) |
| `0x2800 – 0x28FF` | 256 B | Sprite OAM (64 sprites × 4 bytes: enable/index, X, Y, size/flip/X8/Y8/layer/compositing) |
| `0x2900` | 1 B | Layer control (`[0]` BG, `[1]` Spr1, `[2]` FG, `[3]` Spr2, `[4]` sat order: `1` = add then sub) |
| `0x2901 – 0x2908` | 8 B | BG/FG fine scroll (`[2:0]` X, `[5:3]` Y), default colors, and coarse tile offsets |
| `0x2909 – 0x290A` | 2 B | Full-frame saturated RGB332 add (`0x2909`) and sub (`0x290A`) vectors (`0x00` = NOP) |
| `0x2A00 – 0x2DBC` | 957 B | FG Tile Attributes (33×29 bytes; `[1:0]` compositing mode) |
| `0x3000 – 0x4FFF` | 8 KB | Sprite Art (up to 128 × 8×8 or 32 × 16×16 sprites) |

---

## BIOS ROMs

### SD Disk Bootloader (Default, `bios_rom.vh`)

On reset, the SD BIOS initializes an SDHC/SDXC card on GPIO bank 2 and loads Disk 0 (95 sectors starting at LBA `1`) into `$0200–$BFFF`, installs default `RTI` stubs at `$BFFC`/`$BFFE`, pushes a return address to `reset` (so `RTS` from an app reboots to Disk 0), and jumps to `$0800`.

* **Runtime Disk Loading:** Load the desired disk slot (`0..255`) into `A` and `JMP $F800` (from C: `((void (*)(uint8_t))0xF800)(slot);`). The BIOS halts Core 2, disables IRQs, loads the disk into `$0200–$BFFF`, and jumps to `$0800` with `A = DISK_ID`.
* **BRK Handler:** On `BRK`, prints `A X Y P PC` over UART and waits for any key to reload the current disk.

### Wozmon Serial Monitor (`WOZBIOS`, `wozbios_rom.vh`)

When synthesized with `` `define WOZBIOS ``, the ROM prints `TIMMY65 WOZMON` over UART and drops into a `\` prompt. Input is case-insensitive and supports backspace and `ESC` line cancel.

| Command | Action |
| :--- | :--- |
| `F800` | Examine single byte at `$F800` |
| `F800.F83F` | Hex dump range `$F800..$F83F` (8 bytes per line) |
| `0300: A9 42 60` | Deposit sequential bytes starting at `$0300` |
| `0300R` | Execute code at `$0300` (monitor pushes a return address so `RTS` returns to the prompt) |
| `0300L` | Disassemble 16 65C02 instructions starting at `$0300` (`L` alone continues from the next address) |
| `0300!` | Assemble 16 65C02 instructions starting at `$0300` (`!` alone continues from the next address) |
| `ESC` | Cancel current input line |

---

## C SDK (`timmy65.h`)

Include `timmy65.h` in `cc65` projects to pull in all platform headers:

* **`timmy65_regs.h`:** Memory map macros (`MAIN_MEM_*`, `VGA_MEM`, `VGA_COLS = 80`, `VGA_ROWS = 50`), Core 1/Core 2 vector locations (`NMI_VECTOR`/`IRQ_VECTOR` at `$BFFC`/`$BFFE`, `SCPU_*_VECTOR` at `$BFF6`–`$BFFA`), MMIO register accessors, `TIMER_SET_RELOAD(val)`, and `SCPU_SET_RESET_VECTOR(val)`.
* **`timmy65_console.h`:** 80×50 VGA text console (`vga_cell_ptr`, `c_clear`, `c_gotoxy`, `c_getx`/`c_gety`, `c_scroll`, `c_putc`, `c_puts`, `c_put_hex8`/`16`, and `c_gets` with optional UART echo).
* **`timmy65_uart.h`:** Blocking serial helpers (`uart_getc_blocking`, `uart_putc_blocking`).
* **`timmy65_tile.h`:** Tilemode v2 VRAM address constants (`VRAM_*`) and bit-packing macros (`OAM0_PACK`, `OAM3_PACK`, `OAM_SLOT_ADDR`, `TILE_PACK`, `TILE_ATTR_COMP_*`, `LAYER_*`, `FINE_SCROLL_PACK`).
* **`timmy65_spi.h`:** Bit-banged SPI mode 0 driver on any GPIO bank (`bit 0 = SCK`, `bit 1 = MISO`, `bit 2 = MOSI`, `bit 3 = CS`).
* **`timmy65_sd.h`:** SD card sector driver (`sd_init_card`, `sd_read_sector`, `sd_write_sector`, `sd_is_init`, `sd_sectors`).
* **`timmy65_controller.h`:** Dual NES/SNES shift-register controller driver on any GPIO bank's upper nibble (`bit 4 = LATCH`, `bit 5 = CLK`, `bit 6 = DATA1`, `bit 7 = DATA2`) with button bitmasks and edge-detection state (`pad1_state`/`pad1_prev`, `pad2_state`/`pad2_prev`).
* **`timmy65_qpi.h`:** Bit-banged Quad-IO (QPI) SRAM driver over any GPIO bank (`bit 0 = SCK`, `bit 1 = CS`, `bits 7:4 = SIO3:SIO0`), including SPI-to-QIO bootstrap (`qpi_enter_qio`), single-nibble/byte helpers, and 65C02 assembly-accelerated burst transfers (`qpi_read_bytes_asm`, `qpi_write_bytes_asm`).

---

## Deployment

In my current configuration I have a Tang Primer 25K with:

* A NES PSRAM PMOD PCB in bank 3 (closer to the Primer 25K USB port, on the PMOD hat)
* A Sipeed SD card PMOD beside that in bank 2
* A 4 Mbit QPI SRAM in bank 0
* A VGA 2× PMOD in the on-board PMODs furthest from the USB
* An ESP32-C3 PMOD running serial-relay in the on-board PMOD closest to the USB

In the default build of `primer25k/demos/timmy65/src/top.v` it uses the SD loader BIOS which looks for a card in bank 2 and reads the 0'th disk from it. If you need to bootstrap the system:

1. Build and program the FPGA with `WOZBIOS` enabled in `top.v`
2. Build the `apps/upload` loader program and load it via woz script
3. Use the uploader tool (below) to upload the loader to slot 0 (after formatting)
4. Rebuild and program the FPGA with `WOZBIOS` disabled

At that point you should have a graphical loader screen that also responds to the uploader tool.

### Loader Tool

In `tools/uploader.c` is a program that can work with the SD disk via the loader program on the Timmy65.

For instance, to load the loader image do the following:

```bash
make -C tools
make -C apps/upload bin
tools/uploader /dev/ttyACM0 format
tools/uploader -v /dev/ttyACM0 upload "loader" apps/upload/app.img
```

At this point your SD card is ready and you can reprogram the FPGA with `WOZBIOS` disabled. If you run `uploader` with no commands it will print a list of options.

### Disk Format

It's hella basic. Each app "disk image" is 48 KB long (96 sectors): the first 512 bytes (sector 0) are skipped on load and the remaining 95 sectors are copied to `$0200..$BFFF`. The first 32 bytes of sector 0 are the NUL-terminated name. If byte 0 is `0x00` we're at the end of the directory; `0xE5` means a deleted entry. Anything else means it's an image that can be loaded.

### Runtime

*(Note: I am very, very lazy—a lot of this is documented in `apps/inc/timmy65_regs.h`.)*

The `apps` directory has what you need to build apps. There are linker configuration files for both single- and dual-core applications:

* `timmy65.cfg`: `cc65` config for single-core applications
* `timmy65_core1.cfg`: `cc65` config for 1st core in dual-core applications
* `timmy65_core2.cfg`: `cc65` config for 2nd core in dual-core applications

There are also Makefiles you can include that set up `woz` and `bin` targets. The `woz` file is something you can paste into Wozmon to run apps that way. The `bin` target creates an `.img` file which the uploader tool can upload:

* `makefile.single`: Makefile template for single-core applications, expects main code in `main.c` (you can override `OBJS`).
* `makefile.dual`: Makefile template for dual-core applications, expects Core 1 code in `main.c` and Core 2 code in `main2.c` (`OBJS` and `OBJS2` respectively).

The runtime is fairly straightforward. Single-core applications start at `$0800` and run to near `$C000` (minus the C calling stack and trampoline vectors). `$0200..$07FF` are zeroed by the `bin` make target so you can assume they're zero on app load.

Dual-core apps are similar for the first core except the last 512 bytes are reserved for mailboxing. For the second core the entry point is `$0200` and the end of private memory is `$07FF` (above that, `$0800..$BFFF`, is shared between the cores).

Both single- and dual-core app targets assume the C runtime exists largely in `$0800..$BFFF` because the first `$0800` bytes are private to each core. By forcing the C runtime to start at `$0800`, the 2nd core can call functions loaded by the first core (provided no data needed is below `$0800`).