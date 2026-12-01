`timescale 1ns/1ps
`default_nettype none

module nanosram_wide #(
    parameter PSRAM_TILES=4,                // how many PSRAMs wide are we
    parameter SRAM_ADDR_WIDTH=24,           // Address width
    parameter DUMMY_BYTES=3,                // number of dummy cycles on a fast read
    parameter PSRAM=0,                      // switch between PSRAM and SRAM
    parameter FREQ=81,                      // frequency of core in MHz used for PSRAM timing
    parameter WAKEUP_DELAY_US=50,           // wakeup delay in uSec
    parameter HANGUP_DELAY_NS=50            // hangup time between commands in nSec
)(
    input wire clk,
    input wire rst_n,
    
    // command 
    input wire [SRAM_ADDR_WIDTH-1:0] addr,     // address to access in SRAM
    input wire [8*PSRAM_TILES-1:0]   data_in,  // byte to write to SRAM
    input wire [PSRAM_TILES-1:0]     wr_en,    // write enable control (cannot be swapped during a transaction)
    output wire [8*PSRAM_TILES-1:0]  data_out, // byte read from SRAM
    
    // control
    input wire  start_trans,                   // start a transaction (hold high during the entire transmission)
    output wire busy,					       // busy sending/receiving 
    output wire idle,						   // we're in the idle state waiting to start_trans
    output wire ready,						   // we're done sending the command you should respond to strobes now
    output wire read_strobe,				   // high when you can read data_out (lasts one cycle)
    output wire write_strobe,				   // high when you should either send a new data_in or take start_trans low to stop further writes

    // I/O
    input wire [4*PSRAM_TILES-1:0]  sio_din,   // QPI data in
    output wire [4*PSRAM_TILES-1:0] sio_dout,  // QPI data out
    output wire [PSRAM_TILES-1:0]   sio_en,    // QPI output enable (1 == output, 0 == input
    output wire [PSRAM_TILES-1:0]   cs_pin,    // active low CS pin
    output wire [PSRAM_TILES-1:0]   sck_pin    // SPI clock
);

    genvar i;

    wire anywrite = |wr_en;
    wire [PSRAM_TILES-1:0] t_busy;
    wire [PSRAM_TILES-1:0] t_idle;
    wire [PSRAM_TILES-1:0] t_ready;
    wire [PSRAM_TILES-1:0] t_read_strobe;
    wire [PSRAM_TILES-1:0] t_write_strobe;

    assign busy         = |t_busy;
    assign idle         = |t_idle & ~busy;
    assign ready        = |t_ready;
    assign read_strobe  = |t_read_strobe;
    assign write_strobe = |t_write_strobe; 

    generate
        for (i = 0; i < PSRAM_TILES; i++) begin : PSRAM_TILES
            nanosram #(
                .SRAM_ADDR_WIDTH(SRAM_ADDR_WIDTH),
                .DUMMY_BYTES(DUMMY_BYTES),
                .PSRAM(PSRAM),
                .FREQ(FREQ),
                .WAKEUP_DELAY_US(WAKEUP_DELAY_US),
                .HANGUP_DELAY_NS(HANGUP_DELAY_NS)
            ) psram (
                .clk(clk), .rst_n(rst_n),
                .addr(addr), .data_in(data_in[8*i +: 8]), .wr_en(wr_en[i]), .data_out(data_out[8*i +: 8]),

                .start_trans((start_trans && (!anywrite || wr_en[i])) ? 1'b1 : 1'b0), .busy(t_busy[i]), .idle(t_idle[i]),
                .ready(t_ready[i]), .read_strobe(t_read_strobe[i]), .write_strobe(t_write_strobe[i]),

                .sio_din(sio_din[4*i +: 4]), .sio_dout(sio_dout[4*i +: 4]), .sio_en(sio_en[i]), .cs_pin(cs_pin[i]),
                .sck_pin(sck_pin[i])
            );
        end
    endgenerate
endmodule
`include "nanosram.v"