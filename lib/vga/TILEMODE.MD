# `tilemode` Hardware Graphics Engine

`tilemode` is a dual-clock, scanline-based 2D graphics engine written in Verilog. It renders two independently scrollable 8×8 tile layers and up to 64 hardware sprites (8×8 or 16×16) across two sprite layers onto a **256×224** logical framebuffer, then outputs a 2× pixel-doubled **512×448** image within a **640×480** VGA scanout (with black borders outside the active region).

---

## 1. Key Features & Specifications

* **Resolution & Scaling:** 256×224 logical surface, 2× pixel-doubled in X and Y to 512×448 inside a 640×480 VGA frame.
* **Clocking:** Dual-clock design with `vga_clk` running at 50 MHz (double-pumped to produce a 25 MHz VGA dot clock via `vga_phase`) and an independent `cpu_clk` for VRAM access.
* **Color Format:** Direct 8-bit **RGB332** (no color palette); configurable transparent pixel key defaulting to `8'hE3`.
* **Tile Layers (BG & FG):** Two 33×29 tilemaps supporting per-tile X/Y flipping, 0–7 pixel fine scrolling, and coarse tile offsets.
* **Sprites:** Up to 64 hardware OAM slots (`MAX_SPRITES`), supporting 8×8 and 16×16 sizes, X/Y flipping, and two depth layers (behind and in front of the FG tile layer).
* **Memory Footprint:**
* **20 KB VRAM** (`0x0000`–`0x4FFF`), split internally into a 16 KB block (`vram_lo`, 8 BSRAMs) and a 4 KB block (`vram_hi`, 2 BSRAMs) to optimize Gowin FPGA BSRAM inference (10 BSRAMs total instead of 16).
* **2 KB Scanout Buffer**, using 512 bytes as a dual 256-byte ping-pong line buffer.

---

## 2. Module Parameters

| Parameter | Default | Description |
| --- | --- | --- |
| `H_VISIBLE` | `640` | Horizontal visible pixels (VGA domain) |
| `H_FRONT` | `16` | Horizontal front porch (dot clocks) |
| `H_SYNC` | `96` | Horizontal sync pulse width (dot clocks) |
| `H_BACK` | `48` | Horizontal back porch (dot clocks) |
| `H_TOTAL` | `800` | Total horizontal dot clocks per scanline |
| `V_VISIBLE` | `480` | Vertical visible lines (VGA domain) |
| `V_FRONT` | `7` | Vertical front porch (scanlines) |
| `V_SYNC` | `2` | Vertical sync pulse width (scanlines) |
| `V_BACK` | `33` | Vertical back porch (scanlines) |
| `V_TOTAL` | `525` | Total vertical scanlines per frame |
| `TRANSPARENT_PIXEL` | `8'hE3` | 8-bit RGB332 color value treated as transparent |
| `MAX_SPRITES` | `64` | Number of hardware sprite slots evaluated per pass |
| `RGB_PASS_THRU` | `0` | `0`: Expand RGB332 to 4-bit DAC channels; `1`: Zero-extend raw bits for simulation/DUT capture |

---

## 3. Port Interface

### Clocks & Reset

| Port | Dir | Width | Clock Domain | Description |
| --- | --- | --- | --- | --- |
| `vga_clk` | `in` | 1 | `vga_clk` | 50 MHz double-pumped pixel and render engine clock |
| `cpu_clk` | `in` | 1 | `cpu_clk` | Independent CPU clock for VRAM read/write access |
| `rst_n` | `in` | 1 | `vga_clk` | Active-low synchronous reset (resets VGA timing, scanout, and render FSMs; does not clear VRAM) |

### CPU Interface

| Port | Dir | Width | Clock Domain | Description |
| --- | --- | --- | --- | --- |
| `cpu_wr_en` | `in` | 1 | `cpu_clk` | High to write `cpu_data_in` to `cpu_addr` |
| `cpu_addr` | `in` | 16 | `cpu_clk` | Byte address into VRAM (`0x0000`–`0x4FFF`) |
| `cpu_data_in` | `in` | 8 | `cpu_clk` | Write data byte |
| `cpu_data_out` | `out` | 8 | `cpu_clk` | Registered 1-cycle synchronous read output (write-through: reflects `cpu_data_in` on write cycles) |

> **Recommended 8-Bit MMIO Wrapper:** For 8-bit host CPUs, the module notes recommend exposing three registers: `0x00` for `cpu_addr[7:0]`, `0x01` for `cpu_addr[15:8]`, and `0x02` for data read/write with automatic 16-bit address post-increment.
> 
> 

### VGA Output Interface

