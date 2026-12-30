/* Tilemode Engine v2

Changes over v1:
    - Two scan buffers with nets renamed
    - New FG tile attribute array (all 00's would do V1 behaviour)
    - New bits in OAM3 controls compositing
    - FG and SPR layers support new compositing rules controlled by 2 bits
        - 2'b00: copy source to dest
        - 2'b01: 50/50 blend of source/dest
        - 2'b10: Saturated 3.3.2 addition of source (art) to dest (buffer)
        - 2'b11: Saturated 3.3.2 subtraction of source (art) from dest (buffer)

Overview: 8x8 tile + 8x8/16x16 sprite render on a 256x224 surface with 2x pixel doubling
to fill a 512x448 region of a 640x480 VGA scanout.

Specs:
    - vga_clk double-pumped @ 50 MHz (25 MHz dot clock via vga_phase), cpu_clk @ "other"
    - 33x29 tile scrollable + offsetable background (1 byte per tile)
        - tile byte: [5:0] = index (0..63), [6] = X flip, [7] = Y flip
    - 33x29 tile scrollable + offsetable foreground (1 byte per tile)
        - tile byte: [5:0] = index (0..63), [6] = X flip, [7] = Y flip
        - [NEW IN V2] attribute byte: [1:0] = effect { copy=00, 50/50 blend, sat_add, sat_sub=11 }
                                      [7:2] = unused
    - upto 64 HW sprite slots (MAX_SPRITES) supporting both 8x8 and 16x16 sprites across 2 layers
        - sprite OAM bytes (4 bytes per sprite):
            byte 0: [7] = enable, [6:0] = art index (0..127)
            byte 1: [7:0] = X position (-256..255)
            byte 2: [7:0] = Y position (-256..255)
            byte 3: [0]   = size: 0 = 8x8, 1 = 16x16
                    [1]   = X flip
                    [2]   = Y flip
                    [3]   = "X8", 9'th bit of X position (signed)
                    [4]   = "Y8", 9'th bit of Y position (signed)
                    [5]   = layer select: 0 = sprite layer 1 (behind FG), 1 = sprite layer 2 (in front of FG)
                    [7:6] = [NEW in V2] { copy=00, 50/50 blend, sat_add, sat_sub=11 }
    - 20 KB of VRAM (0x0000..0x4FFF):
        - 0x0000..0x0FFF - FG tile art (64 x 8x8 images, 64 bytes each, row-major)
        - 0x1000..0x1FFF - BG tile art (64 x 8x8 images, 64 bytes each, row-major)
        - 0x2000..0x23BC - BG tile map (33 x 29 = 957 bytes, row-major)
        - 0x23BD..0x23FF - [FREE]
        - 0x2400..0x27BC - FG tile map (33 x 29 = 957 bytes, row-major)
        - 0x27BD..0x27FF - [FREE]
        - 0x2800..0x28FF - Sprite OAM data (64 sprites x 4 bytes each)
        - 0x2900         - Layer control byte:
                             [0]   = enable BG tiles
                             [1]   = enable sprites layer 1
                             [2]   = enable FG tiles
                             [3]   = enable sprites layer 2
                             [4]   = (1) sat_add then sat_sub (0 is reverse)
                             [7:5] = unused
        - 0x2901         - BG fine scroll: [2:0] = X scroll (0..7), [5:3] = Y scroll (0..7), [7:6] = unused
        - 0x2902         - BG default color (drawn for transparent BG pixels or when BG is disabled)
        - 0x2903         - BG coarse tile offset X: [5:0] (0..32)
        - 0x2904         - BG coarse tile offset Y: [4:0] (0..28)
        - 0x2905         - FG fine scroll: [2:0] = X scroll (0..7), [5:3] = Y scroll (0..7), [7:6] = unused
        - 0x2906         - FG default color (fetched by FSM, unused on write since FG transparent pixels are skipped)
        - 0x2907         - FG coarse tile offset X: [5:0] (0..32)
        - 0x2908         - FG coarse tile offset Y: [4:0] (0..28)
        - 0x2909         - Full Frame Saturated add 332 vector (8'h00 == NOP)
        - 0x290A         - Full Frame Saturated sub 332 vector (8'h00 == NOP)
        - 0x290B..0x29FF - [FREE]
        - 0x2A00..0x2DBC - [NEW IN V2!] FG tile attribute bytes
        - 0x2DBD..0x2FFF - [FREE]
        - 0x3000..0x4FFF - Sprite art (8 KB: up to 128 x 8x8 sprites, or 32 x 16x16 sprites)
            - Art is addressed at 0x3000 + {oam0[6:0], 6'd0} (any 64-byte alignment)
            - 8x8 sprites occupy 64 contiguous bytes (8 rows x 8 bytes, row-major)
            - 16x16 sprites occupy 256 contiguous bytes (16 rows x 16 bytes, row-major)
            - Note: 16x16 indices 125..127 are not currently wrap-masked and will overrun 0x4FFF
    - 2 KB scanout buffer (only 512 bytes currently used):
        - 0x0000..0x00FF - Line buffer 0
        - 0x0100..0x01FF - Line buffer 1
        - 0x0200..0x07FF - [FREE]
    - Pixel format: RGB332 (no palette), TRANSPARENT_PIXEL parameter defaults to 8'hE3
        - [7:5] = red, [4:2] = green, [1:0] = blue
        - RGB_PASS_THRU == 0 expands RGB332 to 4-bit DAC channels; == 1 zero-extends raw bits for sim capture
    - CPU access provided by indirect ports (clocked on cpu_clk; render/scanout clocked on vga_clk):
        - [0]    cpu_wr_en
        - [15:0] cpu_addr
        - [7:0]  cpu_data_out (registered read from VRAM)
        - [7:0]  cpu_data_in  (write to VRAM)
        - Recommended 8-bit MMIO wrapper:
            - 0x00: cpu_addr[7:0]
            - 0x01: cpu_addr[15:8]
            - 0x02: data (auto-increments latched 16-bit address on read/write)

Theory of operation:
    - Scanout reads from the active line buffer, ping-ponging between buffers 0 and 1
        - 2x pixel doubling in X and Y: 512x448 active area (256x224 logical), black border outside
        - At the end of each odd VGA scanline (vga_x >= 512), scanout flips scan_line_no and pulses
          scan_line_strobe for 1 vga_clk cycle
        - Renderer has 3,200 vga_clk cycles (1,600 dot clocks across 2 VGA lines) to build the next line
    - On reset, rnd_target_y starts at 0 and increments to 1 on the first BG pass, wrapping 223 -> 0
    - Painter's-order pipeline (2 reusable FSMs alternating across 4 passes per scanline):
        1. BG tiles      (rnd_bg_fsm,  rnd_in_fg == 0)     : draws 33x29 scrolled map, or fills BG default color if disabled
        2. Sprite layer1 (rnd_spr_fsm, rnd_in_layer2 == 0) : draws layer-0 sprites (0..63, higher index overwrites lower)
        3. FG tiles      (rnd_bg_fsm,  rnd_in_fg == 1)     : draws 33x29 scrolled map, skips 0xE3 transparent pixels (no-op if disabled)
        4. Sprite layer2 (rnd_spr_fsm, rnd_in_layer2 == 1) : draws layer-1 sprites, then waits in FSM_RETIRE for scan_line_strobe
    - Saturated add/sub to the entire frame is supported by the sat_add/sat_sub vectors
    at 0x2909/0x290A.  These do a saturated add/sub to the entire frame in 3.3.2 vector
    space.  This is useful for fading and tinting the entire display.  Bit [4] of
    the layer control tell the engine whether it should do sat_add first followed
    by sat_sub (1), or the reverse (0).

Implementation notes:
    - Both VRAM and scanout buffer use registered BRAM reads (1 vga_clk cycle latency)
    - Single render VRAM port (rnd_addr) is muxed between rnd_bg_addr and rnd_spr_addr via one-hot rnd_active_fsm
    - Cycle budget (out of 3,200 vga_clk cycles/line):
        - Tile pass (BG or FG): 7-cycle init + ~12 cycles/tile across 32 tiles (~391 cycles; 263 cycles for BG clear)
        - Sprite pass (layer 1 or 2):
            - Layer disabled: 1 cycle (immediate jump to FSM_RETIRE)
            - Disabled OAM slot (oam0[7] == 0): early-bail on cycle 2 (~4 cycles/slot)
            - Enabled slot, wrong layer or Y miss: ~8 cycles/slot
            - Active drawn sprite: ~17 cycles (8x8) or ~25 cycles (16x16)
        - Typical total sits well under half the 3,200-cycle line budget
*/

