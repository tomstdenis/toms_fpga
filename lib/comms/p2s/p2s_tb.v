/* verilator lint_off WIDTHEXPAND */
/* verilator lint_off WIDTHTRUNC */
`timescale 1ns/1ps

module p2s_tb();
	reg clk;
    reg clk10;
	reg rst_n;

    localparam real CLK_PERIOD      = 20.0;                  // 50 MHz (20 ns)
    localparam real CLK10_PERIOD    = CLK_PERIOD / 10.0;     // 500 MHz (2 ns)
    localparam real CLK10_PHASE_NS  = 0.35;                  // Initial offset in ns

    initial begin
        clk = 1'b0;
        forever #(CLK_PERIOD / 2.0) clk = ~clk;
    end

    initial begin
        clk10 = 1'b0;
        #(CLK10_PHASE_NS);
        forever #(CLK10_PERIOD / 2.0) clk10 = ~clk10;
    end

    // --- Test Logic ---
	reg test_done = 0;
	reg test_fail = 0;
    
	initial begin
        // Waveform setup
        $dumpfile("p2s_tb.vcd");
        $dumpvars(0, p2s_tb);

		rst_n = 0;
		while(test_done == 0) @(posedge clk);
		if (test_fail) begin
			$display("Test failed\n");
			$fatal;
		end
        $finish;
	end

    // P2S Driver
    reg        p2s_start;
    wire       p2s_done;
    wire [7:0] p2s_data_out;
    wire       p2s_p_clk;
    wire       p2s_p_shld;

    wire       p2s_dev_q8;
    wire       p2s_dev_q7;
    wire       p2s_dev_q6;

    p2s #(
        .CLKDIV(4)
    ) p2s_dut (
        .clk(clk), .rst_n(rst_n),
        .start(p2s_start), .done(p2s_done), .data_out(p2s_data_out),
        .ser_in(p2s_dev_q8), .p_clk(p2s_p_clk), .p_shld(p2s_p_shld)
    );

    // P2S device (always latches the value 8'h4A)
    p2s_dev p2s_dev_dut (
        .clk(clk10), .rst_n(rst_n),
        .data_out(8'h4A), 
        .q8(p2s_dev_q8), .q7(p2s_dev_q7), .q6(p2s_dev_q6),
        .ser_in(1'b0), .p_clk(p2s_p_clk), .shld(p2s_p_shld)
    );

    reg first;
    always @(posedge clk) begin
        p2s_start <= 1'b0;
        if (first) begin
            p2s_start <= 1'b1;
            first     <= 1'b0;
        end

        if (p2s_done) begin
            test_done <= 1;
            if (p2s_data_out != 8'h4A) begin
                test_fail <= 1;
            end
        end

        if (~rst_n) begin
            p2s_start <= 1'b0;
            first     <= 1'b1;
            rst_n     <= 1'b1;
        end
    end
endmodule
`include "p2s.v"
`include "p2s_dev.v"