| Port | Dir | Width | Clock Domain | Description |
| --- | --- | --- | --- | --- |
| `h_sync` | `out` | 1 | `vga_clk` | Active-low horizontal sync (combinational from `vga_x`) |
| `h_blank` | `out` | 1 | `vga_clk` | High when `vga_x >= H_VISIBLE` |
| `v_sync` | `out` | 1 | `vga_clk` | Active-low vertical sync (combinational from `vga_y`) |
| `v_blank` | `out` | 1 | `vga_clk` | High when `vga_y >= V_VISIBLE` |
| `active_video` | `out` | 1 | `vga_clk` | High inside the 640×480 visible area |
| `vga_r` | `out` | 4 | `vga_clk` | 4-bit Red DAC output (`4'h0` outside 512×448 region) |
| `vga_g` | `out` | 4 | `vga_clk` | 4-bit Green DAC output (`4'h0` outside 512×448 region) |
| `vga_b` | `out` | 4 | `vga_clk` | 4-bit Blue DAC output (`4'h0` outside 512×448 region) |

---

## 4. VRAM Memory Map (`0x0000`–`0x4FFF`)

All tile graphics, tilemaps, sprite OAM entries, sprite graphics, and control registers reside in a unified 20 KB VRAM address space.

| Address Range | Size | Region | Layout / Description |
| --- | --- | --- | --- |
| `0x0000`–`0x0FFF` | 4,096 B | **FG Tile Art** | 64 tiles × 64 bytes (8×8 pixels, row-major) |
| `0x1000`–`0x1FFF` | 4,096 B | **BG Tile Art** | 64 tiles × 64 bytes (8×8 pixels, row-major) |
| `0x2000`–`0x23BC` | 957 B | **BG Tile Map** | 33 columns × 29 rows, 1 byte per tile, row-major |
| `0x23BD`–`0x23FF` | 67 B | *Free* | Unused |
| `0x2400`–`0x27BC` | 957 B | **FG Tile Map** | 33 columns × 29 rows, 1 byte per tile, row-major |
| `0x27BD`–`0x27FF` | 67 B | *Free* | Unused |
| `0x2800`–`0x28FF` | 256 B | **Sprite OAM** | 64 sprites × 4 bytes each |
| `0x2900`–`0x2908` | 9 B | **Control Registers** | Layer enables, fine scroll, coarse offsets, default colors |
| `0x2909`–`0x2FFF` | 1,783 B | *Free* | Unused |
| `0x3000`–`0x4FFF` | 8,192 B | **Sprite Art** | Up to 128 × 8×8 sprites (64 B each) or 32 × 16×16 sprites (256 B each) |

### Control & Scroll Registers (`0x2900`–`0x2908`)

| Address | Name | Bitfield Layout | Description |
| --- | --- | --- | --- |
| `0x2900` | `LAYER_CONTROL` | `[0]` BG, `[1]` Spr1, `[2]` FG, `[3]` Spr2, `[7:4]` unused | Per-layer enable bits (`1` = enabled) |
| `0x2901` | `BG_FINE_SCROLL` | `[2:0]` X (0–7), `[5:3]` Y (0–7), `[7:6]` unused | BG sub-tile fine pixel scroll |
| `0x2902` | `BG_DEF_COLOR` | `[7:0]` RGB332 | Drawn for transparent BG pixels or full line fill when BG is disabled |
| `0x2903` | `BG_TILE_OFF_X` | `[4:0]` X offset (valid 0–32) | BG coarse horizontal tile offset (RTL latches `[5:0]`) |
| `0x2904` | `BG_TILE_OFF_Y` | `[4:0]` Y offset (valid 0–28) | BG coarse vertical tile offset |
| `0x2905` | `FG_FINE_SCROLL` | `[2:0]` X (0–7), `[5:3]` Y (0–7), `[7:6]` unused | FG sub-tile fine pixel scroll |
| `0x2906` | `FG_DEF_COLOR` | `[7:0]` RGB332 | Fetched by FSM during init, but unused on write (FG transparent pixels are skipped) |
| `0x2907` | `FG_TILE_OFF_X` | `[4:0]` X offset (valid 0–32) | FG coarse horizontal tile offset (RTL latches `[5:0]`) |
| `0x2908` | `FG_TILE_OFF_Y` | `[4:0]` Y offset (valid 0–28) | FG coarse vertical tile offset |

---

## 5. Data Formats

### Pixel Format (RGB332)

Each byte in tile art, sprite art, and default color registers encodes a single pixel as `{R[2:0], G[2:0], B[1:0]}`. During scanout, `vga_r`, `vga_g`, and `vga_b` are generated as follows:

