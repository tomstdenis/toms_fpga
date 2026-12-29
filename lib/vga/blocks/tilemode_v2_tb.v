`timescale 1ns/1ps
`default_nettype none

module tilemode_tb;
    reg         clk;
    reg         rst_n;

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
        VRAM_ADDR_FG_TILE_ATTR    = 16'h2A00,       // base of FG attribute map 33x29 bytes long
        VRAM_ADDR_FG_TILE_ART     = 16'h0000,

        VRAM_ADDR_SPR_OAM         = 16'h2800,
        VRAM_ADDR_SPR_ART         = 16'h3000;

    initial begin
        rst_n = 1'b0;
        clk   = 1'b0;
        forever #10 clk = ~clk;
    end

    reg        cpu_wr_en;
    reg [15:0] cpu_addr;
    reg [7:0]  cpu_data_in;
    wire [7:0] cpu_data_out;
    wire       vga_h_sync;
    wire       vga_h_blank;
    wire       vga_v_sync;
    wire       vga_v_blank;
    wire       vga_active_video;
    wire [3:0] vga_r;
    wire [3:0] vga_g;
    wire [3:0] vga_b;
    tilemode #(.RGB_PASS_THRU(1)) dut(
        .vga_clk(clk), .cpu_clk(clk), .rst_n(rst_n),
        .cpu_wr_en(cpu_wr_en), .cpu_addr(cpu_addr), .cpu_data_in(cpu_data_in), .cpu_data_out(cpu_data_out),
        .h_sync(vga_h_sync), .h_blank(vga_h_blank), .v_sync(vga_v_sync), .v_blank(vga_v_blank),
        .active_video(vga_active_video), .vga_r(vga_r), .vga_g(vga_g), .vga_b(vga_b));

    // captured frame
    reg [7:0] frame_data[0:447][0:511];
    integer i, j;

    initial begin
        cpu_wr_en   = 0;
        cpu_addr    = 0;
        cpu_data_in = 0;

        // bring up test...
        clear_mem();
        reset_core();
        vram_poke(VRAM_ADDR_LAYER_CONTROL, 8'h07); //enable fg/bg/spr layer
        pattern_mem(VRAM_ADDR_BG_TILE_DATA, 32);  //set first row of tiles to tiles 0..31
        for (i = 0; i < (32*64); i = i + 64) begin
            memset(VRAM_ADDR_BG_TILE_ART + i, 64, (i / 64) + 1); // fill with solid colur
        end
        solid_tile(0, 33, 8'b111_000_00); // fill tile #33 solid bright red
        solid_tile(0, 34, 8'b000_111_00); // fill tile #33 solid bright red
        gradient_tile(0, 35);
        gradient_tile(0, 5);  // change one of the first row tiles into a gradient
        plot(0, 5, 5, 35);    // BG(5,5) = 35   // gradient
        plot(0, 6, 5, 35 + 64);    // BG(6,5) = 35   // gradient + x flip
        plot(0, 7, 5, 35 + 128);    // BG(7,5) = 35   // gradient + y flip
        plot(0, 8, 5, 35 + 64 + 128);    // BG(7,5) = 35   // gradient + x and y flip
        plot(0, 0, 27, 33);   // BG(0,27) = 33   // bottom left
        plot(0, 31, 27, 34);  // BG(31,27) = 34  // bottom right
        plot(0, 32, 27, 33);  // BG(31,28) = 33  // bottom right off screen
        plot(0, 0, 28, 34);  // BG(31,27) = 34  // bottom left off screen
        tile_fine_scroll(  0, 1, 4); // BG fine scroll X=1,Y=1
        tile_coarse_scroll(0, 1, 1); // BG coarse scroll X=1, Y=1

        // setup FG, create tile #1 which is a checker board of white and E3
        solid_tile(1, 0, 8'hE3);
        checker_tile(1, 1, 8'b000_100_00);

        // plot it (3,3) in the FG
        plot(1, 5, 5, 1);
//        plot_tile_attr(5, 5, 8'b0000_00_01); // 50/50
//        plot_tile_attr(5, 5, 8'b0000_0010); // sat_add
        plot_tile_attr(5, 5, 8'b000_000_11); // sat_sub

        tile_fine_scroll(  1, 1, 1); // FG fine scroll X=1,Y=1
        tile_coarse_scroll(1, 1, 1); // FG coarse scroll X=1, Y=1

        // setup sprites
//`define WORSE_CASE
`ifdef WORSE_CASE        
        //             enable, entry, sprno,   X,     Y, size, Xf, Yf
        for (i = 0; i < 64; i = i + 1) begin
            //             enable, entry,      sprno,   X,        Y, size, Xf, Yf
            sprite_set_oam(     1,     i[5:0],     1,   i[7:0], 100,    1,  0,  0);
        end
`else
        //             enable, entry, sprno,   X,     Y, size, Xf, Yf, comp, layer
        sprite_set_oam(     1,     0,     0,   100, 100,    0,  0,  0, 2'b00, 0);
        sprite_set_oam(     1,     1,     0,   108, 100,    0,  1,  0, 2'b01, 0);
        sprite_set_oam(     1,     2,     0,   116, 100,    0,  0,  1, 2'b10, 0);
        sprite_set_oam(     1,     3,     0,   124, 100,    0,  1,  1, 2'b11, 0);
        sprite_set_oam(     1,     4,     0,   252, 100,    0,  0,  0, 2'b00, 0);
        sprite_set_oam(     1,     5,     0,    -4,  -4,    0,  0,  0, 2'b00, 0);

        sprite_set_oam(     1,     6,     1,   100, 120,    1,  0,  0, 2'b00, 0);
        sprite_set_oam(     1,     7,     1,   116,  -7,    1,  1,  0, 2'b00, 0);
        sprite_set_oam(     1,     8,     1,    -8, 120,    1,  0,  1, 2'b00, 0);
        sprite_set_oam(     1,     9,     1,   252, 120,    1,  1,  1, 2'b00, 0);
`endif

        //              entry, size
        gradient_sprite(    0,    0); // 8x8 gradient 0..63
        gradient_sprite(    1,    1); // 16x16 gradient in bytes 64..319

        capture_frame();
        save_frame_ppm("reset.ppm");
        $finish;
    end

    integer line_cycles;
    reg     strobe_armed;
    reg     seen_cur_this_line;

    initial begin
        line_cycles        = 0;
        strobe_armed       = 1'b0;
        seen_cur_this_line = 1'b0;
    end

    always @(posedge dut.vga_clk) begin
        if (!dut.rst_n) begin
            line_cycles        <= 0;
            strobe_armed       <= 1'b0;
            seen_cur_this_line <= 1'b0;
        end else begin
            // 1. Arm on strobe (flag overrun if previous line never hit 4'b1000)
            if (dut.scan_line_strobe) begin
                if (strobe_armed && !seen_cur_this_line) begin
                    $display("[%0t] WARN: next scan_line_strobe before rnd_active_fsm==4'b1000 (cycles=%0d)",
                            $time, line_cycles);
                end
                strobe_armed       <= 1'b1;
                seen_cur_this_line <= 1'b0;
                line_cycles        <= 0;
            end else if (strobe_armed) begin
                // 2. Count vga_clk cycles after the strobe edge
                line_cycles <= line_cycles + 1;

                // 3. Latch only the end of render condition
                if (!seen_cur_this_line && (dut.rnd_in_layer2 == 1 && dut.rnd_active_fsm === 2'b10 && dut.rnd_spr_fsm_state == 3)) begin
                    seen_cur_this_line <= 1'b1;
                    $display("[%0t] strobe -> idle: %0d vga_clk cycles",
                            $time, line_cycles + 1);
                    if ((line_cycles + 1) > 2880) begin
                        $display("FAILED: Exceed 90% of max cycle spend!!!");
//                        $fatal;
                    end
                end
            end
        end
    end    

    task vram_poke;
    input [15:0] addr;
    input [7:0]  val;
    begin
        if (~addr[14]) dut.vram_lo[addr[13:0]] = val;
        else           dut.vram_hi[addr[11:0]] = val;
    end
    endtask

    function [7:0] vram_peek;
    input [15:0] addr;
    begin
        if (~addr[14]) vram_peek = dut.vram_lo[addr[13:0]];
        else           vram_peek = dut.vram_hi[addr[11:0]];
    end
    endfunction

    // clear the video mem to zero
    task clear_mem;
    integer i;
    begin
        for (i = 0; i < 20480; i++) vram_poke(i, 0);
        for (i = 0; i < 2048; i++)  dut.buf0[i] = 0;
        for (i = 0; i < 2048; i++)  dut.buf1[i] = 0;
    end
    endtask

    // fill a region with incrmenting bytes to compare on
    task pattern_mem;
    input [15:0] start_addr;
    input [8:0]  length;
    integer i;
    begin
        for (i = 0; i < length; i++) begin
            vram_poke(i + start_addr, i[7:0]);
        end
    end
    endtask

    // fill a tile with a gradient
    task gradient_tile;
    input layer;
    input [5:0] tileno;
    integer x, y;
    begin
        for (x = 0; x < 8; x = x + 1) begin
            for (y = 0; y < 8; y = y + 1) begin
                vram_poke((layer?VRAM_ADDR_FG_TILE_ART:VRAM_ADDR_BG_TILE_ART) + tileno * 64 + y * 8 + x, {x[2:0], y[2:0], 2'b0});
            end
        end
    end
    endtask

    // fill a tile with a checkerboard of transparency
    task checker_tile;
    input layer;
    input [5:0] tileno;
    input [7:0] color;
    integer x, y;
    begin
        for (x = 0; x < 8; x = x + 1) begin
            for (y = 0; y < 8; y = y + 1) begin
                if (((x|y)&1) == 1)  begin
                    vram_poke((layer?VRAM_ADDR_FG_TILE_ART:VRAM_ADDR_BG_TILE_ART) + tileno * 64 + y * 8 + x, 8'hE3);
                end else begin
                    vram_poke((layer?VRAM_ADDR_FG_TILE_ART:VRAM_ADDR_BG_TILE_ART) + tileno * 64 + y * 8 + x, color);
                end
            end
        end
    end
    endtask

    // fill a tile with a solid color
    task solid_tile;
    input layer;
    input [5:0] tileno;
    input [7:0] val;
    integer x, y;
    begin
        for (x = 0; x < 8; x = x + 1) begin
            for (y = 0; y < 8; y = y + 1) begin
                vram_poke((layer?VRAM_ADDR_FG_TILE_ART:VRAM_ADDR_BG_TILE_ART) + tileno * 64 + y * 8 + x, val);
            end
        end
    end
    endtask

    // fill a region with incrmenting bytes to compare on
    task memset;
    input [15:0] start_addr;
    input [8:0]  length;
    input [7:0]  val;
    integer i;
    begin
        for (i = 0; i < length; i++) begin
            vram_poke(i + start_addr, val);
        end
    end
    endtask

    // plot a tile 
    task plot;
    input layer; // 0 == bg
    input [5:0] x;
    input [5:0] y;
    input [7:0] tile;
    begin
        vram_poke((layer?VRAM_ADDR_FG_TILE_DATA:VRAM_ADDR_BG_TILE_DATA) + y * 33 + x, tile);
    end
    endtask

    // plot a tile attribute
    task plot_tile_attr;
    input [7:0] x;
    input [7:0] y;
    input [7:0] attr;
    begin
        vram_poke(VRAM_ADDR_FG_TILE_ATTR + y * 33 + x, attr);
    end
    endtask

    // tile fine scroll
    task tile_fine_scroll;
    input layer;
    input [2:0] x;
    input [2:0] y;
    begin
        vram_poke((layer?VRAM_ADDR_FG_FINE_SCROLL:VRAM_ADDR_BG_FINE_SCROLL), {2'b0, y, x});
    end
    endtask

    // tile coarse scroll
    task tile_coarse_scroll;
    input layer;
    input [4:0] x;
    input [4:0] y;
    begin
        vram_poke((layer?VRAM_ADDR_FG_TILE_OFF_X:VRAM_ADDR_BG_TILE_OFF_X), {3'b0, x});
        vram_poke((layer?VRAM_ADDR_FG_TILE_OFF_Y:VRAM_ADDR_BG_TILE_OFF_Y), {3'b0, y});
    end
    endtask

    // set an OAM
    task sprite_set_oam;
    input enable;
    input [5:0] entry;
    input [6:0] index;
    input [8:0] X;
    input [8:0] Y;
    input size;
    input X_flip;
    input Y_flip;
    input [1:0] comp;
    input layer;
    reg [15:0] addr;
    begin
        addr = VRAM_ADDR_SPR_OAM + (4 * entry);
        vram_poke(addr + 0, {enable, index});
        vram_poke(addr + 1, X);
        vram_poke(addr + 2, Y);
        vram_poke(addr + 3, {comp, layer, Y[8], X[8], Y_flip, X_flip, size});
    end
    endtask

    // fill a sprite with a gradient
    task gradient_sprite;
    input size;
    input [6:0] sprno;
    integer x, y, m;
    begin
        m = size ? 16 : 8;
        for (x = 0; x < m; x = x + 1) begin
            for (y = 0; y < m; y = y + 1) begin
                vram_poke(VRAM_ADDR_SPR_ART + sprno * 64 + y * m + x, (size) ? {x[3:1],y[3:1],2'b00} : {x[2:0], y[2:0], 2'b0});
            end
        end
    end
    endtask


    // capture a frame
    task capture_frame;
    integer x, y;
    begin
        // out of reset we need to wait 1 frame ...
        while (dut.vga_y != 448) @(posedge clk);

        // now start capturing at the start of the next frame
        x = 0;
        y = 0;
        while (y < 448) begin
            // wait for target pixel
            while (!(dut.vga_x == x && dut.vga_y == y)) @(posedge clk);
            frame_data[y][x] = {dut.vga_r[2:0], dut.vga_g[2:0], dut.vga_b[1:0]};
            x = x + 1;
            if (x == 512) begin
                x = 0;
                y = y + 1;
            end
        end
    end
    endtask

    // reset core
    task reset_core;
    begin
        @(negedge clk);
        rst_n = 1'b0;
        repeat(2) @(posedge clk);
        @(negedge clk);
        rst_n = 1'b1;
    end
    endtask

    // save a ppm image
    task save_frame_ppm;
    input [8*128-1:0] filename;
    integer fd;
    integer x, y;
    reg [7:0] pix;
    reg [7:0] r8, g8, b8;
    begin
        fd = $fopen(filename, "wb");
        if (fd == 0) begin
            $display("ERROR: failed to open PPM file");
            disable save_frame_ppm;
        end

        // P6 binary PPM header: 512x448, 8-bit channels
        $fwrite(fd, "P6\n512 448\n255\n");

        for (y = 0; y < 448; y = y + 1) begin
            for (x = 0; x < 512; x = x + 1) begin
                pix = frame_data[y][x];
                // Expand RGB332 -> 8-bit per channel with MSB replication
                r8 = {pix[7:5], pix[7:5], pix[7:6]};
                g8 = {pix[4:2], pix[4:2], pix[4:3]};
                b8 = {pix[1:0], pix[1:0], pix[1:0], pix[1:0]};
                $fwrite(fd, "%c%c%c", r8, g8, b8);
            end
        end
        $fclose(fd);
        $display("Saved PPM frame");
    end
    endtask


endmodule
`include "tilemode_v2.v"