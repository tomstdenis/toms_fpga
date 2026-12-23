# Timmy65 SoC

An 8-bit 65C02-based System-on-Chip written in Verilog-2001, pairing the `cpu_65c02` core with 32 KB of main RAM, a 2 KB Wozmon + disassembler BIOS ROM, an 80×50 VGA text controller, 32-bit GPIO, a 16-bit timer, an interrupt controller, and a buffered UART. Includes a C/assembly runtime SDK targeting `cc65`.

---

## Features

* **CPU Core:** Instantiates `cpu_65c02` in either 1× (`65c02.v`) or 2× BRAM-decoded (`65c02_x2.v`) mode, selected at compile time via `` `define CPU65C02_DUALCLOCK ``.
* **Memory:** 32 KB on-chip main RAM (`$0000–$7FFF`), 4 KB dual-clocked VGA text RAM (`$E000–$EFFF`), and 2 KB BIOS ROM (`$F800–$FFFF`).
* **Video:** 80×50 textmode engine (`textmode.v`) clocked independently on `vga_clk`, outputting 12-bit RGB (`4:4:4`) plus sync, blanking, and active-video (`DE`) signals suitable for VGA or DVI.
* **Peripherals:**
  * **UART:** 16-byte TX/RX FIFOs with configurable baud rate (default `115200` at `10 MHz`).
  * **GPIO:** 32-bit bidirectional I/O (`4 × 8-bit` banks) with per-pin direction control (`gpio_oe`).
  * **Timer:** 16-bit auto-reloading down-counter clocked on `cpu_phase`.
  * **Interrupt Controller:** Maskable `IRQ` aggregator with write-1-to-clear (`W1C`) pending bits for UART RX and Timer.
* **BIOS ROM (`bios.s`):** Wozmon-compatible serial monitor with a built-in 65C02 disassembler and RAM-indirect `IRQ`/`NMI` vectoring.
* **C SDK (`timmy65.h`):** `cc65` headers and libraries for MMIO registers, VGA console output, blocking UART I/O, and GPIO bit-banged QPI SRAM.

---

## Module Interface (`timmy65_soc`)

### Parameters

| Parameter | Default | Description |
| :--- | :--- | :--- |
| `CPU_FREQ_KHZ` | `10_000` | Effective 65C02 bus clock in kHz (used to compute `BAUD_DIV`; automatically doubled when `CPU65C02_DUALCLOCK` is defined) |
| `UART_BAUD` | `115_200` | Target UART baud rate in bps |

### Ports

| Port | Direction | Width | Description |
| :--- | :--- | :--- | :--- |
| `vga_clk` | Input | 1 | Pixel clock for the VGA textmode engine |
| `cpu_clk` | Input | 1 | CPU/bus clock (1× or 2× depending on `CPU65C02_DUALCLOCK`) |
| `rst_n` | Input | 1 | Active-low synchronous reset for the CPU and bus fabric |
| `vrst_n` | Input | 1 | Active-low reset for the VGA clock domain |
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

| Address Range | Size | Region | Notes |
| :--- | :--- | :--- | :--- |
| `$0000 – $7FFF` | 32 KB | Main RAM | `$0024–$0033` BIOS ZP scratch, `$0200–$027F` monitor line buffer, `$7FFC` NMI vector, `$7FFE` IRQ vector |
| `$8000 – $DFFF` | 24 KB | Unmapped | Reads return `$FF` |
| `$E000 – $EFFF` | 4 KB | VGA Text RAM | 80×50 character buffer (4,000 bytes active); CPU write / VGA read |
| `$F000 – $F7FF` | 2 KB | MMIO | Peripheral register space |
| `$F800 – $FFFF` | 2 KB | BIOS ROM | Initialized from `bios_rom.vh`; hardware vectors at `$FFFA–$FFFF` |

---

## MMIO Register Map (`$F000 – $F7FF`)

All MMIO reads are combinational; writes are committed synchronously on `posedge cpu_clk` when `cpu_phase` is high.

| Address | Name | Access | Description |
| :--- | :--- | :--- | :--- |
| `$F000` | `UART_DATA` | R/W | **Read:** Returns latched RX byte and clears RX ready. **Write:** Pushes byte into 16-byte TX FIFO (dropped if full). |
| `$F001` | `UART_STATUS` | R | `[7]` TX FIFO empty, `[6]` TX FIFO full, `[0]` RX latched byte ready. |
| `$F002 – $F005` | `GPIO_DATA0..3` | R/W | **Read:** Samples `gpio_in[31:0]`. **Write:** Drives `gpio_out[31:0]` (4 × 8-bit banks). |
| `$F006 – $F009` | `GPIO_DIR0..3` | R/W | Reads/writes `gpio_oe[31:0]` (`1` = output, `0` = input). |
| `$F00A` | `INT_ENABLE` | R/W | Interrupt enable mask (`[0]` UART RX, `[1]` Timer). |
| `$F00B` | `INT_PENDING` | R/W1C | Pending interrupt flags (`[0]` UART RX, `[1]` Timer). Write `1` to clear a bit. |
| `$F00C` | `TIMER_LO` | R/W | 16-bit timer reload value, low byte. |
| `$F00D` | `TIMER_HI` | R/W | 16-bit timer reload value, high byte. **Writing reloads `timer_counter` and clears `INT_TIMER`.** |

### Interrupts & Timer Notes

* `cpu_irq_n` is asserted whenever `(int_enable & int_pending) != 0`.
* On reset, the BIOS installs `RTI` stubs into the RAM-indirect vectors at `$7FFC` (`NMI_VECTOR`) and `$7FFE` (`IRQ_VECTOR`), and the hardware vectors at `$FFFA`/`$FFFE` jump through them (`JMP ($7FFC)` / `JMP ($7FFE)`). User programs can install ISRs by writing their handler address to `$7FFE` (or `$7FFC`) and enabling the desired bit in `INT_ENABLE`.
* Always write `TIMER_LO` before `TIMER_HI` (provided by `TIMER_SET_RELOAD(val)` in `timmy65_regs.h`). The counter decrements once per `cpu_phase` cycle and reloads automatically on `0`, setting `INT_PENDING[1]`.

---

## BIOS Monitor (Timmy65 Wozmon)

At reset, the BIOS prints `TIMMY65 WOZMON` over UART and drops into a `\` prompt. Input is case-insensitive and supports backspace and `ESC` line cancel.

| Command | Action |
| :--- | :--- |
| `F800` | Examine single byte at `$F800` |
| `F800.F83F` | Hex dump range `$F800..$F83F` (8 bytes per line) |
| `0300: A9 42 60` | Deposit sequential bytes starting at `$0300` |
| `0300R` | Execute code at `$0300` (monitor pushes a return address so `RTS` returns to the prompt) |
| `0300L` | Disassemble 16 65C02 instructions starting at `$0300` (`L` alone continues from the next address) |
| `ESC` | Cancel current input line |

---

## C SDK (`timmy65.h`)

Include `timmy65.h` in `cc65` projects to pull in all platform headers:

* **`timmy65_regs.h`:** Memory map macros (`MAIN_MEM_*`, `VGA_MEM`, `VGA_COLS = 80`, `VGA_ROWS = 50`), `NMI_VECTOR`/`IRQ_VECTOR`, MMIO register accessors, and `TIMER_SET_RELOAD(val)`.
* **`timmy65_console.h`:** 80×50 VGA text console (`vga_cell_ptr`, `c_clear`, `c_gotoxy`, `c_getx`/`c_gety`, `c_scroll`, `c_putc`, `c_puts`, `c_put_hex8`/`16`, and `c_gets` with optional UART echo).
* **`timmy65_uart.h`:** Blocking serial helpers (`uart_getc_blocking`, `uart_putc_blocking`).
* **`timmy65_qpi.h`:** Bit-banged Quad-IO (QPI) SRAM driver over any of the four 8-bit GPIO banks (`bit 0 = SCK`, `bit 1 = CS`, `bits 7:4 = SIO3:SIO0`), including SPI-to-QIO bootstrap (`qpi_enter_qio`), single-nibble/byte helpers, and 65C02 assembly-accelerated burst transfers (`qpi_read_bytes_asm`, `qpi_write_bytes_asm`).
