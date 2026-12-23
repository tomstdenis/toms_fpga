# cpu_65c02

A Verilog-2001 implementation of the WDC 65C02 microprocessor, designed for FPGA synthesis with two architectural variants sharing a common module interface and testbench:

* **`65c02.v` (1x core):** Single-clock FSM with direct `case (opcode_ea)` decode.
* **`65c02_x2.v` (2x core):** Double-clocked (`phase`-pumped) FSM that offloads instruction decode into a 256×32-bit block-RAM lookup table (`decoder_rom`) and collapses shared retirement logic to reduce LUT utilization.

---

## Features

* **65C02 ISA Support:**
  * Standard 6502 instruction set plus 65C02 extensions: `BRA`, `STZ`, `INC A` / `DEC A`, `PHX` / `PHY` / `PLX` / `PLY`, `TRB` / `TSB`, `BIT` immediate & indexed, `JMP (abs,X)`, and `($zp)` zero-page indirect addressing.
  * Rockwell/WDC bit-manipulation instructions: `BBR0`–`BBR7`, `BBS0`–`BBS7`, `RMB0`–`RMB7`, and `SMB0`–`SMB7`.
  * Binary and BCD (Decimal) arithmetic for `ADC` and `SBC`.
* **Cycle-Accurate Timing:** Models page-crossing cycle penalties for indexed addressing (`abs,X`, `abs,Y`, `(zp),Y`) and taken branches, as well as RMW write-back cycles.
* **Reset & Interrupts:**
  * Active-low `rst_n` initializes `SP = $FF`, `A/X/Y = $00`, `D = 1`, and boots via a synthesized `JMP` through the reset vector at `$FFFC`/`$FFFD`.
  * Active-low `irq_n` (masked by `SR[I]`) pushes `PC` and `SR`, sets `I`, clears `D`, and vectors through `$FFFE`/`$FFFF`. `BRK` follows the same vector with the `B` bit set on the stacked status byte.
  * *Note:* `nmi_n` is exposed on the module port list for interface compatibility but is not yet wired internally.
* **Undefined Opcodes:** Unimplemented opcodes fall through to `fetch_next()` (1-byte NOP behavior).

---

## Module Interface

Both `65c02.v` and `65c02_x2.v` implement the same `cpu_65c02` module signature:

| Port | Direction | Width | Description |
| :--- | :--- | :--- | :--- |
| `clk` | Input | 1 | System clock (1× bus rate for `65c02.v`, 2× bus rate for `65c02_x2.v`) |
| `phase` | Output | 1 | Internal phase indicator (held high in 1× core; toggles every `clk` in 2× core) |
| `rst_n` | Input | 1 | Active-low synchronous reset |
| `nmi_n` | Input | 1 | Active-low NMI input (reserved) |
| `irq_n` | Input | 1 | Active-low level-triggered IRQ input |
| `bus_addr` | Output | 16 | 16-bit memory/MMIO address bus |
| `bus_din` | Output | 8 | Write data driven *from* CPU to the bus |
| `bus_dout` | Input | 8 | Read data driven *from* the bus to the CPU |
| `bus_wr_en` | Output | 1 | Active-high synchronous write enable |
| `bus_oe` | Output | 1 | Active-high read enable |

### Bus Timing & Clocking

* **Read/Write Model:** The core expects combinational (asynchronous) read data on `bus_dout` when `bus_oe` is asserted (valid before the next sampling clock edge), and synchronous writes on `posedge clk` when `bus_wr_en` is asserted.
* **2× Clocking (`65c02_x2.v`):**
  * **`phase == 0`:** On `bus_cycle == 0`, latches `bus_dout` into `opcode_l` and feeds `opcode_ea` into the synchronous `decoder_rom` BRAM.
  * **`phase == 1`:** Advances `bus_cycle`, executes the decoded RHS and retirement tasks, and updates bus outputs.

---

## Architecture & File Layout

The core separates operand fetching from instruction retirement:

* **RHS / Addressing Tasks (`65c02_rhs.v`):** Shared tasks (`addr_*` and `rhs_*`) that step through `bus_cycle` to compute effective addresses (`addr_type` 0–3) and fetch operands, asserting `addr_done` or `rhs_done` when ready.
* **Retirement Tasks (`65c02_retire.v`, `65c02_x2_retire.v`):** Execute ALU write-backs, flag updates, RMW cycles (`rmw_cycle`), branches, stack operations, and `fetch_next()`. The `x2` variant uses a 3-bit sub-opcode field (`decoder_op3 = decoder_vector[31:29]`) and temporary registers (`cmp_tmp`, `incdec_tmp`) to merge similar instructions (e.g., `CMP`/`CPX`/`CPY`, `PUSH`/`POP`, `STA`/`STX`/`STY`/`STZ`, `TRB`/`TSB`).
* **Combinational ALU:** Computes candidate results and flag sets in parallel for `ADC`, `SBC`, `AND`, `EOR`, `ORA`, `ASL`, `LSR`, `ROL`, `ROR`, and `BIT`.

| File | Purpose |
| :--- | :--- |
| `65c02.v` | 1×-clocked `cpu_65c02` core |
| `65c02_retire.v` | Instruction retirement tasks for the 1× core |
| `65c02_x2.v` | 2×-clocked `cpu_65c02` core with BRAM decoder ROM |
| `65c02_x2_retire.v` | Merged/optimized retirement tasks for the 2× core |
| `65c02_x2_bits.vh` | Bit-position `` `define ``s for the 32-bit `decoder_vector` |
| `65c02_x2_rom.vh` | Initialization table for `decoder_rom[0:255]` |
| `65c02_rhs.v` | Addressing-mode and RHS fetch tasks (shared by both cores) |
| `65c02_tb.v` | Self-checking testbench (supports 1× and 2× builds) |

---

## Simulation & Verification

`65c02_tb.v` instantiates a 64 KB flat memory model and runs self-checking tests for reset, `IRQ`, and 23 instruction-class suites (`tests/*.v`), verifying `PC`, `SP`, `A`, `X`, `Y`, `SR`, `bus_cycle == 0`, and target memory contents after exact cycle counts.

### Running with Icarus Verilog

**1× core** (writes `65c02.vcd`):
```sh
iverilog -I.. -o sim_1x 65c02_tb.v
vvp sim_1x