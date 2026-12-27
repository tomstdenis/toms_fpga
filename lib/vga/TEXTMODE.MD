# `textmode` Hardware Text Display Driver

`textmode` is a parameterized VGA text-mode display controller written in Verilog. It reads character (and optional color attribute) cells from external memory, looks up 8×8 glyph bitmaps from an internal 2 KB font ROM, and outputs a **640×480** VGA video stream with a **640×400** active text region and dynamic 2× horizontal/vertical font scaling.

---

## 1. Key Features & Specifications

* **VGA Timing & Active Region:** Generates standard 640×480 VGA timing (`800×525` total), displaying text across the top **640×400** region (`V_VISIBLE`) while blanking lines `400..479` to spaces (`0x0020`).
* **Dynamic Font Scaling (`x_dbl`, `y_dbl`):** Supports independent 2× horizontal and vertical scaling of the 8×8 base font, yielding four text resolutions on the default 640×400 canvas:
* `x_dbl=0, y_dbl=0` — **80×50** characters (8×8 cells, 4,000 cells)
* `x_dbl=1, y_dbl=0` — **40×50** characters (16×8 cells, 2,000 cells)
* `x_dbl=0, y_dbl=1` — **80×25** characters (8×16 cells, 2,000 cells)
* `x_dbl=1, y_dbl=1` — **40×25** characters (16×16 cells, 1,000 cells)


* **Flexible Pixel Clock (`CLK_REG`):** Operates natively at **25 MHz** (`CLK_REG = 1'b1`) or double-pumped at **50 MHz** (`CLK_REG = 1'b0`, divided internally via `phase`).
* **Monochrome & Color Modes (`SYMBOL_BITS`):**
* `SYMBOL_BITS == 8`: Monochrome green-on-black text.
* `SYMBOL_BITS != 8` (typically `16`): 4-bit `IRGB` foreground and 4-bit `IRGB` background color per character cell.


* **External Text Buffer Interface:** 12-bit read address (`rd_addr`, addressing up to 4,096 cells) with configurable fetch lead time (`X_FETCH_DELAY`) for synchronous 1-wait-state RAMs.
* **Internal Font ROM:** 2 KB synchronous ROM (`font_rom[0:2047]`, 256 glyphs × 8 bytes) loaded via ``include "vga/blocks/fontrom.vh"`.



---

## 2. Module Parameters

| Parameter | Default | Description |
| --- | --- | --- |
| `X_FETCH_DELAY` | `2` | Memory fetch lead time in pixels (`1` = combinational RAM, `2+` = synchronous RAM) |
| `H_VISIBLE` | `640` | Horizontal visible pixels |
| `H_FRONT` | `16` | Horizontal front porch (pixels) |
| `H_SYNC` | `96` | Horizontal sync pulse width (pixels) |
| `H_BACK` | `48` | Horizontal back porch (pixels) |
| `H_TOTAL` | `800` | Total horizontal pixels per scanline |
| `V_VISIBLE` | `400` | Vertical active text height (scanlines) |
| `V_VISIBLE_S` | `480` | Vertical VGA visible screen height (used for `active_video`, `v_sync`, `v_blank`) |
| `V_FRONT` | `7` | Vertical front porch (scanlines) |
| `V_SYNC` | `2` | Vertical sync pulse width (scanlines) |
| `V_BACK` | `33` | Vertical back porch (scanlines) |
| `V_TOTAL` | `525` | Total vertical scanlines per frame |
| `CLK_REG` | `1'b1` | Clock divider select: `1'b1` = 25 MHz clock, `1'b0` = 50 MHz clock |
| `SYMBOL_BITS` | `8` | Bits per character cell in external memory (`8` = mono, e.g. `16` = color + ASCII) |

---

## 3. Port Interface

### Clocks, Reset & Mode Control

| Port | Dir | Width | Description |
| --- | --- | --- | --- |
| `clk` | `in` | 1 | Pixel clock (25 MHz when `CLK_REG == 1`, 50 MHz when `CLK_REG == 0`) |
| `rst_n` | `in` | 1 | Active-low synchronous reset |
| `x_dbl` | `in` | 1 | Horizontal character doubling (`0` = 8 px wide, `1` = 16 px wide) |
| `y_dbl` | `in` | 1 | Vertical character doubling (`0` = 8 px tall, `1` = 16 px tall) |

### External Memory Interface

| Port | Dir | Width | Description |
| --- | --- | --- | --- |
| `rd_addr` | `out` | 12 | Linear character cell address (`0..4095`), assumes 1 wait state on read |
| `rd_data` | `in` | `SYMBOL_BITS` | Character (and optional attribute) data returned from external text memory |

### VGA Output Interface

| Port | Dir | Width | Description |
| --- | --- | --- | --- |
| `h_sync` | `out` | 1 | Active-low horizontal sync (combinational from `x`) |
| `h_blank` | `out` | 1 | High when `x >= H_VISIBLE` |
| `v_sync` | `out` | 1 | Active-low vertical sync (combinational from `y`, offset from `V_VISIBLE_S`) |
| `v_blank` | `out` | 1 | High when `y >= V_VISIBLE_S` |
| `active_video` | `out` | 1 | High inside the 640×480 visible region (`x < H_VISIBLE && y < V_VISIBLE_S`) |
| `vga_r` | `out` | 4 | 4-bit Red DAC output (`4'h0` during blanking) |
| `vga_g` | `out` | 4 | 4-bit Green DAC output (`4'h0` during blanking) |
| `vga_b` | `out` | 4 | 4-bit Blue DAC output (`4'h0` during blanking) |

---

