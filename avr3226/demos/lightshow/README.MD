# ATtiny3226 Turing-Complete WS2812B Lightshow Controller

A wireless, programmable WS2812B LED controller built around an **ATtiny3226** microcontroller, an external **SPI EEPROM**, and an **HC-12** serial transceiver. 

Rather than hardcoding light patterns in firmware, the ATtiny3226 runs a custom **32-bit Virtual Machine (VM)** with 8 general-purpose 16-bit registers, a 256-entry call/data stack, dual RAM frame buffers, and 28 opcodes. Lightshow programs and static LED frames are assembled on a Linux host using a Python 3 script and uploaded wirelessly (or over serial) via a C loader utility.

---

## 1. System Architecture

```text
+-------------------+       Serial / HC-12 (9600 baud)       +-------------------------+
|    Linux Host     | <====================================> |       ATtiny3226        |
|                   |        Custom Framed Protocol          |        (20 MHz)         |
|  - asm.py         |        (CRC-8 + ACK / Turbo)           |  - Show Mode (VM)       |
|  - loader.c       |                                        |  - Programming Mode     |
+-------------------+                                        +-----+-------------+-----+
                                                                   |             |
                                                         SPI (10 MHz)        PB0 (Pin 9)
                                                         CS = PC3 (13)       Inline ASM
                                                                   |             |
                                                                   v             v
                                                           +---------------+ +-----------+
                                                           |  SPI EEPROM   | | WS2812B   |
                                                           | (23CSM01,     | | LED Strip |
                                                           |  128 KB)      | | / Matrix  |
                                                           +---------------+ +-----------+
```

### Repository Components
| File | Role |
| :--- | :--- |
| **Firmware (`.ino`)** | Main ATtiny3226 Arduino/megaTinyCore sketch implementing the VM, show loop, and programming mode. |
| `ws2812pb0.h` | Cycle-accurate inline AVR assembly WS2812B bit-banging driver for pin `PB0` at 20 MHz. |
| `memory.h` | SPI driver for 24-bit addressed EEPROM (`23CSM01`) and SRAM (`23A1024`) with 256-byte page writes. |
| `network.h` | Shared C header for point-to-point framed serial communication with CRC-8 and ACKs. |
| `asm.py` | Python 3 assembler and linker that compiles high-level Python routines into 2048-line hex sequences. |
| `loader.c` | Linux CLI tool to upload/download frames, sequences, and full EEPROM backups over serial/HC-12. |
| `makefile` | Builds `loader` and provides a `demo` upload target. |

---

## 2. Hardware & Pinout

* **MCU:** ATtiny3226 running at **20 MHz** (compiled with `megaTinyCore`).
* **WS2812B Data Out:** `PB0` (Arduino Pin `9` in megaTinyCore).
  * Driven via `blastWs2812Pb0()` with interrupts disabled (`cli()`).
  * Timing: 25 cycles/bit ($1.25\text{ }\mu\text{s}$ at 20 MHz). `0` = 8 cycles HIGH (400 ns) / 17 cycles LOW (850 ns); `1` = 16 cycles HIGH (800 ns) / 9 cycles LOW (450 ns).
* **SPI EEPROM (`23CSM01` - 1 Mbit / 128 KB):**
  * Uses alternate SPI pinout via `SPI.swap(1)` at 10 MHz (`SPI_MODE0`, `MSBFIRST`).
  * Chip Select (`EEPROM_PIN`): `PC3` (Arduino Pin `13`).
  * Page size: `256` bytes (`EEPROM_PAGE`).
* **Wireless / Serial (`HC-12`):**
  * Baud rate: `9600` (8N1).
  * Configured via `NET_DEVICE` in firmware (`Serial` by default; change to `Serial1` when using the dedicated HC-12 UART).
  * Device address: `OUR_NET_ADDR = 0x01` (`0x00` is the host programmer, `0xFF` is broadcast).

### Power & Brightness Safety
To prevent brownouts or overcurrent on large LED strings, both the firmware (`sanity_frame()`) and `loader.c` enforce a maximum channel brightness of **`LED_MAX = 32`** (out of 255).

---

