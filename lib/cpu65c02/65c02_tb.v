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
        input [7:0]   test_A;   // test condition A regs
        input [7:0]   test_X;   // test condition X regs
        input [7:0]   test_Y;   // test condition Y regs
        input [7:0]   test_SP;  // test condition SP regs
        input [7:0]   test_SR;  // test condition SR regs
        input [15:0]  exp_pc;
        input [7:0]   exp_sp;
        input [7:0]   exp_a;
        input [7:0]   exp_x;
        input [7:0]   exp_y;
        input [7:0]   exp_sr;
        begin
            // Hold reset for 2 cycles, then release on negedge so tick 1 is clean
            rst_n = 1'b0;
            repeat (2) @(posedge clk);
            @(negedge clk);
            rst_n = 1'b1;
            repeat (2) @(posedge clk);
            if (cycles) begin
                if (test_A !== 8'hxx)  dut.cpu_A  = test_A;
                if (test_X !== 8'hxx)  dut.cpu_X  = test_X;
                if (test_Y !== 8'hxx)  dut.cpu_Y  = test_Y;
                if (test_SP !== 8'hxx) dut.cpu_SP = test_SP;
                if (test_SR !== 8'hxx) dut.cpu_SR = test_SR;
            end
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
                $display("FAIL @%0t SR: got %02b exp %02b", $time, dut.cpu_SR, exp_sr);
                fails = fails + 1;
            end
        end
    endtask

    initial begin
        $dumpfile("65c02.vcd");
        $dumpvars(0, cpu65c02_tb);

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

        // Test 1: RESET fake-JMP sequence
        // Tick 1: bus_cycle == 1 reads $FFFC (0x34), sets bus_addr <= $FFFD, rhs_done <= 1
        // Tick 2: bus_cycle == 2 reads $FFFD (0x12), retires JMP -> PC = $1234, bus_addr = $1234, bus_cycle = 0
        $display("RESET vector -> $1234");
        check_state(
            0,
            8'hxx,        // test_A
            8'hxx,        // test_X
            8'hxx,        // test_Y
            8'hxx,        // test_SP
            8'hxx,        // test_SR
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

        // ADC opcodes
        // ADC $(zp)
        $display("ADC ($ZP), adding $80 to $81...");
        mem[16'h11]   = 8'h22;        // setup indirect pointer (lo byte)
        mem[16'h12]   = 8'h23;        // setup indirect pointer (hi byte)
        mem[16'h2322] = 8'h81;        // put $81 there
        mem[16'h1234] = 8'h72;        // ADC ($zp) opcode
        mem[16'h1235] = 8'h11;        // ZP address of pointer
        check_state(
            5,
            8'h80,        // test_A
            8'hxx,        // test_X
            8'hxx,        // test_Y
            8'hxx,        // test_SP
            8'h00,        // test_SR (clear flags)
            16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
            8'hFF,        // exp_sp
            8'h01,        // exp_a (don't care)
            8'hxx,        // exp_x (don't care)
            8'hxx,        // exp_y (don't care)
            8'b0100_0001  // exp_sr (expect a carry, overflow, not zero)
        );

        if (fails == 0) begin
            $display("PASS: all checks passed.");
        end else begin
            $display("DONE: %0d failure(s).", fails);
        end

        $finish;
    end
endmodule
`include "65c02.v"