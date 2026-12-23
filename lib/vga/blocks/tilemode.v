/* Tilemode Engine

Overview: 8x8 tile + 8x8/16x16 sprite render on a 256x224 surface with pixel doubling
to fill most of a 640x480 VGA scanout.

Specs:
    - 33x29 tile scrollable background (1 byte per tile)
        - tile byte: [5:0] = index, [6] = X flip, [7] = Y flip
    - 32x28 tile fixed position foreground 
        - tile byte: [5:0] = index, [6] = X flip, [7] = Y flip
    - 16 HW sprite slots supporting both 8x8 and 16x16 tiles
        - sprite bytes
            byte 0: [5:0] = index, [6] = X flip, [7] = Y flip
            byte 1: [7:0] = X position (0..255)
            byte 2: [7:0] = Y position (0..223)
            byte 3: [0] = enable, [1] = 8x8 (0) / 16x16 (1), [7:2] = reserved
    - 16 KB of VRAM
        - 0x0000..0x0FFF = fg tile art (64, 8x8 images row major linear scan)
        - 0x1000..0x1FFF = bg tile art (64, 8x8 images)
        - 0x2000..0x2FFF = sprite art (upto 64 8x8 sprites, min: 16, 16x16 sprites)
            - Sprite data is stored in 64 byte chunks where a 16x16 sprite consumes
              four contiugous chunks.  16x16 sprites can start at any 64 byte alignment
        - 0x3000..0x3FFF = fg tile data (33*29 bytes), bg tile data (32*28 bytes), sprite OAMs (16*4 bytes)
            - 0x3000..0x33BC - fg tile data in row major order
            - 0x33BD..0x33FF - [FREE]
            - 0x3400..0x377F - bg tile data
            - 0x3780..0x37FF - [FREE]
            - 0x3800..0x383F - sprite OAM data (16 sprites x 4 bytes each)
            - 0x3840..0x38FF - [FREE]
            - 0x3900         - tile control byte
                - [0] - enable bg (1) / disable bg (0)
                - [1] - enable sprites (1) / disable sprites (0)
                - [2] - enable fg (1) / disable fg (0)
            - 0x3901         - BG scroll
                - [2:0] - X scroll
                - [5:3] - Y scroll
                - [7:6] - unused
            - 0x3902..0x3FFF - [FREE] for other uses
    - 2KB scanout buffer
        - 0x0000..0x00FF - buffer 0
        - 0x0100..0x01FF - buffer 1
        - 0x0200..0x07FF - [FREE] for use by renderer
    - art data is in RGB332 format no palette
        - [7:5] - red
        - [4:2] - green
        - [1:0] - blue
    - "row major" order means the first row, then the next
        - e.g. for a 8x8 sprite bytes 0..7 are the first row, bytes 8..15 are the second row
        - same for tile maps, e.g. bytes 0..32 are the first fg row, bytes 33..65 are the second row
        - sprites can be mixed 8x8/16x16.  A 8x8 sprite occupies "the next" 64 bytes and
          16x16 sprites occupy "the next" 256 bytes.  The bits [5:0] of byte 0 of the OAM
          is used as the upper 6 bits of the address so sprites start at {oam_byte0[5:0], 6'd0}
          in the sprite region of VRAM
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
    - Render always draws using painters algo the BG, sprites, then FG (all if enabled)
        - BG layer (if enabled):
            - Only 32x28 8x8 tiles are being drawn but because it allows scrolling
              the tilemap is in 33x29 format.
            - Drawn using X/Y scrolling from a 33x29 map
            - Always draws (0xE3's are written)
        - Sprites (if enabled):
            - Drawn from sprite 0 to 15, higher numbered sprites will overwrite lower numbed
              sprites
            - OAM read before reading art data
            - 0xE3 valued pixels are transparent
        - FG layer (if enabled):
            - Draws a 32x28 8x8 tile map with no scrolling, over top of BG and sprites
            - 0xE3 valued pixels are transparent

Implementation:
    - VRAM is DP but one port is used by the CPU side so we can only read OR write from VRAM
    - scanout buffer is DP but one port is used by the VGA scanout so same deal
    - For timing closure we'll use registered BRAMs (1 cycle added latency)
    - We have 1600 cycles to prepare the next buffer (rough notes for cycle budgeting)
        - For the love of all that is synchronous, recall you're drawing the NEXT
          line, e.g. (vga_y/2)+1 not (vga_y/2)
        - BG rendering (this is the logic for non-scrolling, update for scrolling later))
            - 32 times
                - 1 cycle, set tile data address
                - 1 cycle, wait
                - 1 cycle, Read tile data (flip/index), address first pixel of art data
                - 1 cycle, wait, increment art address
                - 8 times
                    - 1 cycle, Read art data, increment art address, issue write to scanout buffer                    
            - 32 * (1+1+1+1+8*(1))  = 384 cycles
            - To handle scrolling it's better to think of this as a "for 256 pixels" job
              where each tile art boundary you jump to reading the next art tile data
        - SPRITE rendering (this assumes they're all drawn for max cycle spend)
            - 16 times
                - 1 cycle, set OAM byte 1 address
                - 1 cycle, wait and increment OAM address
                - 1 cycle, read oam byte 0, increment OAM address
                - 1 cycle, read oam byte 1, increment OAM address
                - 1 cycle, read oam byte 2, set address of first art pixel
                - 1 cycle, read oam byte 3, increment address to 2nd art pixel
                - 8 or 16 times (depending on if this is 8x8 or 16x16)
                    - 1 cycle, read art pixel, write pixel (if not transparent), inc addresses
            - 16 * (6+(8,16)*1) = 224 or 352 cycles (224 min, 352 max)
        - FG rendering
            - Similar to BG except no scrolling and we support transparent pixels
            - Expect to take around 384 cycles
        - Total expected cycle spend: around 384 + 352 + 384 = ~1120,
          leaving about 480 cycles to spare
        - Most likely I will implement this as three FSMs that hand off to each other
            - All in the same block since they will drive the same VRAM/scanout ports
            - FSM 0: BG tiles, waits for scanout to strobe it switched buffers
            - FSM 1: Sprite rendering
            - FSM 2: FG tiles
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
    parameter V_VISIBLE    = 400,
    parameter V_VISIBLE_S  = 480,
    parameter V_FRONT      = 7,
    parameter V_SYNC       = 2,
    parameter V_BACK       = 33,
    parameter V_TOTAL      = 525,

    // symbol size
    parameter SYMBOL_BITS   = 8                                     // how many bits per text char
)
(
	input wire		                 clk,							// Pixel clock
	input wire		                 rst_n,							// active low reset

    input wire                       x_dbl,							// 0 == 8 pixel wide font, 1 == 16 px wide
    input wire                       y_dbl,                         // 0 == 8 px tall font, 1 == 16 px tall

// Memory
	output reg [11:0]                rd_addr,		                // read address, assumes data is available with 1 wait state
	input wire [SYMBOL_BITS-1:0]     rd_data,						// read data

// VGA
    output reg                       h_sync,
    output reg                       h_blank,
    output reg                       v_sync,
    output reg                       v_blank,
    output reg                       active_video,
    output reg [3:0]                 vga_r,
    output reg [3:0]                 vga_g,
    output reg [3:0]                 vga_b
);

// VGA signalling
    reg  [$clog2(V_TOTAL):0] vga_x;								// Pixel X coordinate
    reg  [$clog2(H_TOTAL):0] vga_y;								// Pixel Y coordinate
	
// VGA timing generator    
    always @(*) begin
        // Active video flag (high when inside the 640x480 area)
        active_video = (vga_x < H_VISIBLE) && (vga_y < V_VISIBLE_S);

        // Horizontal Sync (Active Low for 640x480)
        h_sync       = ~((vga_x >= (H_VISIBLE + H_FRONT)) && (vga_x < (H_VISIBLE + H_FRONT + H_SYNC)));
        h_blank      = (vga_x >= H_VISIBLE) ? 1'b1 : 1'b0;

        // Vertical Sync (Active Low for 640x480)
        v_sync       = ~((vga_y >= (V_VISIBLE_S + V_FRONT)) && (vga_y < (V_VISIBLE_S + V_FRONT + V_SYNC)));
        v_blank      = (vga_y >= V_VISIBLE_S) ? 1'b1 : 1'b0;
    end
endmodule