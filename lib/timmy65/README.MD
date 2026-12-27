# Timmy65 SoC

An 8-bit 65C02-based System-on-Chip written in Verilog-2001, pairing one or two `cpu_65c02` cores with 32 KB of true dual-port main RAM, 2 KB of secondary-core private RAM, a 2 KB Wozmon + disassembler BIOS ROM, dual VGA video engines (80×50 textmode and a 256×224 tile/sprite tilemode engine), 32-bit GPIO with atomic bit-manipulation registers, a 16-bit timer, a 5-source interrupt controller, and a buffered UART. Includes a C/assembly runtime SDK targeting `cc65`.

---

## Features

* **Single or Dual 65C02 Cores:** Instantiates `cpu_65c02` (`65c02_x2.v`) as Core 1 (`mrpeddle`) with an optional Core 2 (`mrpeddle_brother`) enabled via the `DUALCORE` parameter. Core 2 has its own 2 KB private RAM (zero page/stack), shares the upper 30 KB of main RAM, and communicates with Core 1 via a hardware doorbell interrupt and control register.
* **Memory:**
  * 32 KB true dual-port on-chip Main RAM (`$0000–$7FFF`), clocked on `ram_clk`.
  * 2 KB true dual-port Core 2 Private RAM (`$8000–$87FF` on Core 1; `$0000–$07FF` on Core 2).
  * 4 KB dual-clocked VGA Text RAM (`$E000–$EFFF`).
  * 20 KB indirect Tilemode VRAM (accessed via MMIO pointer + auto-incrementing stride).
  * 2 KB BIOS ROM (`$F800–$FFFF`).
* **Dual Video Engines:** Runtime-switchable via `VIDEO_CTRL` (`$F026`), outputting 12-bit RGB (`4:4:4`) plus sync, blanking, and active-video (`DE`) signals suitable for VGA or DVI:
  * **Textmode (`textmode.v`):** 80×50 monochrome VGA text controller clocked on `vga_clk`.
  * **Tilemode (`tilemode.v`):** 256×224 logical (512×448 2× pixel-doubled in 640×480 VGA) RGB332 engine with two independently scrollable 33×29 8×8 tile layers (BG/FG) and up to 64 hardware sprites (8×8 or 16×16) across two depth layers.
* **Peripherals:**
  * **UART:** 16-byte TX/RX FIFOs with configurable baud rate (default `115200` at `10 MHz`).
  * **GPIO:** 32-bit bidirectional I/O (`4 × 8-bit` banks) with per-pin direction control (`gpio_oe`) and atomic Write-1-to-Clear (`W1C`), Write-1-to-Set (`W1S`), and Write-1-to-Toggle (`W1T`) registers for both data and direction.
  * **Timer:** 16-bit auto-reloading down-counter clocked on `cpu_phase`.
  * **Interrupt Controller:** Maskable `IRQ` aggregator with `W1C` pending bits for UART RX, Timer, VGA VBLANK, VGA HBLANK, and Core 2 Doorbell.
* **BIOS ROM (`bios.s`):** Wozmon-compatible serial monitor with a built-in 65C02 disassembler and RAM-indirect `IRQ`/`NMI` vectoring.
* **C SDK (`timmy65.h`):** `cc65` headers and libraries for MMIO registers, VGA console output, blocking UART I/O, and GPIO bit-banged QPI SRAM.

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
| `vrst_n` | Input | 1 | Active-low reset for the VGA clock domain (`textmode`, `tilemode`, and video mode mux) |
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
| `$0000 – $7FFF` | 32 KB | Main RAM | True dual-port BSRAM. `$0024–$0033` BIOS ZP scratch, `$0200–$027F` monitor line buffer, `$0800–$7FFF` shared with Core 2, `$7FF6–$7FFB` Core 2 hardware vectors, `$7FFC` Core 1 NMI vector, `$7FFE` Core 1 IRQ vector |
| `$8000 – $87FF` | 2 KB | Core 2 Private RAM | Window into Core 2's private zero page/stack RAM (`$0000–$07FF` on Core 2) |
| `$8800 – $DFFF` | 22 KB | Unmapped | Reads return `$00` |
| `$E000 – $EFFF` | 4 KB | VGA Text RAM | 80×50 character buffer (4,000 bytes active); CPU write / VGA read |
| `$F000 – $F7FF` | 2 KB | MMIO | Core 1 peripheral register space |
| `$F800 – $FFFF` | 2 KB | BIOS ROM | Initialized from `bios_rom.vh`; hardware vectors at `$FFFA–$FFFF` |