* **`RGB_PASS_THRU == 0` (DAC Expansion):**
* `vga_r = {scan_byte[7:5], &scan_byte[7:5]}`
* `vga_g = {scan_byte[4:2], &scan_byte[4:2]}`
* `vga_b = {scan_byte[1:0], &scan_byte[1:0], |scan_byte[1:0]}`


* **`RGB_PASS_THRU == 1` (Simulation / Pass-Through):**
* `vga_r = {1'b0, scan_byte[7:5]}`
* `vga_g = {1'b0, scan_byte[4:2]}`
* `vga_b = {2'b00, scan_byte[1:0]}`





### Tile Map Entry (1 Byte)

| Bits | Field | Description |
| --- | --- | --- |
| `[7]` | `Y_FLIP` | Vertical flip (`1` = mirror vertically) |
| `[6]` | `X_FLIP` | Horizontal flip (`1` = mirror horizontally) |
| `[5:0]` | `INDEX` | Tile art index (`0..63`), addressed at `BASE + (INDEX << 6)` |

### Sprite OAM Entry (4 Bytes per Sprite)

Sprite `N` (`0..63`) resides at `0x2800 + (N << 2)`. Higher sprite indices are drawn later and overwrite lower indices within the same layer.

| Byte | Bits | Field | Description |
| --- | --- | --- | --- |
| **0** | `[7]` | `ENABLE` | `1` = sprite active; `0` = skipped early in FSM |
| **0** | `[6:0]` | `INDEX` | Sprite art index (`0..127`); base address is `0x3000 + (INDEX << 6)` |
| **1** | `[7:0]` | `X_POS` | Screen X coordinate (`0..255`); right-edge clamped at pixel 255 |
| **2** | `[7:0]` | `Y_POS` | Screen Y coordinate (`0..223`); bottom-edge clipped at line 223 |
| **3** | `[0]` | `SIZE` | `0` = 8×8 (64 bytes, 8 B/row); `1` = 16×16 (256 bytes, 16 B/row) |
| **3** | `[1]` | `X_FLIP` | Horizontal flip (`1` = mirror horizontally) |
| **3** | `[2]` | `Y_FLIP` | Vertical flip (`1` = mirror vertically) |
| **3** | `[4:3]` | `RESERVED` | Decoded as `bit_spr_x8` / `bit_spr_y8` for future left/top clipping (currently unused) |
| **3** | `[5]` | `LAYER` | `0` = Sprite Layer 1 (behind FG); `1` = Sprite Layer 2 (in front of FG) |
| **3** | `[7:6]` | `UNUSED` | Ignored |

---

## 6. Architecture & Theory of Operation

### VGA Timing & Ping-Pong Scanout

1. **Double-Pumped Clocking:** `vga_phase` toggles every `vga_clk` (50 MHz). `vga_x` and `vga_y` advance only when `vga_phase == 1`, yielding a 25 MHz VGA pixel clock while giving the renderer two `vga_clk` cycles per VGA pixel.


2. **2× Pixel Doubling:** Within `vga_x < 512 && vga_y < 448`, `scan_scan_addr` increments only on even columns (`~vga_x[0] & vga_phase`), repeating each logical pixel across two horizontal VGA pixels and accounting for the 1-cycle registered BRAM read latency. Each logical scanline is displayed twice vertically.


3. **Line Buffer Swapping:** The 2 KB `scanout` BRAM uses addresses `0x000..0x0FF` (Buffer 0) and `0x100..0x1FF` (Buffer 1). While scanout reads from `scan_line_no`, the renderer writes the next logical line to `~scan_line_no`. At `vga_x == H_TOTAL - 2` on odd active lines (`vga_y[0] && vga_y < 446`) and near the end of VBLANK (`vga_y == V_TOTAL - 2`), scanout flips `scan_line_no` and pulses `scan_line_strobe` for 1 `vga_clk` cycle.


4. **VBLANK Hold (`hold_line0`):** After logical line 223 is rendered, `hold_line0` stalls the BG FSM at cycle 0 of `FSM_INIT` until `vga_y == V_TOTAL - 4` (2 logical lines before active video), ensuring line 0 is rendered just in time for the next frame.



### Painter's-Order Render Pipeline

Two reusable FSMs (`rnd_bg_fsm` and `rnd_spr_fsm`) share the single VRAM render read port (`rnd_addr`) via one-hot multiplexing (`rnd_active_fsm`) and execute four sequential passes per logical scanline:

1. **Pass 1 — BG Tiles (`rnd_bg_fsm`, `rnd_in_fg = 0`):** Increments `rnd_target_y` (wrapping `223 -> 0`), latches layer control and BG scroll/offset registers, and renders the 33×29 scrolled BG map. Transparent pixels (`TRANSPARENT_PIXEL`) are replaced with `BG_DEF_COLOR`. If BG is disabled, `FSM_CLEAR` fills all 256 pixels with `BG_DEF_COLOR`.