## 3. EEPROM Memory Map

The 128 KB EEPROM is partitioned into **128 static LED frame slots** followed by **2048 VM instructions** (sequence memory).

| Region | Start Address | Size | Description |
| :--- | :--- | :--- | :--- |
| **Frame Slots (0–127)** | `0x00000` | `128 * LEDS * 3` bytes | 128 pre-stored LED frames in **GRB** byte order. |
| **Sequence Memory** | `128 * LEDS * 3` | `8,192` bytes (`2048 * 4`) | VM program instructions (2048 × 32-bit big-endian words). |

*Note: For `LEDS = 256` (16×16 matrix), frames occupy `0x00000`–`0x17FFF` (98,304 bytes) and sequence memory starts at `0x18000`.*

---

## 4. Virtual Machine (VM) Specification

### State & Registers
* **Program Counter (`seq_idx`):** 11-bit index (`0` to `2047`), wraps modulo `SEQ_MAX` (2048).
* **Registers (`seq_reg[0..7]`):** 8 × 16-bit unsigned integer registers (`r0`–`r7`).
* **Stack (`seq_stack[0..255]`):** 256 × 16-bit entries, shared by subroutine calls (`CALL`/`RET`) and general data (`PUSH`/`POP`/`ALLOC_S`/`LD_S`/`ST_S`).
* **Frame Buffers (`led_data[0..1]`):** Two RAM buffers of `LEDS * 3` bytes each (GRB order).

### Instruction Format
Every instruction is **4 bytes** (32 bits), stored big-endian in EEPROM:
```text
[ cmd (8 bits) ] [ arg1 (8 bits) ] [ arg2 (8 bits) ] [ arg3 (8 bits) ]
```

### Instruction Set Architecture (ISA)

#### Frame & LED Operations
| Opcode | Mnemonic | `asm.py` Method | Description |
| :--- | :--- | :--- | :--- |
| `0x00` | `BLAST` | `blast(buf, load, frame)` | Output `led_data[buf]` to WS2812Bs. If `load=True` (`arg1[1]=1`), loads EEPROM `frame` (`arg2:arg3`) into `buf` first. Enforces a **50 ms** minimum delay. |
| `0x01` | `ROTATE` | `rotate(buf, dist)` | Rotate `led_data[buf]` by `dist` LEDs (`{arg1[1], arg2}`, capped at `LEDS`). |
| `0x02` | `SHIFT` | `shift(buf, dist)` | Shift `led_data[buf]` left by `dist` LEDs, zero-filling the tail. |
| `0x0D` | `REG_LF` | `load_frame_reg(buf, idx_reg)` | Load EEPROM frame `(reg[idx_reg] & 0x7F)` into `led_data[buf]`. |
| `0x0E` | `REG_LD_F` | `ld_f(dst, buf, offset_reg \| addr=)` | Load byte from `led_data[buf][offset]` into `reg[dst]`. Offset is clamped to `LEDS*3 - 1`. |
| `0x0F` | `REG_ST_F` | `st_f(buf, offset_reg, src \| addr=)` | Store low byte of `reg[src]` into `led_data[buf][offset]`. Offset is clamped to `LEDS*3 - 1`. |
| `0x10` | `QUANT` | `quant(src_buf)` | Shift every byte in `led_data[src_buf]` right by 6 bits and store in the opposing buffer (`src_buf ^ 1`). |

#### Register & ALU Operations
*For ALU ops supporting immediates, `arg1[7] == 1` selects the 16-bit immediate in `arg2:arg3`; `arg1[7] == 0` selects source register `arg1[5:3]`. Destination is `arg1[2:0]`.*