`timescale 1ns/1ps
`default_nettype none

// placeholder, I'm working on the notes above....
module tilemode #(
    // Horizontal constants
    parameter H_VISIBLE    = 640,
    parameter H_FRONT      = 16,
    parameter H_SYNC       = 96,
    parameter H_BACK       = 48,
    parameter H_TOTAL      = 800,

    // Vertical constants
    parameter V_VISIBLE    = 480,
    parameter V_FRONT      = 7,
    parameter V_SYNC       = 2,
    parameter V_BACK       = 33,
    parameter V_TOTAL      = 525,

    // Transparent pixel color
    parameter TRANSPARENT_PIXEL = 8'hE3,
    parameter MAX_SPRITES       = 64,

    // DUT Testing mode
    parameter RGB_PASS_THRU=0
)
(
	input wire		   vga_clk,							// Pixel clock
    input wire         cpu_clk,
	input wire		   rst_n,							// active low reset

// CPU interface
    input wire         cpu_wr_en,
    input wire [15:0]  cpu_addr,
    input wire [7:0]   cpu_data_in,
    output reg [7:0]   cpu_data_out,

// VGA
    output reg         h_sync,
    output reg         h_blank,
    output reg         v_sync,
    output reg         v_blank,
    output reg         active_video,
    output reg [3:0]   vga_r,
    output reg [3:0]   vga_g,
    output reg [3:0]   vga_b
);

// VGA signalling
    reg  [9:0] vga_x;								// Pixel X coordinate
    reg  [9:0] vga_y;								// Pixel Y coordinate
    reg        vga_phase;
	
// VGA timing generator    
    always @(*) begin
        // Active video flag (high when inside the 640x480 area)
        active_video = (vga_x < H_VISIBLE) && (vga_y < V_VISIBLE);

        // Horizontal Sync (Active Low for 640x480)
        h_sync       = ~((vga_x >= (H_VISIBLE + H_FRONT)) && (vga_x < (H_VISIBLE + H_FRONT + H_SYNC)));
        h_blank      = (vga_x >= H_VISIBLE) ? 1'b1 : 1'b0;

        // Vertical Sync (Active Low for 640x480)
        v_sync       = ~((vga_y >= (V_VISIBLE + V_FRONT)) && (vga_y < (V_VISIBLE + V_FRONT + V_SYNC)));
        v_blank      = (vga_y >= V_VISIBLE) ? 1'b1 : 1'b0;
    end

    always @(posedge vga_clk) begin
        vga_phase <= ~vga_phase;

        if (vga_phase) begin
            // X and Y Counter Logic
            vga_x <= vga_x + 1'b1;
            if (vga_x == (H_TOTAL - 1)) begin
                vga_x <= 0;
                vga_y <= vga_y + 1'b1;
                if (vga_y == (V_TOTAL - 1)) begin
                    vga_y <= 0;
                end
            end
        end

        if (~rst_n) begin
            vga_x      <= 0;
            vga_y      <= 0;
            vga_phase  <= 1'b0;
        end
    end

