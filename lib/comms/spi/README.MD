# SPI Controller & Peripheral Core (`spi` / `spip`)

A lightweight, synthesizable Verilog **SPI Mode 0 (CPOL = 0, CPHA = 0)** full-duplex controller and peripheral implementation, complete with a self-checking multi-clock testbench.

## Features

* **Full-Duplex Mode 0 Operation:** Shifts out MSB-first on the falling edge of `sck_pin` and samples incoming data on the rising edge (`CPOL = 0`, `CPHA = 0`).
* **Multi-Byte Burst Framing (`spi`):** Explicit `cs_start` and `cs_end` inputs let the controller hold `cs_pin` low across back-to-back byte transfers without toggling chip select between bytes.
* **Runtime Clock Divider (`spi`):** 4-bit `div` input dynamically sets the `sck_pin` half-period (`div + 1` system clocks).
* **Synchronized Peripheral Front-End (`spip`):** 2-flip-flop synchronizers on `cs_pin`, `sck_pin`, and `mosi_pin` allow the peripheral to safely receive SPI traffic from an asynchronous external clock domain.
* **Single-Cycle Byte Handshake (`spip`):** Pulses `ready` for one `clk` cycle on the 8th rising `sck_pin` edge so downstream logic can latch `mosi_byte` and present the next `miso_byte` before the next byte begins.

## Repository Contents

| File | Description |
| :--- | :--- |
| `spi.v` | SPI Mode 0 controller (`spi`) with programmable clock division and manual CS start/end framing. |
| `spip.v` | SPI Mode 0 peripheral (`spip`) with 2FF input synchronization and streaming multi-byte support. |
| `spi_tb.v` | Self-checking full-duplex testbench verifying back-to-back multi-byte transfers (`0x11, 0x22` ↔ `0x33, 0x44`) across a `10x` phase-offset peripheral clock. |

---

## Module Interfaces

### 1. SPI Controller (`spi`)

#### Ports

| Port | Direction | Width | Description |
| :--- | :--- | :--- | :--- |
| `clk` | Input | 1 | System clock. |
| `rst_n` | Input | 1 | Active-low synchronous reset. |
| `valid` | Input | 1 | Pulse high while `idle` is `1` to latch inputs and start a byte transfer. |
| `idle` | Output | 1 | High when the controller is ready for a new byte and `miso_byte` is valid. |
| `div` | Input | 4 | Clock divider (`sck_pin` half-period = `div + 1` `clk` cycles). |
| `cs_start` | Input | 1 | Value driven onto `cs_pin` at the start of the byte transfer (typically `1'b0`). |
| `cs_end` | Input | 1 | Value driven onto `cs_pin` after the 8th bit completes (`1'b0` to continue burst, `1'b1` to deassert). |
| `mosi_byte` | Input | 8 | Transmit byte (MSB sent first). |
| `miso_byte` | Output | 8 | Received byte (valid when `idle == 1`). |
| `cs_pin` | Output | 1 | SPI Chip Select (active-low, idles high). |
| `sck_pin` | Output | 1 | SPI Serial Clock (`CPOL = 0`, idles low). |
| `mosi_pin` | Output | 1 | Controller Out, Peripheral In. |
| `miso_pin` | Input | 1 | Controller In, Peripheral Out. |

#### Transfer Sequence (`spi`)
1. When `idle == 1` and `valid == 1`, `spi` captures `mosi_byte`, drives `cs_pin <= cs_start`, outputs `mosi_byte[7]` onto `mosi_pin`, and deasserts `idle`.
2. `sck_pin` toggles every `div + 1` cycles for 8 full clock periods:
   * **Rising edge (`0 -> 1`):** Peripheral samples `mosi_pin`.
   * **Falling edge (`1 -> 0`):** `spi` samples `miso_pin` into `miso_byte[0]` and shifts out the next MOSI bit.
3. On the 8th falling edge, `cs_pin` updates to `cs_end`, `idle` returns to `1`, and the completed `miso_byte` is ready to read.

---

### 2. SPI Peripheral (`spip`)

#### Ports

| Port | Direction | Width | Description |
| :--- | :--- | :--- | :--- |
| `clk` | Input | 1 | Peripheral system clock (recommended $\ge 6\times$–$10\times$ `sck_pin` frequency for clean 2FF edge detection). |
| `rst_n` | Input | 1 | Active-low synchronous reset. |
| `ready` | Output | 1 | Pulses high for 1 `clk` cycle when a full byte has been received in `mosi_byte`. |
| `mosi_byte` | Output | 8 | Byte received from the controller (valid on the cycle `ready == 1`). |
| `miso_byte` | Input | 8 | Byte to transmit back to the controller on the current/next frame. |
| `cs_pin` | Input | 1 | SPI Chip Select (active-low). |
| `sck_pin` | Input | 1 | SPI Serial Clock (`CPOL = 0`). |
| `mosi_pin` | Input | 1 | Controller Out, Peripheral In. |
| `miso_pin` | Output | 1 | Controller In, Peripheral Out. |

#### Transfer Sequence (`spip`)
1. While `cs_pin` is high (`FSM_IDLE`), `spip` waits for `cs_pin` to go low.
2. When `cs_pin` asserts low, `spip` immediately preloads `miso_byte[7]` onto `miso_pin` so bit 7 is stable prior to the first rising `sck_pin` edge.
3. On each synchronized rising edge of `sck_pin`, `mosi_pin` shifts into `mosi_byte`; on the 8th bit, `ready` pulses high for one `clk` cycle.
4. On each synchronized falling edge of `sck_pin`, the next MISO bit is shifted out onto `miso_pin` (or `miso_byte` is reloaded at the start of a back-to-back byte while `sck_pin` is low).
5. When `cs_pin` returns high, `spip` returns to `FSM_IDLE`.

---

## Usage Example (2-Byte Full-Duplex Burst)

```verilog
// Byte 1: Assert CS low (cs_start = 0) and keep CS low after byte 1 (cs_end = 0)
mosi_byte <= 8'h11;
cs_start  <= 1'b0;
cs_end    <= 1'b0;
valid     <= 1'b1;

// Wait for idle == 1, read miso_byte (first response byte), then send Byte 2:
// Keep CS low (cs_start = 0) and release CS high at end (cs_end = 1)
mosi_byte <= 8'h22;
cs_start  <= 1'b0;
cs_end    <= 1'b1;
valid     <= 1'b1;
```

---

## Running the Simulation

The testbench (`spi_tb.v`) connects `spi` (clocked at 50 MHz, `div = 0` for a 25 MHz `sck_pin`) to `spip` (clocked at 500 MHz with a `0.35 ns` phase offset) and verifies a bidirectional 2-byte burst (`0x11, 0x22` on MOSI and `0x33, 0x44` on MISO).

### With Verilator

```bash
verilator --binary --trace -Wall spi_tb.v
./obj_dir/Vspi_tb
gtkwave spi_tb.vcd
```

### With Icarus Verilog

```bash
iverilog -o spi_tb.vvp spi_tb.v
vvp spi_tb.vvp
gtkwave spi_tb.vcd
```