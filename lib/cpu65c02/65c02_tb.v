`default_nettype none
`timescale 1ns/1ps

module cpu65c02_tb;
    reg         clk;
    reg         rst_n;
    reg         nmi_n;
    reg         irq_n;

    wire [15:0] bus_addr;
    wire [7:0]  bus_din;   // data driven out by CPU (writes)
    wire [7:0]  bus_dout;  // data driven into CPU (reads)
    wire        bus_wr_en;
    wire        bus_oe;

    // 64 KB flat memory
    reg [7:0] mem [0:65535];

    // Async read, sync write (matches your live-bus <10 MHz assumption)
    assign bus_dout = bus_oe ? mem[bus_addr] : 8'hFF;

    always @(posedge clk) begin
        if (bus_wr_en) begin
            mem[bus_addr] <= bus_din;
        end
    end

    // DUT
    cpu_65c02 dut (
        .clk       (clk),
        .rst_n     (rst_n),
        .nmi_n     (nmi_n),
        .irq_n     (irq_n),
        .bus_addr  (bus_addr),
        .bus_din   (bus_din),
        .bus_dout  (bus_dout),
        .bus_wr_en (bus_wr_en),
        .bus_oe    (bus_oe)
    );

    // Clock: 100 ns period (10 MHz)
    initial begin
        clk = 1'b0;
        forever #50 clk = ~clk;
    end

    integer i;
    integer fails;

    // Wait `cycles` posedges, let NBAs settle (#1), then compare with !==
    // Pass 8'hxx / 16'hxxxx for any register you don't care about.
    task check_state;
        input integer cycles;
        input [15:0]  exp_pc;
        input [7:0]   exp_sp;
        input [7:0]   exp_a;
        input [7:0]   exp_x;
        input [7:0]   exp_y;
        input [7:0]   exp_sr;
        begin
            repeat (cycles) @(posedge clk);
            #1;
            if (dut.cpu_PC !== exp_pc) begin
                $display("FAIL @%0t PC: got %04h exp %04h", $time, dut.cpu_PC, exp_pc);
                fails = fails + 1;
            end
            if (dut.cpu_SP !== exp_sp) begin
                $display("FAIL @%0t SP: got %02h exp %02h", $time, dut.cpu_SP, exp_sp);
                fails = fails + 1;
            end
            if (dut.cpu_A !== exp_a) begin
                $display("FAIL @%0t A:  got %02h exp %02h", $time, dut.cpu_A, exp_a);
                fails = fails + 1;
            end
            if (dut.cpu_X !== exp_x) begin
                $display("FAIL @%0t X:  got %02h exp %02h", $time, dut.cpu_X, exp_x);
                fails = fails + 1;
            end
            if (dut.cpu_Y !== exp_y) begin
                $display("FAIL @%0t Y:  got %02h exp %02h", $time, dut.cpu_Y, exp_y);
                fails = fails + 1;
            end
            if (dut.cpu_SR !== exp_sr) begin
                $display("FAIL @%0t SR: got %02h exp %02h", $time, dut.cpu_SR, exp_sr);
                fails = fails + 1;
            end
        end
    endtask

    initial begin
        fails = 0;
        nmi_n = 1'b1;
        irq_n = 1'b1;
        rst_n = 1'b0;

        // Clear memory to NOP (EA) or 00
        for (i = 0; i < 65536; i = i + 1) begin
            mem[i] = 8'hEA;
        end

        // Reset vector -> $1234
        mem[16'hFFFC] = 8'h34;
        mem[16'hFFFD] = 8'h12;

        // Hold reset for 2 cycles, then release on negedge so tick 1 is clean
        repeat (2) @(posedge clk);
        @(negedge clk);
        rst_n = 1'b1;

        // Test 1: RESET fake-JMP sequence
        // Tick 1: bus_cycle == 1 reads $FFFC (0x34), sets bus_addr <= $FFFD, rhs_done <= 1
        // Tick 2: bus_cycle == 2 reads $FFFD (0x12), retires JMP -> PC = $1234, bus_addr = $1234, bus_cycle = 0
        $display("Running Test 1: RESET vector -> $1234");
        check_state(
            2,
            16'h1234,     // exp_pc
            8'hFF,        // exp_sp
            8'hxx,        // exp_a (don't care)
            8'hxx,        // exp_x (don't care)
            8'hxx,        // exp_y (don't care)
            8'bxxxx_1xxx  // exp_sr (only check D=1 for now)
        );

        if (bus_addr !== 16'h1234 || dut.bus_cycle !== 3'd0) begin
            $display("FAIL @%0t post-RST bus: addr=%04h cycle=%0d", $time, bus_addr, dut.bus_cycle);
            fails = fails + 1;
        end

        if (fails == 0) begin
            $display("PASS: all checks passed.");
        end else begin
            $display("DONE: %0d failure(s).", fails);
        end

        $finish;
    end
endmodule
`include "65c02.v"