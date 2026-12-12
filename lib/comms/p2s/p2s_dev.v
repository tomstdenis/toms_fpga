/* Parallel to serial-serial device

*/

`default_nettype none

module p2s_dev #(
    parameter LATCH_POL=1'b1,             // value that causes the SH/LD pin to latch data
    parameter BITS=8                      // how many bits to sample useful if you chain them
) (
    input wire clk,
    input wire rst_n,

    // signalling
    input wire [BITS-1:0] data_out,       // sampled output
    output reg q8,                        // Q8 pin
    output reg q7,                        // Q7 pin
    output reg q6,                        // Q6 pin
    input wire ser_in,                    // SER_IN pin
    input wire p_clk,                     // CLK pin
    input wire shld                       // SH/LD pin
);

    reg [BITS-1:0] data;
    reg [2:0] p_clk_l;
    reg [2:0] shld_l;
    reg [1:0] ser_in_l;

    always @(*) begin
        q8 = data[0];
        q7 = data[1];
        q6 = data[2];
    end

    always @(posedge clk) begin
        p_clk_l  <= {p_clk_l[1:0], p_clk};
        shld_l   <= {shld_l[1:0], shld};
        ser_in_l <= {ser_in_l[0], ser_in };

        if (~p_clk_l[2] & p_clk_l[1]) begin // posedge of clock
            data <= {data[BITS-2:0], ser_in_l[1]};
        end

        if (shld_l[2] == ~LATCH_POL && shld_l[1] == LATCH_POL) begin // edge of latch
            data <= data_out;
        end

        if (~rst_n) begin
            p_clk_l  <= 0;
            shld_l   <= 0;
            ser_in_l <= 0;
            data     <= 0;
        end
    end
endmodule