### Core 2 (`mrpeddle_brother`, when `DUALCORE == 1'b1`)

| Address Range | Size | Region | Notes |
| :--- | :--- | :--- | :--- |
| `$0000 – $07FF` | 2 KB | Private RAM | Dedicated zero page, stack, and local scratch (accessible by Core 1 at `$8000–$87FF`) |
| `$0800 – $7FFF` | 30 KB | Shared Main RAM | Shared directly with Core 1 (`$0800–$7FFF`). Hardware vectors: `$7FF6` NMI, `$7FF8` RESET, `$7FFA` IRQ |
| `$8000 – $EFFF` | 28 KB | Unmapped | Reads return `$00` |
| `$F000 – $F7FF` | 2 KB | Core 2 MMIO | `$F000` (`CORE2_MMIO_DOORBELL`): write any value to assert `INT_CORE2_DOORBELL` on Core 1 |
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
| `$F026` | `VIDEO_CTRL` | R/W | Video output select (`[0]`: `0` = `textmode`, `1` = `tilemode`; synchronized into `vga_clk` via 2-FF). Resets to `0`. |
| `$F027` | `TILE_ADDR_LO` | R/W | Low byte of the 16-bit indirect pointer into `tilemode` VRAM (`0x0000–0x4FFF`). |
| `$F028` | `TILE_ADDR_HI` | R/W | High byte of the 16-bit indirect pointer into `tilemode` VRAM. |
| `$F029` | `TILE_ADDR_STRIDE` | R/W | Auto-increment step added to `TILE_ADDR` after every `TILE_DATA` read or write (resets to `0x01`). |
| `$F02A` | `TILE_DATA` | R/W | Indirect read/write port to `tilemode` VRAM at `TILE_ADDR`; post-increments `TILE_ADDR` by `TILE_ADDR_STRIDE`. |
| `$F02B` | `SCPU_CTRL` | R/W | Core 2 control (`[0]` `scpu_rst_n`, `[1]` `scpu_irq_n`, `[2]` `scpu_nmi_n`; active-low). Resets to `8'b0000_0110` (held in reset). |

### Interrupts, Timer & Dual-Core Notes

* **IRQ Aggregation:** `cpu_irq_n` is asserted whenever `(int_enable & int_pending) != 0`.
  * `INT_VGA_VSYNC` (`[2]`) and `INT_VGA_HSYNC` (`[3]`) trigger on the rising edge of `o_vga_v_blank` and `o_vga_h_blank`, respectively (synchronized into `cpu_clk`).
  * `INT_CORE2_DOORBELL` (`[4]`) is set whenever Core 2 writes to `$F000`.
* **RAM-Indirect Vectors (Core 1):** On reset, the BIOS installs `RTI` stubs into `$7FFC` (`NMI_VECTOR`) and `$7FFE` (`IRQ_VECTOR`), and the hardware vectors at `$FFFA`/`$FFFE` jump through them (`JMP ($7FFC)` / `JMP ($7FFE)`).
* **Timer:** Always write `TIMER_LO` before `TIMER_HI` (provided by `TIMER_SET_RELOAD(val)` in `timmy65_regs.h`). The counter decrements once per `cpu_phase` cycle and reloads automatically on `0`, setting `INT_PENDING[1]`.
* **Booting Core 2:** With `DUALCORE == 1'b1`, Core 2 starts held in reset (`SCPU_CTRL = 0x06`). Core 1 should load Core 2's code into shared RAM (`$0800–$7FFF`), write Core 2's `RESET` vector to `$7FF8–$7FF9` (and `NMI`/`IRQ` vectors to `$7FF6`/`$7FFA`), and then write `0x07` to `SCPU_CTRL` (`$F02B`) to release reset.