| Opcode | Mnemonic | `asm.py` Method | Description |
| :--- | :--- | :--- | :--- |
| `0x03` | `REG_LDI` | `ldi(reg, val)` | `reg = val` (16-bit immediate). |
| `0x04` | `REG_ADD` | `add(dst, src_reg= \| imm=)` | `dst += src` |
| `0x05` | `REG_SUB` | `sub(dst, src_reg= \| imm=)` | `dst -= src` |
| `0x06` | `REG_MUL` | `mul(dst, src_reg= \| imm=)` | `dst *= src` |
| `0x07` | `REG_SHR` | `shr(dst, src_reg= \| imm=)` | `dst >>= src` (register shift masked by `& 15`). |
| `0x08` | `REG_AND` | `and_(dst, src_reg= \| imm=)` | `dst &= src` |
| `0x09` | `REG_OR` | `or_(dst, src_reg= \| imm=)` | `dst |= src` |
| `0x0A` | `REG_XOR` | `xor(dst, src_reg= \| imm=)` | `dst ^= src` |
| `0x0B` | `REG_NOT` | `not_(dst, src_reg)` | Logical negation: `dst = !src_reg` (`0` or `1`). |
| `0x16` | `REG_MOV` | `mov(dst, src)` | `dst = src` |
| `0x17` | `REG_DIV` | `div(dst, src_reg \| imm=)` | Unsigned integer division: `dst /= src` |
| `0x18` | `REG_MOD` | `mod(dst, src_reg \| imm=)` | Unsigned modulo: `dst %= src` |

#### Control Flow, Stack & Timing
| Opcode | Mnemonic | `asm.py` Method | Description |
| :--- | :--- | :--- | :--- |
| `0x0C` | `REG_JCC` | `jmp(t)`, `jnz(r, t)`, `jz(r, t)` | Conditional/unconditional jump to 11-bit address `t`. Condition in `arg1[5:3]`: `0`=JMP, `1`=JNZ, `2`=JZ. |
| `0x11` | `CALL` | `call(target)` | Push `(seq_idx + 1) & 0x7FF` to stack and jump to `target`. |
| `0x12` | `RET` | `ret()` | Pop return address from stack into `seq_idx`. |
| `0x13` | `DELAY` | `delay_10ms(units)` | Wait `units * 10 ms` (0–2550 ms) while polling for incoming network frames. |
| `0x14` | `REG_PUSH` | `push(reg)` | Push 16-bit `reg` onto VM stack. |
| `0x15` | `REG_POP` | `pop(reg)` | Pop 16-bit value from VM stack into `reg`. |
| `0x19` | `ALLOC_S` | `alloc_s(n)` / `free_s(n)` | Adjust stack pointer `sp` up (`arg1[0]=1`) or down (`arg1[0]=0`) by `n` entries. |
| `0x1A` | `REG_LD_S` | `ld_s(dst, depth)` | `reg[dst] = stack[sp - depth]` (`depth=1` is top of stack). |
| `0x1B` | `REG_ST_S` | `st_s(depth, src)` | `stack[sp - depth] = reg[src]` (`depth=1` is top of stack). |

---

## 5. Network Protocol (`network.h`)

The serial link uses a lightweight, non-streaming packet protocol with CRC-8 verification (polynomial `0x07`).

### Packet Structure
```text
+------+------+------+-----+--------+----------+---------------------+----------+
| SYNC | SRC  | DST  | CMD | PAYLEN | HDR_CRC8 | PAYLOAD (1..64 B)   | PAY_CRC8 |
| 0x55 | 1 B  | 1 B  | 1 B |  1 B   |   1 B    |                     |   1 B    |
+------+------+------+-----+--------+----------+---------------------+----------+
```

* **Standard Commands (`cmd < 0x80`):** Automatically ACKed by the receiver (`NET_CMD_ACK = 0x00`) echoing the payload back.
* **Turbo Commands (`cmd >= 0x80`):** No separate ACK is sent; the device's data response packet acts as the acknowledgment.

### Application Commands
| Command | ID | Type | Description |
| :--- | :--- | :--- | :--- |
| `NET_CMD_PING` | `0x02` | Standard | Used by `loader` to interrupt Show Mode and enter Programming Mode. |
| `NET_CMD_RESUME` | `0x20` | Standard | Exit Programming Mode and resume Show Mode from current `seq_idx`. |
| `NET_CMD_RESET` | `0x21` | Standard | Reset VM state (`seq_idx`, registers, stack, buffers) and resume Show Mode. |
| `NET_CMD_OFF` | `0x22` | Standard | Clear `led_data[0]` and blast all zeros to turn off LEDs. |
| `NET_CMD_VERSION` | `0x80` | Turbo | Returns 3 bytes: `[APP_VERSION, LEDS_HI, LEDS_LO]`. |
| `NET_CMD_WRITE_EEPROM` | `0x81` | Turbo | Payload: `[addr24 (3B), data...]`. Skips write if EEPROM already matches; writes and returns readback data for verification. |
| `NET_CMD_READ_EEPROM` | `0x82` | Turbo | Payload: `[addr24 (3B), len (1B)]`. Returns `[addr24 (3B), data...]`. |