## 4. Character & Color Data Formats

### Memory Layout

External text memory is addressed linearly in row-major order starting at address `0` (top-left character cell). The stride per text row is determined by `x_dbl` (80 cells when `x_dbl == 0`, 40 cells when `x_dbl == 1`).

### Monochrome Mode (`SYMBOL_BITS == 8`)

* **`rd_data[7:0]`:** 8-bit character index (`0..255`) into `font_rom`.
* **Color Output:** Active foreground pixels (`text_out == 1`) drive `vga_g = 4'b1111` (full green) with `vga_r = vga_b = 4'b0000`; background pixels output black (`0, 0, 0`).



### Color Mode (`SYMBOL_BITS != 8`, e.g., 16-bit)

| Bits | Field | Description |
| --- | --- | --- |
| `[SYMBOL_BITS-1 : SYMBOL_BITS-4]` | `FG_ATTR` | Foreground `IRGB` (`[3]` Intensity, `[2]` Red, `[1]` Green, `[0]` Blue) |
| `[SYMBOL_BITS-5 : SYMBOL_BITS-8]` | `BG_ATTR` | Background `IRGB` (`[3]` Intensity, `[2]` Red, `[1]` Green, `[0]` Blue) |
| `[7:0]` | `CHAR_CODE` | 8-bit character index (`0..255`) into `font_rom` |

For each pixel, `attr` selects `FG_ATTR` when `text_out == 1` or `BG_ATTR` when `text_out == 0`, and expands each color bit `c` with intensity bit `I = attr[3]` into a 4-bit DAC channel:

```verilog
vga_r = {attr[2] & attr[3], {3{attr[2]}}};
vga_g = {attr[1] & attr[3], {3{attr[1]}}};
vga_b = {attr[0] & attr[3], {3{attr[0]}}};

```

This maps each channel to `4'h0` (off), `4'h7` (normal intensity: `c=1, I=0`), or `4'hF` (high intensity: `c=1, I=1`).

---

## 5. Architecture & Theory of Operation

### VGA Timing Generator

* `phase` toggles on every rising edge of `clk`.


* Pixel coordinates `x` (`0..H_TOTAL-1`) and `y` (`0..V_TOTAL-1`) advance on every `clk` when `CLK_REG == 1'b1`, or only when `~phase` when `CLK_REG == 1'b0` (dividing a 50 MHz input clock down to a 25 MHz dot clock).


* `h_sync`, `h_blank`, `v_sync`, `v_blank`, and `active_video` are generated combinationally from `x` and `y`.



### Pipelined Symbol Fetcher & Row Tracking

To hide external memory latency and reuse the same text row across all 8 (or 16) scanlines of a character cell, the symbol generator maintains a `row_start` pointer alongside `rd_addr`:

1. **Active Text Scan (`y < V_VISIBLE && x < H_VISIBLE - X_FETCH_DELAY`):**
* **Address Advance:** At `x[2:0] == (8 - 2*X_FETCH_DELAY)` (for `x_dbl == 0`) or `x[3:0] == (16 - 2*X_FETCH_DELAY)` (for `x_dbl == 1`), `rd_addr` increments by `1` (gated by `phase` in 50 MHz mode so it increments once per pixel).
* **Symbol Latch:** At `x[2:0] == (8 - X_FETCH_DELAY)` (for `x_dbl == 0`) or `x[3:0] == (16 - X_FETCH_DELAY)` (for `x_dbl == 1`), `symbol <= rd_data` latches the upcoming character ahead of the cell boundary (gated by `~phase` in 50 MHz mode).


2. **Horizontal & Vertical Blanking:**
* **Blank Fill (`x < H_TOTAL - 2 - X_FETCH_DELAY`):** Sets `symbol <= 16'h0020` (ASCII space with attribute `0x00`).
* **Next-Line Address Setup (`x == H_TOTAL - 2 - X_FETCH_DELAY`):**
* If `y >= V_VISIBLE - 1`, resets both `rd_addr` and `row_start` to `0` for the next frame.
* Else if on the final scanline of a character row (`~y_dbl && y[2:0] == 7` or `y_dbl && y[3:0] == 15`), commits `row_start <= rd_addr` to advance to the next text row.
* Otherwise, reloads `rd_addr <= row_start` to re-scan the current text row.


* **First-Column Pre-Fetch (`x == H_TOTAL - X_FETCH_DELAY`):** Latches `symbol <= rd_data` when preparing an active text scanline (`y < V_VISIBLE - 1` or `y == V_TOTAL - 1`), or `16'h0020` during the lower blank band (`400..479`) and VBLANK.





### Font ROM & Pixel Generation

* **Glyph Address Lookahead:** Computes `vga_y_p1 = y + (x == 799 ? 1'b1 : 1'b0)` so the font ROM lookup transitions cleanly onto the next scanline at the end of a line.


* **Font Lookup:** Addresses `font_rom[0:2047]` using `{symbol[7:0], vga_y_p1[2:0]}` when `y_dbl == 0` or `{symbol[7:0], vga_y_p1[3:1]}` when `y_dbl == 1`, latching the 8-bit glyph row into `font_dout` with 1-cycle synchronous read latency.


* **Bit Serialization:** Selects the active pixel MSB-first via `font_dout[7 - x[2:0]]` (`x_dbl == 0`) or `font_dout[7 - x[3:1]]` (`x_dbl == 1`).


* **Attribute Delay Alignment:** Registers `symbol[SYMBOL_BITS-1:SYMBOL_BITS-8]` into `symbol_delay` for 1 `clk` cycle so foreground/background color attributes arrive in phase with `font_dout`.