---

## Tilemode Graphics Engine (`tilemode.v`)

When `VIDEO_CTRL[0]` is set to `1`, VGA output switches to `tilemode`, which renders a **256×224** logical surface (2× pixel-doubled to **512×448** inside 640×480 VGA) in **RGB332** format (`8'hE3` = transparent).

Its 20 KB VRAM is accessed indirectly through `TILE_ADDR_LO/HI` (`$F027–$F028`), `TILE_ADDR_STRIDE` (`$F029`), and `TILE_DATA` (`$F02A`):

| VRAM Range | Size | Region |
| :--- | :--- | :--- |
| `0x0000 – 0x0FFF` | 4 KB | FG Tile Art (64 × 8×8 tiles, 64 B each) |
| `0x1000 – 0x1FFF` | 4 KB | BG Tile Art (64 × 8×8 tiles, 64 B each) |
| `0x2000 – 0x23BC` | 957 B | BG Tile Map (33×29 bytes; `[5:0]` index, `[6]` X-flip, `[7]` Y-flip) |
| `0x2400 – 0x27BC` | 957 B | FG Tile Map (33×29 bytes; `[5:0]` index, `[6]` X-flip, `[7]` Y-flip) |
| `0x2800 – 0x28FF` | 256 B | Sprite OAM (64 sprites × 4 bytes: enable/index, X, Y, size/flip/layer) |
| `0x2900 – 0x2908` | 9 B | Layer control (`0x2900`), BG/FG fine scroll, default colors, and coarse tile offsets |
| `0x3000 – 0x4FFF` | 8 KB | Sprite Art (up to 128 × 8×8 or 32 × 16×16 sprites) |

---

## BIOS Monitor (Timmy65 Wozmon)

At reset, the BIOS prints `TIMMY65 WOZMON` over UART and drops into a `\` prompt. Input is case-insensitive and supports backspace and `ESC` line cancel.

| Command | Action |
| :--- | :--- |
| `F800` | Examine single byte at `$F800` |
| `F800.F83F` | Hex dump range `$F800..$F83F` (8 bytes per line) |
| `0300: A9 42 60` | Deposit sequential bytes starting at `$0300` |
| `0300R` | Execute code at `$0300` (monitor pushes a return address so `RTS` returns to the prompt) |
| `0300L` | Disassemble 16 65C02 instructions starting at `$0300` (`L` alone continues from the next |
| `0300!` | Assemble 16 65C02 instructions starting at `$0300` (`!` alone continues from the next address) |
| `ESC` | Cancel current input line |

---

## C SDK (`timmy65.h`)

Include `timmy65.h` in `cc65` projects to pull in all platform headers:

* **`timmy65_regs.h`:** Memory map macros (`MAIN_MEM_*`, `VGA_MEM`, `VGA_COLS = 80`, `VGA_ROWS = 50`), `NMI_VECTOR`/`IRQ_VECTOR`, MMIO register accessors, and `TIMER_SET_RELOAD(val)`.
* **`timmy65_console.h`:** 80×50 VGA text console (`vga_cell_ptr`, `c_clear`, `c_gotoxy`, `c_getx`/`c_gety`, `c_scroll`, `c_putc`, `c_puts`, `c_put_hex8`/`16`, and `c_gets` with optional UART echo).
* **`timmy65_uart.h`:** Blocking serial helpers (`uart_getc_blocking`, `uart_putc_blocking`).
* **`timmy65_qpi.h`:** Bit-banged Quad-IO (QPI) SRAM driver over any of the four 8-bit GPIO banks (`bit 0 = SCK`, `bit 1 = CS`, `bits 7:4 = SIO3:SIO0`), including SPI-to-QIO bootstrap (`qpi_enter_qio`), single-nibble/byte helpers, and 65C02 assembly-accelerated burst transfers (`qpi_read_bytes_asm`, `qpi_write_bytes_asm`).