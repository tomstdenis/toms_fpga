/* Tilemode Engine

Overview: 8x8 tile + 8x8/16x16 sprite render on a 256x224 surface with pixel doubling
to fill most of a 640x480 VGA scanout.

Specs:
    - vga_clk double pumped @50MHz, cpu_clk @ "other"
    - 33x29 tile scrollable + offsetable background (1 byte per tile)
        - tile byte: [5:0] = index, [6] = X flip, [7] = Y flip
    - 33x29 tile scrollable + offsetable foreground (1 byte per tile)
        - tile byte: [5:0] = index, [6] = X flip, [7] = Y flip
    - 32 HW sprite slots supporting both 8x8 and 16x16 tiles
        - sprite bytes
            byte 0: [7] = enable, [6:0] = index
            byte 1: [7:0] = X[7:0] position (0..255)
            byte 2: [7:0] = Y[7:0] position (0..223)
            byte 3: [0] = 8x8(0)/16x16(1) switch, [1] = X flip, [2] = Y flip,
                    [3] = bit X_sel, [4] = bit Y_sel, [7:5] = unused
        - sprite on screen X/Y
            - depends on X_sel and Y_sel
            - when X_sel==0 then X[7:0] is the position on the screen
            - when X_sel==1 then the x-coord is 0 and we skip the first X[3:0] pixels
            - (same idea for Y/Y_sel)
    - 1 HW 16x16 cursor
    - 20 KB of VRAM
        - 0x0000..0x0FFF = fg tile art (64, 8x8 images row major linear scan)
        - 0x1000..0x1FFF = bg tile art (64, 8x8 images)
        - 0x2000..0x2FFF = bg tile data (33*29 bytes), fg tile data (32*28 bytes), sprite OAMs (32*4 bytes)
            - 0x2000..0x23BC - bg tile data in row major order
            - 0x23BD..0x23FF - [FREE]
            - 0x2400..0x27BC - fg tile data
            - 0x27BD..0x27FF - [FREE]
            - 0x2800..0x287F - sprite OAM data (32 sprites x 4 bytes each)
            - 0x2880..0x28FF - [FREE]
            - 0x2900         - layer control byte
                - [0]   - enable bg (1) / disable bg (0)
                - [1]   - enable sprites (1) / disable sprites (0)
                - [2]   - enable fg (1) / disable fg (0)
                - [3]   - enable cursor (1) / disable cursor (0)
                - [5:4] - cursor sel (0x2A00,0x2B00,0x2C00,0x2D00)
            - 0x2901         - BG scroll
                - [2:0] - X pixel scroll
                - [5:3] - Y pixel scroll
                - [7:6] - unused
            - 0x2902         - BG default colour (drawn when BG tiles have the 0xE3 byte)
            - 0x2903         - BG tile offset X, uses bits [4:0]
            - 0x2904         - BG tile offset Y, uses bits [4:0]
            - 0x2905         - FG scroll
                - [2:0] - X pixel scroll
                - [5:3] - Y pixel scroll
                - [7:6] - unused
            - 0x2906         - FG default color (when the tile pixel is 0xE3)
            - 0x2907         - FG tile offset X, uses bits [4:0]
            - 0x2908         - FG tile offset Y, uses bits [4:0]
            - 0x2909         - HW cursor X
            - 0x290A         - HW cursor y
            - 0x290B..0x29FF - [FREE]
            - 0x2A00..0x2DFF - HW cursor sprite data (four 16x16)
            - 0x2E00..0x2FFF - [FREE] for other uses
        - 0x3000..0x4FFF = sprite art (upto 128 8x8 sprites, min: 32, 16x16 sprites)
            - Sprite data is stored in 64 byte chunks where a 16x16 sprite consumes
              four contiguous chunks.  16x16 sprites can start at any 64 byte alignment
    - 2KB scanout buffer
        - 0x0000..0x00FF - buffer 0
        - 0x0100..0x01FF - buffer 1
        - 0x0200..0x07FF - [FREE] for use by renderer
    - art pixel data is in RGB332 format no palette
        - [7:5] - red
        - [4:2] - green
        - [1:0] - blue
    - "row major" order means the first row, then the next
        - e.g. for a 8x8 sprite bytes 0..7 are the first row, bytes 8..15 are the second row
        - same for tile maps, e.g. bytes 0..32 are the first fg row, bytes 33..65 are the second row
        - sprites can be mixed 8x8/16x16.  A 8x8 sprite occupies "the next" 64 bytes and
          16x16 sprites occupy "the next" 256 bytes.  The bits [6:0] of byte 0 of the OAM
          is used as the upper 6 bits of the address so sprites start at {oam_byte0[6:0], 6'd0}
          in the sprite region of VRAM
        - Sprite indices 125, 126, and 127 with 16x16 sprites will result in it wrapping back
          to the start of the 13-bit span (back to 0x3000...)
    - CPU access provided by indirect ports
        - clocked on cpu_clk (rest is clocked on vga_clk)
        - [0]    cpu_wr_en
        - [15:0] cpu_addr
        - [7:0]  cpu_data_out (output to CPU)
        - [7:0]  cpu_data_in (input from CPU)
        - Recommended 8-bit MMIO:
            - 0x00: cpu_addr[7:0]
            - 0x01: cpu_addr[15:8]
            - 0x02: data (read cpu_data_out, write cpu_data_in + cpu_wr_en=1 for one cpu cycle)
                - read/writes will auto increment the 16-bit latched address that is mapped
                  to the cpu_addr port.  Allowing streaming data in/out without having to program
                  new addresses all the time
                - Will rely on the fact that CPU takes multiple cycles so by time a write to
                  0x01 happens multiple cycles will happen before the cpu can read 0x02 meaning
                  the tilemode has plenty of time to provide the data via registered BRAMs

Theory of operation:
    - The scanout is read from the scanout buffer, ping ponging between buffer 0 and 1
        - Uses pixel doubling in X and Y.
        - Only 512 pixels wide are drawn (rest are black) (256 source pixels)
        - Only 448 pixels tall are drawn (rest are black) (224 unique lines)
        - Render has 1600 dot clock cycles to produce the next line buffer
    - On POR the render starts drawing logical line 1, on vblank it prepares line 0 like usual        
    - Render always draws using painters algo the BG, sprites, FG, then HW cursor (all if enabled)
        - BG layer (if enabled):
            - Only 32x28 8x8 tiles are being drawn but because it allows scrolling
              the tilemap is in 33x29 format.
            - Drawn using X/Y scrolling from a 33x29 map
            - Transparent tile pixels (0xE3) use the BG default colour
        - BG layer (if not enabled):
            - Write the BG default colour to the scan buffer
        - Sprites (if enabled):
            - Drawn from sprite 0 to 31, higher numbered sprites will overwrite lower numbed
              sprites
            - OAM read before reading art data
            - 0xE3 valued pixels are transparent
        - FG layer (if enabled):
            - Draws like BG layer (except no fill if disabled)
        - HW cursor (if enabled):
            - Draws a 16x16 sprite on top of all layers.
            - 0xE3 valued pixels are transparent

Implementation:
    - VRAM is DP but one port is used by the CPU side so we can only read OR write from VRAM
    - scanout buffer is DP but one port is used by the VGA scanout so same deal
    - For timing closure we'll use registered BRAMs (1 cycle added latency)
    - We have 1600 cycles to prepare the next buffer (rough notes for cycle budgeting)
        - For the love of all that is synchronous, recall you're drawing the NEXT
          line, e.g. (vga_y/2)+1 not (vga_y/2)
        - BG rendering (this is the logic for non-scrolling, update for scrolling later))
            - 1 cycle, Address default layer control byte
TODO: comment on that this pass handles FG too so we're addressing FG or BG bytes shouldn't impact scheduling            
            - 1 cycle, address BG/FG scroll byte
            - 1 cycle, latch layer control byte, address default BG colour
            - 1 cycle, latch BG/FG scroll byte, address BG/FG tile offset X
            - 1 cycle, latch BG/FG default colour, addres BG/FG tile offset Y
            - 1 cycle, latch BG/FG tile offset X
            - 1 cycle, latch BG/FG tile offset Y (modulo 28)
            - 32 times
                - 1 cycle, set tile data address (based on coarse scrolling and vga_x/vga_y)
                - 1 cycle, wait
                - 1 cycle, Read tile data (flip/index), address first pixel of art data
                - 1 cycle, wait, increment art address
                - 8 times
                    - 1 cycle, Read art data, increment art address, issue write to scanout buffer
            - 7 + 32 * (1+1+1+1+8*(1))  = 391 cycles (7+256 if disabled to fill scan buffer)
            - To handle scrolling it's better to think of this as a "for 256 pixels" job
              where each tile art boundary you jump to reading the next art tile data
        - SPRITE rendering (this assumes they're all drawn for max cycle spend)
            - 32 times
                - 1 cycle, set OAM byte 0 address
                - 1 cycle, wait and increment OAM address
                - 1 cycle, read oam byte 0, increment OAM address
                - 1 cycle, read oam byte 1, increment OAM address
                - 1 cycle, read oam byte 2
                - 1 cycle, read oam byte 3, set address of first sprite pixel
                - 1 cycle, wait, increment sprite pixel address
                - 8 or 16 times (depending on if this is 8x8 or 16x16)
                    - 1 cycle, read art pixel, write pixel (if not transparent), inc addresses
                - Each sprite takes ~15 or ~23 cycles depending on 8x8 or 16x16 mode
            - 32 * (7+(8,16)*1) = 480 or 736 cycles
        - FG rendering
            - Similar to BG 
            - Cycles: ~391
        - HW cursor rendering
            - Should be roughly like SPRITE rendering
            - Cycles:
                - 1 cycle, to set HW cursor X address
                - 1 cycle, wait, set address of Y
                - 1 cycle, latch X
                - 1 cycle, latch Y, address first pixel of cursor
                - 1 cycle, wait, advance pixel address
                - 16 times:
                    - 1 cycle, write cursor to scanout, advance addresses
            - Budget: 5 + 16 = 21 cycles
        - Total expected cycle spend: around 391 + 736 + 391 + 21 = ~1539, out of
          3200 :)
        - Most likely I will implement this as four FSMs that hand off to each other
            - All in the same block since they will drive the same VRAM/scanout ports
            - Each will drive their own vram_addr net which is then muxed into the BRAM
              address port
            - FSM 0: BG tiles, waits for scanout to strobe it switched buffers
            - FSM 1: Sprite rendering
            - FSM 2: FG tiles
            - FSM 3: HW cursor rendering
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
    parameter MAX_SPRITES  = 32,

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

// VRAM 20KB
    reg [7:0]  vram[0:20479];
    reg [15:0] rnd_addr;            // render addressing this is driven by a mux later on
    reg [7:0]  rnd_data_out;

    // CPU interface
    always @(posedge cpu_clk) begin
        if (cpu_wr_en) begin
            vram[cpu_addr] <= cpu_data_in;
        end else begin
            cpu_data_out   <= vram[cpu_addr];
        end
    end

    // RND interface
    always @(posedge vga_clk) begin
        rnd_data_out <= vram[rnd_addr];
    end

// SCANOUT buffer 2KB
    reg [7:0]  scanout[0:2047];
    reg [7:0]  rnd_scan_addr;           // render port (write)
    reg [7:0]  rnd_scan_data_in;
    reg        rnd_scan_wr_en;
    reg [7:0]  scan_scan_addr;          // SCANOUT port (read)
    reg [7:0]  scan_scan_data_out;
    reg        scan_line_no;            // which line is being rendered
    reg        scan_line_strobe;        // goes high for 1 cycle when line buffer swaps

    always @(posedge vga_clk) begin
        if (rnd_scan_wr_en) begin
            scanout[{2'b00, ~scan_line_no, rnd_scan_addr}] <= rnd_scan_data_in;
        end
    end
    always @(posedge vga_clk) begin
        scan_scan_data_out <= scanout[{2'b00, scan_line_no, scan_scan_addr}];
    end

// SCANOUT driver (generates the 512x448 image from the scanout BRAM)
    reg [7:0] scan_byte;
    reg scan_sig;
    always @(posedge vga_clk) begin
        scan_line_strobe <= 1'b0;
        if (vga_x < 512 && vga_y < 448) begin
            scan_sig <= 1'b0;
            // draw the next pixel
            scan_byte <= scan_scan_data_out;
            if (~vga_x[0] & vga_phase) begin
                // change address on even columns so the data is ready for the next
                // even column with BRAM registered latency
                scan_scan_addr <= scan_scan_addr + 1'b1;
            end
        end else begin
            // handle resetting
            scan_byte <= 8'h00;         // output black
            // we don't need to reset scan_scan_addr since it's 8 bits
            // and we read out 256 bytes so it should be zero here already

            // flip the buffer and strobe the render once per line as soon as we're
            // done with the buffer
            if (~scan_sig && vga_y[0]) begin
                scan_sig <= 1'b1;
                // odd line so we need to flip pages
                scan_line_no     <= ~scan_line_no;
                scan_line_strobe <= 1'b1;
            end
            if (vga_x == H_TOTAL-1) begin
                scan_byte <= scan_scan_data_out;
            end
        end

        if (~rst_n) begin
            scan_scan_addr   <= 0;
            scan_line_no     <= 1'b0;
            scan_line_strobe <= 1'b0;
            scan_byte        <= 8'h00;
            scan_sig         <= 1'b0;
        end
    end
    always @(*) begin
        vga_r = 0;
        vga_g = 0;
        vga_b = 0;
        if (active_video) begin
            // scan_byte stores a rrrgggbb packed 332
            if (RGB_PASS_THRU == 0) begin
                vga_r = {scan_byte[7:5], &scan_byte[7:5]};
                vga_g = {scan_byte[4:2], &scan_byte[4:2]};
                vga_b = {scan_byte[1:0], &scan_byte[1:0], |scan_byte[1:0]};
            end else begin
                vga_r = {1'b0, scan_byte[7:5]};
                vga_g = {1'b0, scan_byte[4:2]};
                vga_b = {2'b00, scan_byte[1:0]};
            end
        end
    end
// RENDER engine
    reg [3:0] rnd_active_fsm;               // one-hot encoding the FSM's 
    reg [7:0] rnd_target_y;                 // which Y line are we drawing at start
    reg [7:0] rnd_scrolled_y;
    reg       rnd_in_fg;                    // are we rendering the FG layer?

    localparam 
        ACTIVE_FSM_BG  = 0,
        ACTIVE_FSM_SPR = 1,
        ACTIVE_FSM_FG  = 2,
        ACTIVE_FSM_CUR = 3;

    // register addresses in VRAM
    localparam
        VRAM_ADDR_LAYER_CONTROL   = 16'h2900,

        VRAM_ADDR_BG_FINE_SCROLL  = 16'h2901,
        VRAM_ADDR_BG_DEF_COLOR    = 16'h2902,
        VRAM_ADDR_BG_TILE_OFF_X   = 16'h2903,
        VRAM_ADDR_BG_TILE_OFF_Y   = 16'h2904,
        VRAM_ADDR_BG_TILE_DATA    = 16'h2000,       // base of BG tile map 33x29 bytes long
        VRAM_ADDR_BG_TILE_ART     = 16'h1000,

        VRAM_ADDR_FG_FINE_SCROLL  = 16'h2905,
        VRAM_ADDR_FG_DEF_COLOR    = 16'h2906,
        VRAM_ADDR_FG_TILE_OFF_X   = 16'h2907,
        VRAM_ADDR_FG_TILE_OFF_Y   = 16'h2908,
        VRAM_ADDR_FG_TILE_DATA    = 16'h2400,       // base of FG tile map 33x29 bytes long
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
    reg [3:0]  rnd_bg_cnt;                  // BG render fsm counter

    // BG bitfields
    reg        bit_bg_layer_bg_enable;
    reg        bit_bg_layer_spr_enable;
    reg        bit_bg_layer_fg_enable;
    reg        bit_bg_layer_cur_enable;
    reg [1:0]  bit_bg_layer_cursor_sel;
    reg [2:0]  bit_bg_fine_scroll_x;
    reg [2:0]  bit_bg_fine_scroll_y;
    reg [4:0]  bit_bg_tile_off_x;
    reg [4:0]  bit_bg_tile_off_y;

    // drive bitfields
    always @(*) begin
        bit_bg_layer_bg_enable  = rnd_bg_layer_control[0];
        bit_bg_layer_spr_enable = rnd_bg_layer_control[1];
        bit_bg_layer_fg_enable  = rnd_bg_layer_control[2];
        bit_bg_layer_cur_enable = rnd_bg_layer_control[3];
        bit_bg_layer_cursor_sel = rnd_bg_layer_control[5:4];

        bit_bg_fine_scroll_x    = rnd_bg_fine_scroll[2:0];
        bit_bg_fine_scroll_y    = rnd_bg_fine_scroll[5:3];

        bit_bg_tile_off_x       = rnd_bg_tile_off_x[4:0];
        bit_bg_tile_off_y       = rnd_bg_tile_off_y[4:0];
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

    // drive bits
    always @(*) begin
        bit_spr_enable = rnd_spr_oam0[7];
        bit_spr_index  = rnd_spr_oam0[6:0];
        bit_spr_size   = rnd_spr_oam3[0];
        bit_spr_dim    = (bit_spr_size) ? 5'd16 : 5'd8;
        bit_spr_flip_x = rnd_spr_oam3[1];
        bit_spr_flip_y = rnd_spr_oam3[2];
        bit_spr_x8     = rnd_spr_oam3[3];
        bit_spr_y8     = rnd_spr_oam3[4];
    end

    // CUR FSM regs
    reg [15:0] rnd_cur_addr;                // VRAM address register for the CUR FSM

    // Render comb
    always @(*) begin
        rnd_addr = 16'h0000;
        if (rnd_active_fsm[ACTIVE_FSM_BG] | rnd_active_fsm[ACTIVE_FSM_FG]) rnd_addr = rnd_bg_addr;
        if (rnd_active_fsm[ACTIVE_FSM_SPR])                                rnd_addr = rnd_spr_addr;
        if (rnd_active_fsm[ACTIVE_FSM_CUR])                                rnd_addr = rnd_cur_addr;
    end

    // Render ff
    always @(posedge vga_clk) begin
        rnd_scan_wr_en <= 1'b0;

        rnd_bg_fsm(rnd_active_fsm[ACTIVE_FSM_BG] | rnd_active_fsm[ACTIVE_FSM_FG]);
        rnd_spr_fsm(rnd_active_fsm[ACTIVE_FSM_SPR]);
        rnd_cur_fsm(rnd_active_fsm[ACTIVE_FSM_CUR]);

        if (~rst_n) begin
            rnd_active_fsm   <= 4'b0001 << ACTIVE_FSM_BG;
            rnd_scan_wr_en   <= 1'b0;
            rnd_scan_data_in <= 8'h00;
            rnd_scan_addr    <= 0;
            rnd_in_fg        <= 1'b0;
        end
    end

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
            FSM_INIT: begin                     // fetch layer control + BG control bytes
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
                    5: begin // latch tile off x
                        rnd_bg_tile_off_x    <= rnd_data_out;
                    end
                    6: begin // latch tile off y (nodulo 28)
                        rnd_bg_tile_off_y    <= rnd_data_out;
                        rnd_bg_cnt           <= 0;
                        if (rnd_in_fg) begin
                            rnd_bg_fsm_state <= bit_bg_layer_fg_enable ? FSM_TILE_TOP : FSM_RETIRE;
                        end else begin
                            rnd_bg_fsm_state <= bit_bg_layer_bg_enable ? FSM_TILE_TOP : FSM_CLEAR;
                        end
                        rnd_scan_addr        <= 8'hFF; // since we pre-increment in the write phase
                        rnd_bg_tile_y        <= rnd_scrolled_y >> 3; // tile_y based on scan row + fine scroll
                        rnd_bg_tile_x        <= 0;
                    end
                endcase
            end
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
                    1: begin end // wait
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
                    3: begin // wait, increment pixel address
                        rnd_bg_addr        <= (rnd_bg_tile_data[TILE_DATA_X_FLIP] ? (rnd_bg_addr - 1'b1) : (rnd_bg_addr + 1'b1));
                        rnd_bg_cnt         <= (rnd_bg_tile_x == 0) ?  bit_bg_fine_scroll_x : 0; // offset the first tile
                        rnd_bg_fsm_state   <= FSM_TILE_DRAW;
                    end
                endcase
            end
            FSM_TILE_DRAW: begin // draw 8 pixels to scanout in a row honouring 0xE3 byte
                rnd_bg_addr      <= (rnd_bg_tile_data[TILE_DATA_X_FLIP] ? (rnd_bg_addr - 1'b1) : (rnd_bg_addr + 1'b1));
                rnd_scan_addr    <= rnd_scan_addr + 1'b1; // advance to next scanout byte
                rnd_scan_data_in <= (rnd_data_out == TRANSPARENT_PIXEL) ? rnd_bg_def_color : rnd_data_out;
                rnd_scan_wr_en   <= (rnd_in_fg) ? 
                                    ((rnd_data_out != TRANSPARENT_PIXEL) ? 1'b1 : 1'b0) : // FG only write non-transparent
                                    1'b1;                                                 // BG always write
                if (rnd_scan_addr == 8'hFE) begin
                    // we're drawing the last pixel (we're writing to byte 255 next)
                    rnd_bg_fsm_state <= FSM_RETIRE;
                end else if (rnd_bg_cnt == 7) begin
                    // we've drawn the 8'th pixel of the tile hop to fsm_tile_top
                    rnd_bg_cnt       <= 0;
                    // drawing the next adjacent tile
                    rnd_bg_tile_x    <= rnd_bg_tile_x + 1'b1;
                    rnd_bg_fsm_state <= FSM_TILE_TOP;
                end
            end
            FSM_CLEAR: begin  // BG is disabled so just fill the scanline with default color
                rnd_scan_wr_en   <= 1'b1;
                rnd_scan_data_in <= rnd_bg_def_color;
                rnd_scan_addr    <= rnd_scan_addr + 1'b1;
                if (rnd_scan_addr == 8'hFE) begin
                    rnd_bg_fsm_state <= FSM_RETIRE;
                end
            end
            FSM_RETIRE: begin
                // move to the next FSM state
                rnd_active_fsm       <= {rnd_active_fsm[2:0], rnd_active_fsm[3]};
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
        end
    end
    endtask

    task rnd_spr_fsm;
    input active;
    localparam
        FSM_INIT        = 0,
        FSM_DRAW_SPRITE = 1,
        FSM_NEXT_SPRITE = 2,
        FSM_RETIRE      = 3;
    begin
        if (active) begin
            rnd_spr_cnt <= rnd_spr_cnt + 1'b1;
            case (rnd_spr_fsm_state)
            FSM_INIT: begin // fetch next OAM
                case (rnd_spr_cnt)
                0: begin // address first byte of OAM
                    if (~bit_bg_layer_spr_enable) begin
                        // SPRITE layer disabled
                        rnd_spr_fsm_state <= FSM_RETIRE;
                    end
                    rnd_spr_addr <= VRAM_ADDR_SPR_OAM + {rnd_spr_cur_sprite, 2'b00};
                end
                1: begin // address second OAM byte
                    rnd_spr_addr <= rnd_spr_addr + 1'b1;
                end
                2: begin // latch oam0 address third byte
                    rnd_spr_oam0 <= rnd_data_out;
                    rnd_spr_addr <= rnd_spr_addr + 1'b1;
                    // if disabled jump to next sprite
                    if (~rnd_data_out[7]) begin
                        rnd_spr_cnt <= 0;
                        rnd_spr_fsm_state <= FSM_NEXT_SPRITE;
                    end
                end
                3: begin // latch oam1 address fourth byte
                    rnd_spr_oam1 <= rnd_data_out;
                    rnd_spr_addr <= rnd_spr_addr + 1'b1;
                end
                4: begin // latch oam2
                    rnd_spr_oam2 <= rnd_data_out;
                end
                5: begin // latch oam3
                    rnd_spr_oam3      <= rnd_data_out;
                    rnd_spr_fsm_state <= FSM_DRAW_SPRITE;
                    rnd_spr_cnt       <= 0;
                end
                endcase
            end
            FSM_DRAW_SPRITE: begin
                // TODO: for now we're dropping the X[8]/Y[8] functionality...
                case (rnd_spr_cnt)
                0: begin // sort out does rnd_target_y intersect the sprite bounding box
                    if (rnd_target_y >= rnd_spr_oam2 && rnd_target_y < ({1'b0, rnd_spr_oam2} + bit_spr_dim)) begin
                        // inside the bounding box
                        rnd_spr_start_line <= bit_spr_flip_y ? 
                            (bit_spr_dim - (rnd_target_y - rnd_spr_oam2) - 1) :     // Y flipped
                            (rnd_target_y - rnd_spr_oam2);
                    end else begin
                        // outside bounding box
                        rnd_spr_fsm_state <= FSM_NEXT_SPRITE;
                    end
                    rnd_scan_addr <= rnd_spr_oam1 - 1'b1; // start write address                  
                end
                1: begin // at this point we have the start_line let's figure out the sprite pixel address
                    rnd_spr_addr <= VRAM_ADDR_SPR_ART +
                        {bit_spr_index, 6'b000000} + 
                        (bit_spr_size ? {rnd_spr_start_line, 4'b0000} : {rnd_spr_start_line, 3'b000}) +
                        (bit_spr_flip_x ? (bit_spr_dim - 1'b1) : 0);
                    rnd_spr_draw_cnt <= 0;
                end
                2: begin // waiting on first pixel data 
                    rnd_spr_addr <= bit_spr_flip_x ? (rnd_spr_addr - 1'b1) : (rnd_spr_addr + 1'b1);
                end
                3: begin // write data out
                    rnd_spr_draw_cnt <= rnd_spr_draw_cnt + 1'b1;
                    rnd_spr_addr     <= bit_spr_flip_x ? (rnd_spr_addr - 1'b1) : (rnd_spr_addr + 1'b1);
                    rnd_scan_addr    <= rnd_scan_addr + 1'b1;
                    rnd_scan_data_in <= rnd_data_out;
                    rnd_scan_wr_en   <= (rnd_data_out == TRANSPARENT_PIXEL) ? 1'b0 : 1'b1;
                    if (rnd_scan_addr == 8'hFE || rnd_spr_draw_cnt == (bit_spr_dim - 1'b1)) begin
                        // last pixel
                        rnd_spr_fsm_state <= FSM_NEXT_SPRITE;
                    end else begin
                        // stay in this state
                        rnd_spr_cnt       <= rnd_spr_cnt;
                    end
                end
                endcase
            end
            FSM_NEXT_SPRITE: begin // move to the next sprite
                rnd_spr_cur_sprite <= rnd_spr_cur_sprite + 1'b1;
                if (rnd_spr_cur_sprite == (MAX_SPRITES - 1)) begin
                    // we're done
                    rnd_spr_fsm_state <= FSM_RETIRE;
                end else begin
                    rnd_spr_fsm_state <= FSM_INIT;
                    rnd_spr_cnt       <= 0;
                end                    
            end
            FSM_RETIRE: begin
                rnd_active_fsm <= {rnd_active_fsm[2:0], rnd_active_fsm[3]};
                rnd_spr_addr       <= 16'h0000;
                rnd_spr_cur_sprite <= 0;
                rnd_spr_cnt        <= 0;
                rnd_spr_fsm_state  <= FSM_INIT;
                rnd_spr_oam0       <= 8'h00;
                rnd_spr_oam1       <= 8'h00;
                rnd_spr_oam2       <= 8'h00;
                rnd_spr_oam3       <= 8'h00;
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
        end
    end
    endtask

    task rnd_cur_fsm;
    input active;
    begin
        if (active) begin
            if (scan_line_strobe) begin
                rnd_active_fsm <= {rnd_active_fsm[2:0], rnd_active_fsm[3]};
            end
        end
        if (~rst_n) begin
            rnd_cur_addr <= 16'h0000;
        end
    end
    endtask
endmodule