2. **Pass 2 — Sprite Layer 1 (`rnd_spr_fsm`, `rnd_in_layer2 = 0`):** Iterates through OAM slots `0..MAX_SPRITES-1`, rendering enabled Layer 0 sprites whose vertical span intersects `rnd_target_y` while masking `TRANSPARENT_PIXEL`.


3. **Pass 3 — FG Tiles (`rnd_bg_fsm`, `rnd_in_fg = 1`):** Latches FG scroll/offset registers and draws the 33×29 FG tilemap over the scanline, skipping `TRANSPARENT_PIXEL` writes. Jumps directly to `FSM_RETIRE` if FG is disabled.


4. **Pass 4 — Sprite Layer 2 (`rnd_spr_fsm`, `rnd_in_layer2 = 1`):** Renders enabled Layer 1 sprites over the FG layer, then waits in `FSM_RETIRE` until `scan_line_strobe` triggers the next scanline.



### Tile Scrolling & Wrapping Math

* **Fine Y Scroll:** `rnd_scrolled_y = (rnd_target_y + fine_scroll_y) mod 232` (wrapping across 29 tiles × 8 rows).


* **Coarse Tile Addressing:**
* `map_y = ((rnd_scrolled_y >> 3) + tile_off_y) mod 29`
* `map_x = (tile_x + tile_off_x) mod 33`
* Map byte address = `MAP_BASE + (map_y * 33) + map_x`.




* **Fine X Scroll:** For the leftmost tile (`tile_x == 0`), rendering begins at pixel column `fine_scroll_x` (or `7 - fine_scroll_x` if X-flipped), drawing `8 - fine_scroll_x` pixels. Subsequent tiles draw 8 pixels each until the 256th pixel (`rnd_scan_addr == 8'hFE`) terminates the pass.



---

## 7. Performance & Cycle Budget

Because each logical scanline spans two 800-dot-clock VGA lines at 2 `vga_clk` cycles per dot clock, the renderer has **3,200 `vga_clk` cycles per logical scanline**.

| Render Stage / Condition | Approximate Cost (`vga_clk` cycles) |
| --- | --- |
| **Tile Pass (Enabled, BG or FG)** | ~391 cycles (7-cycle `FSM_INIT` + ~12 cycles/tile × 32 tiles) |
| **BG Pass (Disabled / Clear)** | 263 cycles (7-cycle `FSM_INIT` + 256-cycle `FSM_CLEAR`) |
| **FG Pass (Disabled)** | 8 cycles (7-cycle `FSM_INIT` + 1-cycle `FSM_RETIRE`) |
| **Sprite Pass (Layer Disabled)** | 1 cycle (immediate jump to `FSM_RETIRE`) |
| **Sprite Slot (Disabled, `oam0[7] == 0`)** | ~4 cycles/slot (early bail on cycle 2) |
| **Sprite Slot (Wrong Layer or Y Miss)** | ~8 cycles/slot |
| **Sprite Slot (Active Drawn 8×8)** | ~17 cycles |
| **Sprite Slot (Active Drawn 16×16)** | ~25 cycles |

Under typical workloads, total render time remains well below half of the 3,200-cycle line budget.

---

## 8. Implementation Notes & Known Limitations

* **16×16 Sprite Art Overrun:** Sprite art addresses are calculated as `0x3000 + {oam0[6:0], 6'd0}` without wrap-masking. Because 16×16 sprites occupy 256 bytes (four 64-byte slots), using indices `125..127` for 16×16 sprites will overrun `0x4FFF`.


* **No Left/Top Partial Sprite Clipping:** `oam3[4:3]` (`bit_spr_x8`, `bit_spr_y8`) are decoded but not yet wired into the draw logic. Sprites clamp cleanly at the right edge (`X = 255`) and clip at the bottom (`Y = 223`), but cannot partially enter from the left or top edges.


* **Coarse Offset Range Enforcement:** Modulo wrapping for coarse offsets uses a single subtraction (`> 32 ? -33`, `> 28 ? -29`). Software must keep `TILE_OFF_X` in `0..32` and `TILE_OFF_Y` in `0..28` to avoid out-of-bounds tilemap reads.


* **VRAM Address Aliasing:** `cpu_addr[15]` is ignored, and `vram_hi` only decodes `cpu_addr[11:0]` when `cpu_addr[14] == 1`. Accesses above `0x4FFF` alias into existing VRAM.


* **Mid-Frame Updates & Tearing:** Control registers (`0x2900`–`0x2908`) and OAM are read live on every scanline. To prevent visual tearing (unless intentionally performing raster/split-screen effects), update VRAM registers and OAM during `v_blank`.