// VRAM 20KB split into 16KB + 4KB so Gowin infers 10 BSRAMs instead of 16
    reg [7:0]  vram_lo[0:16383];   // 0x0000..0x3FFF (8 BSRAMs)
    reg [7:0]  vram_hi[0:4095];    // 0x4000..0x4FFF (2 BSRAMs)
    reg [15:0] rnd_addr;
    reg [7:0]  rnd_data_out;

    reg [7:0]  cpu_lo_q, cpu_hi_q;
    reg        cpu_hi_sel_r;
    reg [7:0]  rnd_lo_q, rnd_hi_q;
    reg        rnd_hi_sel_r;

    wire cpu_we_lo = cpu_wr_en & ~cpu_addr[14];
    wire cpu_we_hi = cpu_wr_en &  cpu_addr[14];

    // CPU interface - vram_lo (Write-Through: WRITE_MODE0 = 2'b01)
    always @(posedge cpu_clk) begin
        if (cpu_we_lo) begin
            vram_lo[cpu_addr[13:0]] <= cpu_data_in;
            cpu_lo_q                <= cpu_data_in;
        end else begin
            cpu_lo_q                <= vram_lo[cpu_addr[13:0]];
        end
    end

    // CPU interface - vram_hi (Write-Through: WRITE_MODE0 = 2'b01)
    always @(posedge cpu_clk) begin
        if (cpu_we_hi) begin
            vram_hi[cpu_addr[11:0]] <= cpu_data_in;
            cpu_hi_q                <= cpu_data_in;
        end else begin
            cpu_hi_q                <= vram_hi[cpu_addr[11:0]];
        end
    end

    always @(posedge cpu_clk) begin
        cpu_hi_sel_r <= cpu_addr[14];
    end

    always @(*) begin
        cpu_data_out = cpu_hi_sel_r ? cpu_hi_q : cpu_lo_q;
    end
    // RND interface (1-cycle synchronous read)
    always @(posedge vga_clk) rnd_lo_q     <= vram_lo[rnd_addr[13:0]];
    always @(posedge vga_clk) rnd_hi_q     <= vram_hi[rnd_addr[11:0]];
    always @(posedge vga_clk) rnd_hi_sel_r <= rnd_addr[14];

    always @(*) begin
        rnd_data_out = rnd_hi_sel_r ? rnd_hi_q : rnd_lo_q;
    end

    /* scanout/render buffers
     * We use two TDP BRAMs one for scanout to read from
     * and one for render to read AND write from to do effects/etc.
     */
    reg [7:0]  buf0[0:2047];              // buffer 0
    reg [10:0] buf0_wr_addr;
    reg [7:0]  buf0_wr_data;
    reg        buf0_wr_en;
    reg [10:0] buf0_rd_addr;
    reg [7:0]  buf0_rd_data;

    reg [7:0]  buf1[0:2047];              // buffer 1
    reg [10:0] buf1_wr_addr;
    reg [7:0]  buf1_wr_data;
    reg        buf1_wr_en;
    reg [10:0] buf1_rd_addr;
    reg [7:0]  buf1_rd_data;

    reg [7:0]  rnd_buf_wr_addr;           // render port write address
    reg [7:0]  rnd_buf_wr_data;           // render port write data
    reg        rnd_buf_wr_en;             // render port write enable
    reg [7:0]  rnd_buf_rd_addr;           // render port read address
    reg [7:0]  rnd_buf_rd_data;           // render port read data

    reg [7:0]  scan_buf_rd_addr;          // scanout port read address
    reg [7:0]  scan_buf_rd_data;          // scanout port read data
    reg        scan_line_no;              // which line is being rendered
    reg        scan_line_strobe;          // goes high for 1 cycle when line buffer swaps

    // buf0 memory
    always @(posedge vga_clk) begin
        if (buf0_wr_en) begin
            buf0[buf0_wr_addr] <= buf0_wr_data;
        end
        buf0_rd_data <= buf0[buf0_rd_addr];
    end

    // buf1 memory
    always @(posedge vga_clk) begin
        if (buf1_wr_en) begin
            buf1[buf1_wr_addr] <= buf1_wr_data;
        end
        buf1_rd_data <= buf1[buf1_rd_addr];
    end

    always @(*) begin
        if (~scan_line_no) begin
            // scan from buf0
            buf0_rd_addr     = {3'b000, scan_buf_rd_addr};
            scan_buf_rd_data = buf0_rd_data;
            buf0_wr_en       = 1'b0;
            buf0_wr_addr     = 0;
            buf0_wr_data     = 0;
            // render to buf1
            buf1_rd_addr     = {3'b000, rnd_buf_rd_addr};
            rnd_buf_rd_data  = buf1_rd_data;
            buf1_wr_addr     = {3'b000, rnd_buf_wr_addr};
            buf1_wr_data     = rnd_buf_wr_data;
            buf1_wr_en       = rnd_buf_wr_en;
        end else begin
            // scan from buf1
            buf1_rd_addr     = {3'b000, scan_buf_rd_addr};
            scan_buf_rd_data = buf1_rd_data;
            buf1_wr_en       = 1'b0;
            buf1_wr_addr     = 0;
            buf1_wr_data     = 0;
            // render to buf0
            buf0_rd_addr     = {3'b000, rnd_buf_rd_addr};
            rnd_buf_rd_data  = buf0_rd_data;
            buf0_wr_addr     = {3'b000, rnd_buf_wr_addr};
            buf0_wr_data     = rnd_buf_wr_data;
            buf0_wr_en       = rnd_buf_wr_en;
        end
    end

// SCANOUT driver (generates the 512x448 image from the scanout BRAM)
    reg [7:0] scan_byte;
    reg scan_sig;
    always @(posedge vga_clk) begin
        scan_line_strobe <= 1'b0;
        if (vga_x < 512 && vga_y < 448) begin
            scan_sig <= 1'b0;
            // draw the next pixel
            scan_byte <= scan_buf_rd_data;
            if (~vga_x[0] & vga_phase) begin
                // change address on even columns so the data is ready for the next
                // even column with BRAM registered latency
                scan_buf_rd_addr <= scan_buf_rd_addr + 1'b1;
            end
        end else begin
            // handle resetting
            scan_byte <= 8'h00;         // output black
            // we don't need to reset scan_buf_rd_addr since it's 8 bits
            // and we read out 256 bytes so it should be zero here already

            if (~scan_sig && vga_x == (H_TOTAL-2)) begin
                if ((vga_y[0] && (vga_y < 446)) || (vga_y == (V_TOTAL-2))) begin
                    // if we're in HBLANK so trigger towards the end of HBLANK
                    // otherwise trigger towards the end of VBLANK
                    scan_sig         <= 1'b1;
                    scan_line_no     <= ~scan_line_no;
                    scan_line_strobe <= 1'b1;
                end
            end
            if (vga_x == H_TOTAL-1) begin
                scan_byte <= scan_buf_rd_data;
            end
        end

        if (~rst_n) begin
            scan_buf_rd_addr   <= 0;
            scan_line_no     <= 1'b0;
            scan_line_strobe <= 1'b0;
            scan_byte        <= 8'h00;
            scan_sig         <= 1'b0;
        end
    end

// RENDER engine
    reg [1:0] rnd_active_fsm;               // one-hot encoding the FSM's 
    reg [7:0] rnd_target_y;                 // which Y line are we drawing at start
    reg [7:0] rnd_scrolled_y;
    reg       rnd_in_fg;                    // are we rendering the FG layer?
    reg       rnd_in_layer2;                // are we rendering the 2nd sprite layer?

    localparam 
        ACTIVE_FSM_TILE = 0,
        ACTIVE_FSM_SPR  = 1;

    // register addresses in VRAM
    localparam
        VRAM_ADDR_LAYER_CONTROL   = 16'h2900,

        VRAM_ADDR_BG_FINE_SCROLL  = 16'h2901,
        VRAM_ADDR_BG_DEF_COLOR    = 16'h2902,
        VRAM_ADDR_BG_TILE_OFF_X   = 16'h2903,
        VRAM_ADDR_BG_TILE_OFF_Y   = 16'h2904,
        VRAM_ADDR_BG_SAT_ADD      = 16'h2909,
        VRAM_ADDR_BG_SAT_SUB      = 16'h290A,
        VRAM_ADDR_BG_TILE_DATA    = 16'h2000,       // base of BG tile map 33x29 bytes long
        VRAM_ADDR_BG_TILE_ART     = 16'h1000,

        VRAM_ADDR_FG_FINE_SCROLL  = 16'h2905,
        VRAM_ADDR_FG_DEF_COLOR    = 16'h2906,
        VRAM_ADDR_FG_TILE_OFF_X   = 16'h2907,
        VRAM_ADDR_FG_TILE_OFF_Y   = 16'h2908,
        VRAM_ADDR_FG_TILE_DATA    = 16'h2400,       // base of FG tile map 33x29 bytes long
        VRAM_ADDR_FG_TILE_ATTR    = 16'h2A00,       // base of FG attribute map 33x29 bytes long
        VRAM_ADDR_FG_TILE_ART     = 16'h0000,

        VRAM_ADDR_SPR_OAM         = 16'h2800,
        VRAM_ADDR_SPR_ART         = 16'h3000;

    // BG FSM regs
    reg [15:0] rnd_bg_addr;                 // VRAM address register for the BG FSM
    reg [7:0]  rnd_bg_layer_control;        // LAYER control bits
    reg [7:0]  rnd_bg_fine_scroll;          // fine scroll register x/y
    reg [7:0]  rnd_bg_def_color;            // default color when BG tiles are transparent
    reg [7:0]  rnd_bg_tile_off_x;           // BG tile coarse X offset
    reg [7:0]  rnd_bg_tile_off_y;           // BG tile coarse Y offset
    reg [2:0]  rnd_bg_fsm_state;            // BG render FSM stte
    reg [5:0]  rnd_bg_tile_x;               // BG render current x tile 0..31 (coarse offset is added combinatorially)
    reg [5:0]  rnd_bg_tile_y;               // BG render current y 0..28
    reg [7:0]  rnd_bg_tile_data;            // BG render current tile data byte
    reg [7:0]  rnd_bg_tile_attr;            // BG render current tile attribute byte
    reg [3:0]  rnd_bg_cnt;                  // BG render fsm counter
    reg [7:0]  rnd_bg_sat_add;
    reg [7:0]  rnd_bg_sat_sub;

    // BG bitfields
    reg        bit_bg_layer_bg_enable;
    reg        bit_bg_layer_spr1_enable;
    reg        bit_bg_layer_fg_enable;
    reg        bit_bg_layer_spr2_enable;
    reg        bit_bg_sat_order;
    reg [2:0]  bit_bg_fine_scroll_x;
    reg [2:0]  bit_bg_fine_scroll_y;
    reg [5:0]  bit_bg_tile_off_x;
    reg [4:0]  bit_bg_tile_off_y;

    // drive bitfields
    always @(*) begin
        bit_bg_layer_bg_enable   = rnd_bg_layer_control[0];
        bit_bg_layer_spr1_enable = rnd_bg_layer_control[1];
        bit_bg_layer_fg_enable   = rnd_bg_layer_control[2];
        bit_bg_layer_spr2_enable = rnd_bg_layer_control[3];
        bit_bg_sat_order         = rnd_bg_layer_control[4];

        bit_bg_fine_scroll_x     = rnd_bg_fine_scroll[2:0];
        bit_bg_fine_scroll_y     = rnd_bg_fine_scroll[5:3];
        bit_bg_tile_off_x        = rnd_bg_tile_off_x[5:0];
        bit_bg_tile_off_y        = rnd_bg_tile_off_y[4:0];
    end

    // SPR FSM regs
    reg [15:0] rnd_spr_addr;                // VRAM address register for the SPR FSM
    reg [3:0]  rnd_spr_fsm_state;
    reg [5:0]  rnd_spr_cur_sprite;
    reg [4:0]  rnd_spr_cnt;
    reg [7:0]  rnd_spr_oam0;
    reg [7:0]  rnd_spr_oam1;
    reg [7:0]  rnd_spr_oam2;
    reg [7:0]  rnd_spr_oam3;
    reg [8:0]  rnd_spr_start_line;
    reg [4:0]  rnd_spr_draw_cnt;
    reg        bit_spr_enable;
    reg [6:0]  bit_spr_index;
    reg        bit_spr_size; // 0 == 8x8
    reg [4:0]  bit_spr_dim;
    reg        bit_spr_flip_x;
    reg        bit_spr_flip_y;
    reg        bit_spr_x8;
    reg        bit_spr_y8;
    reg        bit_spr_layer;
    reg [1:0]  bit_spr_compositor;

    reg signed [9:0] spr_y_top;
    reg signed [9:0] spr_y_bottom;
    reg signed [9:0] target_y_s;
    reg signed [9:0] spr_row_s;
    reg signed [9:0] spr_x_left;
    reg signed [9:0] spr_x_right;
    reg        [4:0] spr_x_skip;      // how many source columns to skip on the left (0..15)
    reg        [4:0] spr_x_draw_max;  // how many visible columns to draw (0..16)
    reg signed [9:0] rnd_spr_x_cur;
    reg        [4:0] rnd_spr_x_skip;
    reg        [4:0] rnd_spr_draw_max;

    always @(*) begin
        bit_spr_enable     = rnd_spr_oam0[7];
        bit_spr_index      = rnd_spr_oam0[6:0];
        bit_spr_size       = rnd_spr_oam3[0];
        bit_spr_dim        = (bit_spr_size) ? 5'd16 : 5'd8;
        bit_spr_flip_x     = rnd_spr_oam3[1];
        bit_spr_flip_y     = rnd_spr_oam3[2];
        bit_spr_x8         = rnd_spr_oam3[3];
        bit_spr_y8         = rnd_spr_oam3[4];
        bit_spr_layer      = rnd_spr_oam3[5];
        bit_spr_compositor = rnd_spr_oam3[7:6];

        // 10-bit signed sprite top
        spr_y_top          = $signed({{2{bit_spr_y8}}, rnd_spr_oam2});
        // 10-bit signed sprite bottom
         spr_y_bottom       = spr_y_top + $signed({5'b0, bit_spr_dim});
        // 10-bit signed render y target
        target_y_s         = $signed({2'b00, rnd_target_y});
        // 10-bit signed row of sprite to render (not account for y flip)
        spr_row_s          = target_y_s - spr_y_top;
        // 10-bit signed sprite left margin
        spr_x_left         = $signed({{2{bit_spr_x8}}, rnd_spr_oam1});
        // 10-bit signed sprite right margin
        spr_x_right        = spr_x_left + $signed({5'b0, bit_spr_dim});

        if ((spr_x_right <= 10'sd0) || (spr_x_left >= 10'sd256)) begin
            // entire sprite is outside the viewport
            rnd_spr_x_skip   = 5'd0;
            rnd_spr_draw_max = 5'd0;
        end else begin
            // the width of the sprite is partially visible let's figure out how many
            // pixels to skip and how many to draw as a result

            // skip is how many pixels to the left of 0 are we
            rnd_spr_x_skip   = (spr_x_left < 10'sd0) ? (-spr_x_left[4:0]) : 5'd0;
            if (spr_x_right > 10'sd256) begin
                // sprite goes past the right margin of the viewport so only
                // draw as many pixels as there are between the sprite left and viewport margin
                rnd_spr_draw_max = 10'sd256 - spr_x_left;
            end else if (spr_x_left < 10'sd0) begin
                // sprite goes past the left margin of the viewport so only draw
                // as many pixels as the right margin of the sprite
                rnd_spr_draw_max = spr_x_right[4:0]; // bit_spr_dim - rnd_spr_x_skip
            end else begin
                // sprite is fully on the screen so use the sprite dimension
                rnd_spr_draw_max = bit_spr_dim;
            end
        end
    end

    // Render comb
    always @(*) begin
        rnd_addr = 16'h0000;
        if (rnd_active_fsm[ACTIVE_FSM_TILE]) rnd_addr = rnd_bg_addr;
        if (rnd_active_fsm[ACTIVE_FSM_SPR])  rnd_addr = rnd_spr_addr;
    end

    // line 223 has been flipped out; don't start line 0 until late in VBLANK
    wire hold_line0 = ~rnd_in_fg &&                 // in BG mode
                      (rnd_bg_fsm_state == 0) &&    // in INIT (it's not a module level local...)
                      (rnd_bg_cnt == 0) &&          // we're on cycle 0 of INIT
                      (rnd_target_y == 223) &&      // line 223 has already been rendered so we'd be rendering line 0
                      (vga_y != V_TOTAL-4);         // we're not 4 lines (2 logical lines) away from end of VBLANK

    // Render ff
    always @(posedge vga_clk) begin
        rnd_buf_wr_en <= 1'b0;

        rnd_bg_fsm(rnd_active_fsm[ACTIVE_FSM_TILE] & ~hold_line0);
        rnd_spr_fsm(rnd_active_fsm[ACTIVE_FSM_SPR]);

        if (~rst_n) begin
            rnd_active_fsm  <= 2'b01 << ACTIVE_FSM_TILE;
            rnd_buf_wr_en   <= 1'b0;
            rnd_buf_wr_data <= 8'h00;
            rnd_buf_wr_addr <= 0;
            rnd_in_fg       <= 1'b0;
            rnd_in_layer2   <= 1'b0;
        end
    end

    // drive RGB values
    reg [3:0] sat_tmp;
    reg [2:0] sat_r;
    reg [2:0] sat_g;
    reg [1:0] sat_b;
    always @(*) begin
        vga_r   = 0;
        vga_g   = 0;
        vga_b   = 0;
        sat_tmp = 0;
        sat_r   = 0;
        sat_g   = 0;
        sat_b   = 0;
        if (vga_x < 512 && vga_y < 448) begin
            // scan_byte stores a rrrgggbb packed 332
            if (RGB_PASS_THRU == 0) begin
                // assign colours 
                sat_r = scan_byte[7:5];
                sat_g = scan_byte[4:2];
                sat_b = scan_byte[1:0];
                if (bit_bg_sat_order) begin
                    sat_add();
                    sat_sub();
                end else begin
                    sat_sub();
                    sat_add();
                end
                vga_r = {sat_r, &sat_r};
                vga_g = {sat_g, &sat_g};
                vga_b = {sat_b, &sat_b, |sat_b};
            end else begin
                vga_r = {1'b0, scan_byte[7:5]};
                vga_g = {1'b0, scan_byte[4:2]};
                vga_b = {2'b00, scan_byte[1:0]};
            end
        end
    end

    // generate tile layer data
    reg [3:0] rnd_bg_gen_tmp;
    reg [2:0] rnd_bg_gen_r;
    reg [2:0] rnd_bg_gen_g;
    reg [1:0] rnd_bg_gen_b;
    reg [7:0] rnd_bg_gen_out;
    always @(*) begin
        rnd_bg_gen_tmp = 0;
        rnd_bg_gen_r   = 0;
        rnd_bg_gen_g   = 0;
        rnd_bg_gen_b   = 0;
        rnd_bg_gen_out = 0;
        case (rnd_bg_tile_attr[1:0])
        2'b00: begin // copy
            rnd_bg_gen_out = rnd_data_out; // copy tile art out (transparency is handled with the wr_en)
        end
        2'b01: begin // 50/50
            rnd_bg_gen_tmp      = {1'b0, rnd_data_out[7:5]} + rnd_buf_rd_data[7:5];
            rnd_bg_gen_out[7:5] = rnd_bg_gen_tmp[3:1];
            rnd_bg_gen_tmp      = {1'b0, rnd_data_out[4:2]} + rnd_buf_rd_data[4:2];
            rnd_bg_gen_out[4:2] = rnd_bg_gen_tmp[3:1];
            rnd_bg_gen_tmp      = {1'b0, rnd_data_out[1:0]} + rnd_buf_rd_data[1:0];
            rnd_bg_gen_out[1:0] = rnd_bg_gen_tmp[2:1];
        end
        2'b10: begin // sat add
            rnd_bg_gen_tmp      = {1'b0, rnd_data_out[7:5]} + rnd_buf_rd_data[7:5];
            rnd_bg_gen_out[7:5] = rnd_bg_gen_tmp[3] ? 3'd7 : rnd_bg_gen_tmp[2:0];
            rnd_bg_gen_tmp      = {1'b0, rnd_data_out[4:2]} + rnd_buf_rd_data[4:2];
            rnd_bg_gen_out[4:2] = rnd_bg_gen_tmp[3] ? 3'd7 : rnd_bg_gen_tmp[2:0];
            rnd_bg_gen_tmp      = {1'b0, rnd_data_out[1:0]} + rnd_buf_rd_data[1:0];
            rnd_bg_gen_out[1:0] = rnd_bg_gen_tmp[2] ? 2'd3 : rnd_bg_gen_tmp[1:0];
        end
        2'b11: begin // sat sub
            rnd_bg_gen_tmp      = {1'b0, rnd_buf_rd_data[7:5]} - {1'b0, rnd_data_out[7:5]};
            rnd_bg_gen_out[7:5] = rnd_bg_gen_tmp[3] ? 3'd0 : rnd_bg_gen_tmp[2:0];
            rnd_bg_gen_tmp      = {1'b0, rnd_buf_rd_data[4:2]} - {1'b0, rnd_data_out[4:2]};
            rnd_bg_gen_out[4:2] = rnd_bg_gen_tmp[3] ? 3'd0 : rnd_bg_gen_tmp[2:0];
            rnd_bg_gen_tmp      = {1'b0, rnd_buf_rd_data[1:0]} - {1'b0, rnd_data_out[1:0]};
            rnd_bg_gen_out[1:0] = rnd_bg_gen_tmp[3] ? 2'd0 : rnd_bg_gen_tmp[1:0];
        end
        endcase
    end

    // generate sprite layer data
    reg [3:0] rnd_spr_gen_tmp;
    reg [2:0] rnd_spr_gen_r;
    reg [2:0] rnd_spr_gen_g;
    reg [1:0] rnd_spr_gen_b;
    reg [7:0] rnd_spr_gen_out;
    always @(*) begin
        rnd_spr_gen_tmp = 0;
        rnd_spr_gen_r   = 0;
        rnd_spr_gen_g   = 0;
        rnd_spr_gen_b   = 0;
        rnd_spr_gen_out = 0;
        case (bit_spr_compositor)
        2'b00: begin // copy
            rnd_spr_gen_out = rnd_data_out; // copy tile art out (transparency is handled with the wr_en)
        end
        2'b01: begin // 50/50
            rnd_spr_gen_tmp      = {1'b0, rnd_data_out[7:5]} + rnd_buf_rd_data[7:5];
            rnd_spr_gen_out[7:5] = rnd_spr_gen_tmp[3:1];
            rnd_spr_gen_tmp      = {1'b0, rnd_data_out[4:2]} + rnd_buf_rd_data[4:2];
            rnd_spr_gen_out[4:2] = rnd_spr_gen_tmp[3:1];
            rnd_spr_gen_tmp      = {1'b0, rnd_data_out[1:0]} + rnd_buf_rd_data[1:0];
            rnd_spr_gen_out[1:0] = rnd_spr_gen_tmp[2:1];
        end
        2'b10: begin // sat add
            rnd_spr_gen_tmp      = {1'b0, rnd_data_out[7:5]} + rnd_buf_rd_data[7:5];
            rnd_spr_gen_out[7:5] = rnd_spr_gen_tmp[3] ? 3'd7 : rnd_spr_gen_tmp[2:0];
            rnd_spr_gen_tmp      = {1'b0, rnd_data_out[4:2]} + rnd_buf_rd_data[4:2];
            rnd_spr_gen_out[4:2] = rnd_spr_gen_tmp[3] ? 3'd7 : rnd_spr_gen_tmp[2:0];
            rnd_spr_gen_tmp      = {1'b0, rnd_data_out[1:0]} + rnd_buf_rd_data[1:0];
            rnd_spr_gen_out[1:0] = rnd_spr_gen_tmp[2] ? 2'd3 : rnd_spr_gen_tmp[1:0];
        end
        2'b11: begin // sat sub
            rnd_spr_gen_tmp      = {1'b0, rnd_buf_rd_data[7:5]} - {1'b0, rnd_data_out[7:5]};
            rnd_spr_gen_out[7:5] = rnd_spr_gen_tmp[3] ? 3'd0 : rnd_spr_gen_tmp[2:0];
            rnd_spr_gen_tmp      = {1'b0, rnd_buf_rd_data[4:2]} - {1'b0, rnd_data_out[4:2]};
            rnd_spr_gen_out[4:2] = rnd_spr_gen_tmp[3] ? 3'd0 : rnd_spr_gen_tmp[2:0];
            rnd_spr_gen_tmp      = {1'b0, rnd_buf_rd_data[1:0]} - {1'b0, rnd_data_out[1:0]};
            rnd_spr_gen_out[1:0] = rnd_spr_gen_tmp[3] ? 2'd0 : rnd_spr_gen_tmp[1:0];
        end
        endcase
    end

// saturated tasks
    task sat_add;
    begin
        sat_tmp = {1'b0, sat_r} + rnd_bg_sat_add[7:5];
        sat_r   = sat_tmp[3] ? 3'd7 : sat_tmp[2:0];
        sat_tmp = {1'b0, sat_g} + rnd_bg_sat_add[4:2];
        sat_g   = sat_tmp[3] ? 3'd7 : sat_tmp[2:0];
        sat_tmp = {2'b0, sat_b} + rnd_bg_sat_add[1:0];
        sat_b   = sat_tmp[2] ? 2'd3 : sat_tmp[1:0];
    end
    endtask

    task sat_sub;
    begin
        sat_tmp = {1'b0, sat_r} - rnd_bg_sat_sub[7:5];
        sat_r   = sat_tmp[3] ? 3'd0 : sat_tmp[2:0];
        sat_tmp = {1'b0, sat_g} - rnd_bg_sat_sub[4:2];
        sat_g   = sat_tmp[3] ? 3'd0 : sat_tmp[2:0];
        sat_tmp = {2'b0, sat_b} - rnd_bg_sat_sub[1:0];
        sat_b   = sat_tmp[2] ? 2'd0 : sat_tmp[1:0];
    end
    endtask

// Render Tasks
    task rnd_bg_fsm;
    input active;
    localparam
        FSM_INIT      = 0,                      // load BG bytes
        FSM_TILE_TOP  = 1,                      // fetch the next tile data modulo 33/29
        FSM_TILE_DRAW = 2,
        FSM_RETIRE    = 3,
        FSM_CLEAR     = 4;
    localparam
        TILE_DATA_X_FLIP = 6,
        TILE_DATA_Y_FLIP = 7;
    begin
        if (active) begin
            rnd_bg_cnt <= rnd_bg_cnt + 1'b1;    // multi cycle counter for FSM steps
            case (rnd_bg_fsm_state)
            // Initialize the tile layer pass
            // fetch layer control + BG control bytes
            FSM_INIT: begin
                case (rnd_bg_cnt)
                    0: begin // address layer control byte
                        rnd_bg_addr          <= VRAM_ADDR_LAYER_CONTROL;
                        if (~rnd_in_fg) begin
                            rnd_target_y <= rnd_target_y + 1'b1;
                            if (rnd_target_y == 223) begin
                                rnd_target_y <= 0;
                            end
                        end
                    end
                    1: begin // address BG scroll byte
                        rnd_bg_addr          <= (rnd_in_fg) ?
                                                VRAM_ADDR_FG_FINE_SCROLL : VRAM_ADDR_BG_FINE_SCROLL;
                    end
                    2: begin // latch control address BG color
                        rnd_bg_layer_control <= rnd_data_out;
                        rnd_bg_addr          <= (rnd_in_fg) ?
                                                VRAM_ADDR_FG_DEF_COLOR : VRAM_ADDR_BG_DEF_COLOR;
                    end
                    3: begin // latch BG scroll byte, address tile off x
                        rnd_bg_fine_scroll   <= rnd_data_out;
                        rnd_bg_addr          <= (rnd_in_fg) ? 
                                                VRAM_ADDR_FG_TILE_OFF_X : VRAM_ADDR_BG_TILE_OFF_X;
                    end
                    4: begin // latch BG color, address tile off y
                        // compute scrolled y
                        rnd_scrolled_y <= (rnd_target_y + bit_bg_fine_scroll_y);
                        if ((rnd_target_y + bit_bg_fine_scroll_y) > 231) begin
                            rnd_scrolled_y <= (rnd_target_y + bit_bg_fine_scroll_y) - 232;
                        end

                        rnd_bg_def_color     <= rnd_data_out;
                        rnd_bg_addr          <= (rnd_in_fg) ?
                                                VRAM_ADDR_FG_TILE_OFF_Y : VRAM_ADDR_BG_TILE_OFF_Y;
                    end
                    5: begin // latch tile off x // address sat_add byte
                        rnd_bg_tile_off_x    <= rnd_data_out;
                        rnd_bg_addr          <= VRAM_ADDR_BG_SAT_ADD;
                    end
                    6: begin // latch tile off y (nodulo 28)
                        rnd_bg_tile_off_y    <= rnd_data_out;
                        rnd_bg_addr          <= VRAM_ADDR_BG_SAT_SUB;
                    end
                    7: begin // latch sat add
                        rnd_bg_sat_add       <= rnd_data_out;
                    end
                    8: begin // latch sat sub and kick off tile drawing
                        rnd_bg_sat_sub       <= rnd_data_out;
                        rnd_bg_cnt           <= 0;
                        if (rnd_in_fg) begin
                            rnd_bg_fsm_state <= bit_bg_layer_fg_enable ? FSM_TILE_TOP : FSM_RETIRE;
                        end else begin
                            rnd_bg_fsm_state <= bit_bg_layer_bg_enable ? FSM_TILE_TOP : FSM_CLEAR;
                        end
                        rnd_buf_wr_addr      <= 8'hFF; // since we pre-increment in the write phase
                        rnd_bg_tile_y        <= rnd_scrolled_y >> 3; // tile_y based on scan row + fine scroll
                        rnd_bg_tile_x        <= 0;

                        // schedule scanbuf read first pixel
                        rnd_buf_rd_addr      <= 0;
                    end
                endcase
            end
            // Tile Top State (loops upto 33 tiles)
            // Fetch the next tile data and attribute bytes and
            // getting ready to jump to the DRAW state
            FSM_TILE_TOP: begin
                case (rnd_bg_cnt)
                    0: begin // fetch tile byte
                        // only need coarse scrolling 
                        rnd_bg_addr <= ((rnd_in_fg) ? VRAM_ADDR_FG_TILE_DATA : VRAM_ADDR_BG_TILE_DATA) + 
                            ((rnd_bg_tile_y + bit_bg_tile_off_y) > 28 ?
                             (rnd_bg_tile_y + bit_bg_tile_off_y - 29) :
                             (rnd_bg_tile_y + bit_bg_tile_off_y)) * 16'd33 + 

                            ((rnd_bg_tile_x + bit_bg_tile_off_x) > 32 ?
                             (rnd_bg_tile_x + bit_bg_tile_off_x - 33) :
                             (rnd_bg_tile_x + bit_bg_tile_off_x));
                    end
                    1: begin
                        // address the FG tile attribute if we're in FG
                        if (rnd_in_fg) begin
                            rnd_bg_addr <= rnd_bg_addr + VRAM_ADDR_FG_TILE_ATTR - VRAM_ADDR_FG_TILE_DATA;
                        end
                    end
                    2: begin //read tile data and address first art pixel
                        rnd_bg_tile_data   <= rnd_data_out;
                        if (rnd_bg_tile_x == 0) begin
                            // for the first tile we need to account for both x and y scrolling 
                            // we draw 8 - bit_bg_fine_scroll_x pixels in the first pass
                            rnd_bg_addr <= ((rnd_in_fg) ? VRAM_ADDR_FG_TILE_ART : VRAM_ADDR_BG_TILE_ART) +
                                           {rnd_data_out[5:0], 6'd0} + // we're at the base of the 64 bytes
                                           {(rnd_data_out[TILE_DATA_Y_FLIP] ? 3'd7 - rnd_scrolled_y[2:0] : rnd_scrolled_y[2:0]), 3'd0} + // row
                                           (rnd_data_out[TILE_DATA_X_FLIP] ? 3'd7 - bit_bg_fine_scroll_x : bit_bg_fine_scroll_x);    // col
                        end else begin
                            // for the rest we draw full 8 pixels until we finish the line
                            rnd_bg_addr <= ((rnd_in_fg) ? VRAM_ADDR_FG_TILE_ART : VRAM_ADDR_BG_TILE_ART) +
                                           {rnd_data_out[5:0], 6'd0} + // we're at the base of the 64 bytes
                                           {(rnd_data_out[TILE_DATA_Y_FLIP] ? 3'd7 - rnd_scrolled_y[2:0] : rnd_scrolled_y[2:0]), 3'd0} + // row
                                           (rnd_data_out[TILE_DATA_X_FLIP] ? 3'd7 : 0);    // col
                        end
                    end
                    3: begin // latch tile attribute byte, increment pixel address
                        rnd_bg_tile_attr   <= (rnd_in_fg) ? rnd_data_out : 8'h00; // BG use 00 which means copy
                        rnd_bg_addr        <= (rnd_bg_tile_data[TILE_DATA_X_FLIP] ? (rnd_bg_addr - 1'b1) : (rnd_bg_addr + 1'b1));
                        rnd_bg_cnt         <= (rnd_bg_tile_x == 0) ?  bit_bg_fine_scroll_x : 0; // offset the first tile
                        rnd_bg_fsm_state   <= FSM_TILE_DRAW;
                        // schedule scanbuf read next pixel
                        rnd_buf_rd_addr    <= rnd_buf_rd_addr + 1'b1;
                    end
                endcase
            end
            // Tile Draw Loop (upto 8 times)
            // Draws upto 8 pixels to scanout stops at the end of a tile art boundary.
            FSM_TILE_DRAW: begin
                // render at this point rnd_buf_rd_data should hold the current byte of the scan buffer
                rnd_bg_addr      <= (rnd_bg_tile_data[TILE_DATA_X_FLIP] ? (rnd_bg_addr - 1'b1) : (rnd_bg_addr + 1'b1));

                rnd_buf_wr_addr  <= rnd_buf_wr_addr + 1'b1; // advance to next scanout byte
                rnd_buf_wr_data  <= (rnd_data_out == TRANSPARENT_PIXEL) ? rnd_bg_def_color : rnd_bg_gen_out;
                rnd_buf_wr_en    <= (rnd_in_fg) ? 
                                    ((rnd_data_out != TRANSPARENT_PIXEL) ? 1'b1 : 1'b0) : // FG only write non-transparent
                                    1'b1;                                                 // BG always write

                // are we at the end of the scan buffer?
                if (rnd_buf_wr_addr == 8'hFE) begin
                    // we're drawing the last pixel (we're writing to byte 255 next)
                    rnd_bg_fsm_state <= FSM_RETIRE;
                end else if (rnd_bg_cnt == 7) begin
                    // we've drawn the 8'th pixel of the tile hop to fsm_tile_top
                    rnd_bg_cnt       <= 0;
                    // drawing the next adjacent tile
                    rnd_bg_tile_x    <= rnd_bg_tile_x + 1'b1;
                    rnd_bg_fsm_state <= FSM_TILE_TOP;
                end else begin
                    // schedule scanbuf read next pixel
                    // (we do this here because TILE_TOP also increments the address so
                    //  if we always incremented it we would skip a byte between tiles)
                    rnd_buf_rd_addr  <= rnd_buf_rd_addr + 1'b1;
                end
            end
            // Tile Clear Scanbuf State
            // BG is disabled so just fill the scanline with default color
            FSM_CLEAR: begin
                rnd_buf_wr_en        <= 1'b1;
                rnd_buf_wr_data      <= rnd_bg_def_color;
                rnd_buf_wr_addr      <= rnd_buf_wr_addr + 1'b1;
                if (rnd_buf_wr_addr == 8'hFE) begin
                    rnd_bg_fsm_state <= FSM_RETIRE;
                end
            end
            // Tile Retire
            // We're done rendering the tile pass, jump to the next sprite pass
            FSM_RETIRE: begin
                // move to the next FSM state
                rnd_active_fsm       <= {rnd_active_fsm[0], rnd_active_fsm[1]};
                rnd_bg_addr          <= 16'h0000;
                rnd_bg_fsm_state     <= FSM_INIT;
                rnd_bg_cnt           <= 0;
                rnd_bg_tile_x        <= 0;
                rnd_bg_tile_y        <= 0;
                rnd_bg_tile_data     <= 8'h00;
                rnd_bg_fine_scroll   <= 8'h00;
                rnd_bg_def_color     <= 8'h00;
                rnd_bg_tile_off_x    <= 8'h00;
                rnd_bg_tile_off_y    <= 8'h00;
                rnd_in_fg            <= ~rnd_in_fg; // alternate between BG and FG layers
            end
            endcase
        end
        if (~rst_n) begin
            rnd_bg_addr          <= 16'h0000;
            rnd_bg_fsm_state     <= FSM_INIT;
            rnd_bg_cnt           <= 0;
            rnd_bg_tile_x        <= 0;
            rnd_bg_tile_y        <= 0;
            rnd_bg_tile_data     <= 8'h00;
            rnd_bg_layer_control <= 8'h00;
            rnd_bg_fine_scroll   <= 8'h00;
            rnd_bg_def_color     <= 8'h00;
            rnd_bg_tile_off_x    <= 8'h00;
            rnd_bg_tile_off_y    <= 8'h00;
            rnd_target_y         <= 0;
            rnd_scrolled_y       <= 0;
            rnd_bg_sat_add       <= 8'h00;
            rnd_bg_sat_sub       <= 8'h00;
        end
    end
    endtask

    // Complete rnd_spr_fsm task
    task rnd_spr_fsm;
    input active;
    localparam
        FSM_INIT        = 0,
        FSM_DRAW_SPRITE = 1,
        FSM_NEXT_SPRITE = 2,
        FSM_RETIRE      = 3;
    reg [15:0] spr_row_base;
    begin
        if (active) begin
            rnd_spr_cnt <= rnd_spr_cnt + 1'b1;
            case (rnd_spr_fsm_state)
            FSM_INIT: begin
                case (rnd_spr_cnt)
                0: begin
                    if ((rnd_in_layer2 & ~bit_bg_layer_spr2_enable) ||
                        (~rnd_in_layer2 & ~bit_bg_layer_spr1_enable)) begin
                        rnd_spr_fsm_state <= FSM_RETIRE;
                    end
                    rnd_spr_addr <= VRAM_ADDR_SPR_OAM + {rnd_spr_cur_sprite, 2'b00};
                end
                1: begin
                    rnd_spr_addr <= rnd_spr_addr + 1'b1;
                end
                2: begin
                    rnd_spr_oam0 <= rnd_data_out;
                    rnd_spr_addr <= rnd_spr_addr + 1'b1;
                    if (~rnd_data_out[7]) begin
                        rnd_spr_cnt       <= 0;
                        rnd_spr_fsm_state <= FSM_NEXT_SPRITE;
                    end
                end
                3: begin
                    rnd_spr_oam1 <= rnd_data_out;
                    rnd_spr_addr <= rnd_spr_addr + 1'b1;
                end
                4: begin
                    rnd_spr_oam2 <= rnd_data_out;
                end
                5: begin
                    rnd_spr_oam3      <= rnd_data_out;
                    rnd_spr_fsm_state <= FSM_DRAW_SPRITE;
                    rnd_spr_cnt       <= 0;
                end
                endcase
            end

            FSM_DRAW_SPRITE: begin
                case (rnd_spr_cnt)
                0: begin
                    if (rnd_in_layer2 != bit_spr_layer) begin
                        rnd_spr_fsm_state <= FSM_NEXT_SPRITE;
                    end else if ((target_y_s >= spr_y_top) &&
                               (target_y_s < spr_y_bottom) &&
                               (rnd_spr_draw_max != 5'd0)) begin
                        rnd_spr_start_line <= bit_spr_flip_y ?
                            (bit_spr_dim - spr_row_s[4:0] - 5'd1) :
                            spr_row_s[4:0];
                        rnd_spr_x_cur    <= (spr_x_left < 10'sd0) ? 10'sd0 : spr_x_left;
                        rnd_spr_draw_cnt <= 5'd0;
                    end else begin
                        rnd_spr_fsm_state <= FSM_NEXT_SPRITE;
                    end
                end
                1: begin
                    // set address of first pixel
                    spr_row_base = VRAM_ADDR_SPR_ART +
                        {bit_spr_index, 6'b000000} +
                        (bit_spr_size ? {rnd_spr_start_line, 4'b0000}
                                      : {rnd_spr_start_line, 3'b000});
                    rnd_spr_addr <= spr_row_base +
                        (bit_spr_flip_x ? (bit_spr_dim - 5'd1 - rnd_spr_x_skip)
                                        : rnd_spr_x_skip);
                    // set scanbuf read pointer
                    rnd_buf_rd_addr <= rnd_spr_x_cur[7:0];
                end
                2: begin
                    // Wait 1 cycle for registered VRAM read; advance art addr for pixel 1
                    rnd_spr_addr <= bit_spr_flip_x ? (rnd_spr_addr - 16'd1)
                                                   : (rnd_spr_addr + 16'd1);
                    // advance read pointer priming it to loop on cnt==3
                    rnd_buf_rd_addr <= rnd_buf_rd_addr + 1'b1;
                end
                3: begin
                    // Advance art addr for subsequent pixel
                    rnd_spr_addr <= bit_spr_flip_x ? (rnd_spr_addr - 16'd1)
                                                   : (rnd_spr_addr + 16'd1);

                    // advance read pointer
                    rnd_buf_rd_addr <= rnd_buf_rd_addr + 1'b1;

                    // Write visible scanout pixel (clamped to 0..255)
                    if ((rnd_spr_x_cur >= 10'sd0) && (rnd_spr_x_cur < 10'sd256)) begin
                        rnd_buf_wr_addr <= rnd_spr_x_cur[7:0];
                        rnd_buf_wr_data <= rnd_spr_gen_out;
                        rnd_buf_wr_en   <= (rnd_data_out == TRANSPARENT_PIXEL) ? 1'b0 : 1'b1;
                    end

                    rnd_spr_x_cur    <= rnd_spr_x_cur + 10'sd1;
                    rnd_spr_draw_cnt <= rnd_spr_draw_cnt + 5'd1;

                    if ((rnd_spr_draw_cnt == (rnd_spr_draw_max - 5'd1)) ||
                        (rnd_spr_x_cur == 10'sd255)) begin
                        rnd_spr_fsm_state <= FSM_NEXT_SPRITE;
                    end else begin
                        rnd_spr_cnt <= rnd_spr_cnt;
                    end
                end
                endcase
            end

            FSM_NEXT_SPRITE: begin
                rnd_spr_cur_sprite <= rnd_spr_cur_sprite + 1'b1;
                if (rnd_spr_cur_sprite == (MAX_SPRITES - 1)) begin
                    rnd_spr_fsm_state <= FSM_RETIRE;
                end else begin
                    rnd_spr_fsm_state <= FSM_INIT;
                    rnd_spr_cnt       <= 0;
                end
            end

            FSM_RETIRE: begin
                if (~rnd_in_layer2 | (rnd_in_layer2 & scan_line_strobe)) begin
                    rnd_active_fsm     <= {rnd_active_fsm[0], rnd_active_fsm[1]};
                    rnd_spr_addr       <= 16'h0000;
                    rnd_spr_cur_sprite <= 0;
                    rnd_spr_cnt        <= 0;
                    rnd_spr_fsm_state  <= FSM_INIT;
                    rnd_spr_oam0       <= 8'h00;
                    rnd_spr_oam1       <= 8'h00;
                    rnd_spr_oam2       <= 8'h00;
                    rnd_spr_oam3       <= 8'h00;
                    rnd_spr_x_cur      <= 10'sd0;
                    rnd_spr_draw_cnt   <= 5'd0;
                    rnd_in_layer2      <= ~rnd_in_layer2;
                end
            end
            endcase
        end

        if (~rst_n) begin
            rnd_spr_addr       <= 16'h0000;
            rnd_spr_cur_sprite <= 0;
            rnd_spr_cnt        <= 0;
            rnd_spr_fsm_state  <= FSM_INIT;
            rnd_spr_oam0       <= 8'h00;
            rnd_spr_oam1       <= 8'h00;
            rnd_spr_oam2       <= 8'h00;
            rnd_spr_oam3       <= 8'h00;
            rnd_spr_x_cur      <= 10'sd0;
            rnd_spr_draw_cnt   <= 5'd0;
        end
    end
    endtask
endmodule