### Mode Switching
The firmware boots into **Show Mode** (`progmode = 0`). During `DELAY`/`BLAST` waits—or between non-delay instructions—it polls the UART. Receiving any valid frame switches the controller into **Programming Mode** (`progmode = 1`), pausing the lightshow until `NET_CMD_RESUME` or `NET_CMD_RESET` is received.

---

## 6. Workflow: Assembling & Uploading

### Step 1: Write and Assemble a Routine (`asm.py`)
`asm.py` provides `SeqFunction` for building functions with locally scoped labels, `link_functions()` for combining multiple functions and resolving cross-function calls, and `write_hex_file()` to emit the 2048-line hex file.

```python
from asm import SeqFunction, link_functions, write_hex_file, prog_gridtooff, prog_plot222

main = SeqFunction("main")
main.ldi(reg=0, val=0)
main.label("loop")
# ... emit instructions ...
main.jmp("loop")

program, symbols = link_functions([main, prog_gridtooff(16), prog_plot222()])
write_hex_file("sequence_2048.hex", program)
```

Run the script to generate `sequence_2048.hex`:
```bash
python3 asm.py
```

### Step 2: Build the Linux Loader
```bash
make
```

### Step 3: Upload to the ATtiny3226
Syntax:
```bash
./loader <serial_device> <client_hex_addr> <command> [params]
```

#### Common Commands
```bash
# Upload a 2048-line assembled sequence
./loader /dev/ttyUSB0 0x01 write_sequence sequence_2048.hex

# Upload an RGB hex frame file (1 hex RGB value per line) to frame slot 0
./loader /dev/ttyUSB0 0x01 write_frame test0.rgb 0

# Reset VM state and start the lightshow
./loader /dev/ttyUSB0 0x01 reset

# Resume lightshow without resetting VM state
./loader /dev/ttyUSB0 0x01 resume

# Turn all LEDs off (stays in programming mode)
./loader /dev/ttyUSB0 0x01 off

# Read back sequence or frame from EEPROM
./loader /dev/ttyUSB0 0x01 read_sequence dumped.hex
./loader /dev/ttyUSB0 0x01 read_frame dumped.rgb 0

# Full 128 KB EEPROM backup / restore
./loader /dev/ttyUSB0 0x01 backup eeprom_backup.bin
./loader /dev/ttyUSB0 0x01 restore eeprom_backup.bin
```

---

## 7. Gotchas & Notes for Future Maintenance

1. **Keep `LEDS` in Sync:** The firmware currently defines `#define LEDS (16*16)` (256), while `asm.py` has `LEDS = 300`. `loader.c` dynamically queries `LEDS` from the firmware via `NET_CMD_VERSION`, so the firmware is the source of truth—make sure `asm.py` matches it when using `LEDS`-dependent routines.
2. **HC-12 Serial Port:** In the firmware, `NET_DEVICE` is set to `Serial` for direct USB-UART testing. Switch it to `Serial1` when deploying with the HC-12 wireless module.
3. **HC-12 FIFO & Payload Size:** `network.h` notes that HC-12 modules have a 16-byte FIFO, though `NET_PAYLOAD_SZ` is set to `64` in both the firmware and `loader.c`. If you experience dropped packets over RF with an HC-12, lower `NET_PAYLOAD_SZ` (e.g., to `8` or `11`) in both files.
4. **EEPROM Wear Leveling:** `NET_CMD_WRITE_EEPROM` reads the target EEPROM block first and only performs a write cycle if the new data differs, making frequent sequence iterations safe for the EEPROM.