/* All-in-One text driver thingy */
`timescale 1ns/1ps
`default_nettype none

module textmode #(
    parameter X_FETCH_DELAY = 2,                                    // when to fetch next symbol 1==comb, 2+ == sync
    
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

    parameter CLK_REG      = 1'b1,                                  // 1 == 25MHz clock, 0 == 50MHz clock
    parameter SYMBOL_BITS  = 8                                      // how many bits per text char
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
    reg [11:0] row_start;
    reg        phase;

// VGA signalling
    reg  [$clog2(H_TOTAL):0]  x;								// Pixel X coordinate
    reg  [$clog2(V_TOTAL):0]  y;								// Pixel Y coordinate
	
// symbol for font driver
	reg  [SYMBOL_BITS-1:0]    symbol;							// symbol to feed font rom

// VGA timing generator    
    always @(*) begin
        // Active video flag (high when inside the 640x480 area)
        active_video = (x < H_VISIBLE) && (y < V_VISIBLE_S);

        // Horizontal Sync (Active Low for 640x480)
        h_sync       = ~((x >= (H_VISIBLE + H_FRONT)) && (x < (H_VISIBLE + H_FRONT + H_SYNC)));
        h_blank      = (x >= H_VISIBLE) ? 1'b1 : 1'b0;

        // Vertical Sync (Active Low for 640x480)
        v_sync       = ~((y >= (V_VISIBLE_S + V_FRONT)) && (y < (V_VISIBLE_S + V_FRONT + V_SYNC)));
        v_blank      = (y >= V_VISIBLE_S) ? 1'b1 : 1'b0;
    end

    always @(posedge clk) begin
        phase <= ~phase;
        if (CLK_REG || ~phase) begin
            // X and Y Counter Logic
            x <= x + 1'b1;
            if (x == (H_TOTAL - 1)) begin
                x <= 0;
                y <= y + 1'b1;
                if (y == (V_TOTAL - 1)) begin
                    y <= 0;
                end
            end
        end

        if (~rst_n) begin
            x      <= 0;
            y      <= 0;
            phase  <= 1'b0;
        end
    end

// Symbol generator
    
	always @(posedge clk) begin
        if (y < V_VISIBLE && x < (H_VISIBLE - X_FETCH_DELAY)) begin
            // need to set next address
            // 8px:   every 8 - 2 * X_FETCH_DELAY
            // 16px:  every 16 - 2 * X_FETCH_DELAY
            if ((~x_dbl && x[2:0] == (8-X_FETCH_DELAY-X_FETCH_DELAY)) ||
                (x_dbl && x[3:0] == (16-X_FETCH_DELAY-X_FETCH_DELAY))) begin // set address before next 8px 
                rd_addr <= rd_addr + (CLK_REG == 1'b1 ? 1'b1 : phase);
            end
            // Latch symbol at the last column of font
            // we do this X_FETCH_DELAY ahead of the next symbol
            if ((~x_dbl && x[2:0] == (8-X_FETCH_DELAY)) ||
                (x_dbl && x[3:0] == (16-X_FETCH_DELAY))) begin
                if (CLK_REG == 1'b1 || ~phase) begin
                    symbol <= rd_data;
                end
            end
        end else begin
            // we're either just entering HBLANK or VBLANK
            if (x < (H_TOTAL-2-X_FETCH_DELAY)) begin
                symbol <= 16'h0020;
            end else if (x == (H_TOTAL-2-X_FETCH_DELAY)) begin
                // set the next address for the next scanline which is either
                // another line of the same text char row or the first row of the next row of text...
                if (y >= (V_VISIBLE-1)) begin
                    rd_addr   <= 0;                                       // we're beyond the last row so start at 0
                    row_start <= 0;
                end else begin
                    if ((~y_dbl && y[2:0] == 7) ||
                        (y_dbl && y[3:0] == 15)) begin                    // next row of chars
                        row_start <= rd_addr;
                    end else begin
                        rd_addr   <= row_start;                           // restart th current row
                    end
                end
            end else if (x == (H_TOTAL-X_FETCH_DELAY)) begin
                if (y < (V_VISIBLE-1) || y == (V_TOTAL-1)) begin      // either we're in the first TEXTROWS OR the last line preparing for row 0
                    symbol <= rd_data;
                end else begin
                    symbol <= 16'h0020; // SPC
                end
            end
        end

        if (~rst_n) begin
            rd_addr   <= 0;
            row_start <= 0;
            symbol    <= 0;
        end
	end

// pixel generator
    // Font ROM
    reg [7:0]  font_dout;                           // font lookup
    reg [10:0] vga_y_p1;                            // y value we use for NEXT lookup (we factor in x being at the end of the line)
    reg [10:0] font_ad;                             // computed address based on which symbol and which y row 
    reg [7:0]  font_rom[0:2047];                    // font rom data
    reg        text_out;                            // the current pixel being drawn lensed through the current symbol through the font through vga_active                                        

    always @(posedge clk) begin
        font_dout <= font_rom[font_ad];
    end

    always @(*) begin
        // generate the address for the font lookup
        font_ad  = 0;
        vga_y_p1 = (y + (x == 799 ? 1'b1 : 1'b0));
        case (y_dbl)
            0: font_ad  = {symbol[7:0], vga_y_p1[2:0]};
            1: font_ad  = {symbol[7:0], vga_y_p1[3:1]};
        endcase

        // generate the pixel data
        text_out = 0;
        case (x_dbl)
            0: text_out = font_dout[7 - x[2:0]];
            1: text_out = font_dout[7 - x[3:1]];
        endcase
    end

    // font from lib/vga/blocks/
    `include "vga/blocks/fontrom.vh"

    reg [7:0] symbol_delay;

    // we delay the attributes by 1 cycle to sync up with the output of the font rom
    // basically we load symbol[15:0] but the font data doesn't appear until later
    always @(posedge clk) begin
        symbol_delay <= symbol[SYMBOL_BITS-1:SYMBOL_BITS-8]; // only used for colour modes though
    end

    reg [3:0] attr;
	always @(*) begin
        // default to blank (needed when in blanking regions)
		vga_r   = 0;
		vga_g   = 0;
		vga_b   = 0;
		
		if (active_video) begin
            if (SYMBOL_BITS == 8) begin
                // mono: draw in green text
                vga_g = text_out ? 4'b1111 : 4'b0000;
            end else begin
                // IRGB/IRGB (fg/bg) mode
                attr  = text_out ? symbol_delay[7:4] : symbol_delay[3:0];
                vga_r = {attr[2] & attr[3], {3{attr[2]}}};
                vga_g = {attr[1] & attr[3], {3{attr[1]}}};
                vga_b = {attr[0] & attr[3], {3{attr[0]}}};
            end
        end
	end
endmodule
