/* Parallel to serial-serial driver
   
   Uses three pins, SH/LD, SER_IN, and CLK.  Supports both CD4021 and '165 devices
with a LATCH_POL polarity parameter (1'b1 for CD4021s and 1'b0 for '165 devices).

   You raise 'start' for one cycle and then it clocks out BITS data and raises 'done'
for one cycle.

   The CLKDIV parameter says how many 'clk' cycles per half cycle of the output timing,
e.g., p_clk will be low for CLKDIV+1 cycles then high for CLKDIV+1 cycles, etc.
*/

`default_nettype none

module p2s #(
    parameter LATCH_POL=1'b1,             // value that causes the SH/LD pin to latch data
    parameter BITS=8,                     // how many bits to sample useful if you chain them
    parameter CLKDIV=25                   // how many clocks per half cycle
) (
    input wire clk,
    input wire rst_n,

    // signalling
    input wire start,                     // start a read
    output reg done,                      // high for one cycle when done
    output reg [BITS-1:0] data_out,       // sampled output

    input wire ser_in,                    // SER_IN pin
    output reg p_clk,                     // CLK pin
    output reg p_shld                     // SH/LD pin
);

    // timer 
    localparam
        CLKBITS = $clog2(CLKDIV);

    reg [CLKBITS-1:0] timer;
    always @(posedge clk) begin
        timer <= timer - 1'b1;
        if (timer == 0) begin
            timer <= CLKDIV;
        end

        if (~rst_n) begin
            timer <= CLKDIV;
        end
    end

    // logic
    localparam
        BITSBITS = $clog2(BITS);
    
    reg [1:0] ser_in_l;
    reg busy;
    reg start_q;
    reg [BITSBITS-1:0] bitsleft;

    always @(posedge clk) begin
        done     <= 1'b0;                   // reset the done flag every cycle
        ser_in_l <= {ser_in_l[0], ser_in};  // 2FF sync the serial input pin

        if (start) begin                    // 'start' only has to be high for 1 cycle
            start_q <= 1'b1;
        end
        // only proceed on timer event
        if (timer == 0) begin
            p_shld <= ~LATCH_POL;           // ensure the latch is only enable for a half period.

            if (~busy & start_q) begin
                p_shld   <= LATCH_POL;      // latch
                busy     <= 1'b1;
                start_q  <= 1'b0;
            end else if (busy) begin
                if (p_shld ^ LATCH_POL) begin   // only operate when SH/LD is in SH for a half cycle or more
                    p_clk    <= ~p_clk;
                    if (p_clk) begin            // shift data in when the clock is high going low
                        data_out <= {data_out[BITS-2:0], ser_in_l[1] };
                        bitsleft <= bitsleft - 1'b1;
                        if (bitsleft == 0) begin
                            done  <= 1'b1;      // signal done
                            busy  <= 1'b0;
                            p_clk <= 1'b0;      // ensure clock is low
                        end
                    end
                end else begin
                    // the first bit is available immediately however so we sample that in
                    data_out <= {{(BITS-1){1'b0}}, ser_in_l[1]};
                    bitsleft <= BITS - 2;
                end
            end
        end

        if (~rst_n) begin
            busy     <= 1'b0;
            bitsleft <= 0;
            done     <= 1'b0;
            start_q  <= 1'b0;
            data_out <= 0;
            p_clk    <= 1'b0;
            p_shld   <= ~LATCH_POL;
        end
    end

endmodule