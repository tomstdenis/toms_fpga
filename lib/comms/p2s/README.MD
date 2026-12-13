# Parallel-to-Serial (`p2s`) Shift Register Core

A compact, parameterized Verilog driver and behavioral device model for interfacing with asynchronous parallel-load shift registers such as the **CD4021** (NES / SNES controllers) and **74HC165**.

---

## Features

* **Dual-Device Support:** Configurable latch polarity (`LATCH_POL`) supports both active-high (`CD4021`) and active-low (`74HC165`) parallel-load controls.
* **Arbitrary Bit Widths:** Parameterized `BITS` width handles single 8-bit registers (NES), chained 16-bit registers (SNES), or wider daisy-chained arrays.
* **Configurable Shift Clock:** Built-in clock divider (`CLKDIV`) generates clean, phase-aligned `p_clk` and `p_shld` waveforms for external cabling and slow CMOS logic.
* **Synchronized Input:** Includes a 2-flip-flop synchronizer on `ser_in` to prevent metastability across external cable interfaces.
* **Tiny Footprint:** Synthesizes to **~28 DFFs and ~34 LUT4s** on iCE40.

---

## Repository Contents

| File | Description |
| :--- | :--- |
| `p2s.v` | Master/controller shift-register reader module (`p2s`). |
| `p2s_dev.v` | Synthesizable behavioral model of a CD4021 / 74HC165 shift register (`p2s_dev`) for simulation and hardware emulation. |
| `p2s_tb.v` | Self-checking testbench using an oversampled, phase-offset slave clock (`10x`) to verify edge timing and data integrity. |

---

## Module Interface (`p2s`)

### Parameters

| Parameter | Default | Description |
| :--- | :--- | :--- |
| `LATCH_POL` | `1'b1` | Polarity of `p_shld` that triggers parallel load (`1'b1` = CD4021, `1'b0` = 74HC165). |
| `BITS` | `8` | Number of bits to sample per transaction (e.g., `8` for NES, `16` for SNES). |
| `CLKDIV` | `25` | System clock cycles per half-period of `p_clk` (half-period = `CLKDIV + 1` cycles). |

### Ports

| Port | Direction | Width | Description |
| :--- | :--- | :--- | :--- |
| `clk` | Input | 1 | System clock. |
| `rst_n` | Input | 1 | Active-low synchronous reset. |
| `start` | Input | 1 | Pulse high for at least 1 `clk` cycle to initiate a read transaction. |
| `done` | Output | 1 | Pulses high for 1 `clk` cycle when `data_out` is valid. |
| `data_out` | Output | `BITS` | Captured parallel data word. |
| `ser_in` | Input | 1 | Serial data input from the shift register (`Q8` / `QH`). |
| `p_clk` | Output | 1 | Shift clock output to the external shift register. |
| `p_shld` | Output | 1 | Parallel load / shift control output (`LATCH` / `SH/LD`). |

---

## Protocol & Timing Overview

Both the **CD4021** and **74HC165** perform an **asynchronous parallel load** when `p_shld` is asserted (`LATCH_POL`), immediately presenting the final stage bit on `ser_in` before any shift clock edge occurs:

1. **Idle:** `p_clk` is held low (`0`) and `p_shld` rests at `~LATCH_POL`.
2. **Start & Latch:** When `start` is pulsed, `p2s` waits for the next internal timer tick, asserts `p_shld = LATCH_POL` for one half-period, and captures the first bit directly from `ser_in`.
3. **Shift Loop:** `p_shld` returns to `~LATCH_POL` and `p_clk` toggles for `BITS - 1` cycles:
   * External device shifts on the **rising edge** of `p_clk`.
   * `p2s` samples `ser_in` on the **falling edge** of `p_clk`, providing half a clock period of setup/settling time.
4. **Complete:** After all `BITS` are captured, `p_clk` returns low and `done` pulses high for one `clk` cycle.

---

## Usage Example (NES / SNES Controller)

### NES Controller (8-bit CD4021)

```verilog
p2s #(
    .LATCH_POL(1'b1),
    .BITS(8),
    .CLKDIV(125)        // ~100 kHz shift clock at 25 MHz sys_clk
) nes_pad (
    .clk      (sys_clk),
    .rst_n    (rst_n),
    .start    (frame_tick),
    .done     (nes_valid),
    .data_out (nes_buttons_n), // Active-low: {A, B, Sel, Start, Up, Down, Left, Right}
    .ser_in   (nes_data),
    .p_clk    (nes_clk),
    .p_shld   (nes_latch)
);
```

### SNES Controller (16-bit Chained CD4021)

```verilog
p2s #(
    .LATCH_POL(1'b1),
    .BITS(16),
    .CLKDIV(125)
) snes_pad (
    .clk      (sys_clk),
    .rst_n    (rst_n),
    .start    (frame_tick),
    .done     (snes_valid),
    .data_out (snes_buttons_n),
    .ser_in   (snes_data),
    .p_clk    (snes_clk),
    .p_shld   (snes_latch)
);
```

---

## Running the Simulation

The included testbench (`p2s_tb.v`) instantiates `p2s` alongside `p2s_dev` clocked by an asynchronous `10x` clock (`clk10`) with phase offset and generates a VCD waveform dump (`p2s_tb.vcd`).

### With Verilator

```bash
verilator --binary --trace -Wall p2s_tb.v
./obj_dir/Vp2s_tb
gtkwave p2s_tb.vcd
```

### With Icarus Verilog

```bash
iverilog -o p2s_tb.vvp p2s_tb.v
vvp p2s_tb.vvp
gtkwave p2s_tb.vcd
```