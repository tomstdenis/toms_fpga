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
        input [15:0]  test_addr;
        input [7:0]   test_mem_val;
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
            if (test_addr !== 16'hxxxx) begin
                if (mem[test_addr] != test_mem_val) begin
                    $display("FAIL @%0t mem[%x]: got %02b exp %02b", $time, test_addr, mem[test_addr], test_mem_val);
                    fails = fails + 1;
                end
            end
            if (fails) begin
                $display("Tests failed!!!");
                $fatal;
            end
        end
    endtask

    task clear_mem;
    begin
        // Clear memory to NOP (EA) or 00
        for (i = 0; i < 65536; i = i + 1) begin
            mem[i] = 8'hEA;
        end

        // Reset vector -> $1234
        mem[16'hFFFC] = 8'h34;
        mem[16'hFFFD] = 8'h12;
    end
    endtask;

    // setup and populate a ZP indirect load
    task test_setup_zp_ind;
    input [7:0] zp_addr;
    input [15:0] zp_ind_addr;
    input [7:0] dst_val;
    begin
        mem[zp_addr&8'hFF]     = zp_ind_addr[7:0];
        mem[(zp_addr+1)&8'hFF] = zp_ind_addr[15:8];
        mem[zp_ind_addr]       = dst_val;
    end
    endtask

    // program upto a 3 byte opcode
    task test_setup_opcode;
    input [7:0] op0;
    input [7:0] op1;
    input [7:0] op2;
    begin
        mem[16'h1234] = op0;
        mem[16'h1235] = op1;
        mem[16'h1236] = op2;
    end
    endtask

    initial begin
        $dumpfile("65c02.vcd");
        $dumpvars(0, cpu65c02_tb);

        fails = 0;
        nmi_n = 1'b1;
        irq_n = 1'b1;
        rst_n = 1'b0;

        // Test 1: RESET fake-JMP sequence
        // Tick 1: bus_cycle == 1 reads $FFFC (0x34), sets bus_addr <= $FFFD, rhs_done <= 1
        // Tick 2: bus_cycle == 2 reads $FFFD (0x12), retires JMP -> PC = $1234, bus_addr = $1234, bus_cycle = 0
        $display("RESET vector -> $1234");
        clear_mem();
        check_state(
            0,
            8'hxx,        // test_A
            8'hxx,        // test_X
            8'hxx,        // test_Y
            8'hxx,        // test_SP
            8'hxx,        // test_SR
            16'h1234,     // exp_pc
            8'hFF,        // exp_sp
            8'h00,        // exp_a
            8'h00,        // exp_x
            8'h00,        // exp_y
            8'b0000_1000, // exp_sr 
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );
        if (bus_addr !== 16'h1234 || dut.bus_cycle !== 3'd0) begin
            $display("FAIL @%0t post-RST bus: addr=%04h cycle=%0d", $time, bus_addr, dut.bus_cycle);
            fails = fails + 1;
        end

    // **** ADC opcodes ****
        // ADC $(zp)
        $display("ADC ($ZP), adding $80 to $81...");
        clear_mem();
        test_setup_zp_ind(8'h11, 16'h2322, 8'h81);
        test_setup_opcode(8'h72, 8'h11, 8'hEA);  // (ADC ($11)) / NOP
        check_state(
            5,            // ADC ($zp) takes 5 cycles
            8'h80,        // test_A
            8'hxx,        // test_X
            8'hxx,        // test_Y
            8'hxx,        // test_SP
            8'h00,        // test_SR (clear flags)
            16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
            8'hFF,        // exp_sp
            8'h01,        // exp_a
            8'h00,        // exp_x
            8'h00,        // exp_y
            8'b0100_0001,  // exp_sr (expect a carry, overflow, not zero)
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );

        // ADC #imm
        $display("ADC #imm, adding $40 to $41...");
        clear_mem();
        test_setup_opcode(8'h69, 8'h41, 8'hEA);  // (ADC #41) / NOP
        check_state(
            2,            // ADC #imm takes 2 cycles
            8'h40,        // test_A
            8'hxx,        // test_X
            8'hxx,        // test_Y
            8'hxx,        // test_SP
            8'h00,        // test_SR (clear flags)
            16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
            8'hFF,        // exp_sp
            8'h81,        // exp_a
            8'h00,        // exp_x
            8'h00,        // exp_y
            8'b1100_0000, // exp_sr (expect overflow and negative)
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );

        // ADC $zp
        $display("ADC $zp, adding $40 to $41...");
        clear_mem();
        test_setup_opcode(8'h65, 8'h11, 8'hEA);  // (ADC $11) / NOP
        mem[16'h0011] = 8'h41; // load ZP data
        check_state(
            3,            // ADC $zp takes 3 cycles
            8'h40,        // test_A
            8'hxx,        // test_X
            8'hxx,        // test_Y
            8'hxx,        // test_SP
            8'h00,        // test_SR (clear flags)
            16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
            8'hFF,        // exp_sp
            8'h81,        // exp_a
            8'h00,        // exp_x
            8'h00,        // exp_y
            8'b1100_0000, // exp_sr (expect overflow and negative)
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );

        // ADC $zp (BDC)
        $display("ADC $zp (BDC), adding $33 to $98...");
        clear_mem();
        test_setup_opcode(8'h65, 8'h11, 8'hEA);  // (ADC $11) / NOP
        mem[16'h0011] = 8'h33; // load ZP data
        check_state(
            3,            // ADC $zp takes 3 cycles
            8'h98,        // test_A
            8'hxx,        // test_X
            8'hxx,        // test_Y
            8'hxx,        // test_SP
            8'h08,        // test_SR (set D flag, C clear)
            16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
            8'hFF,        // exp_sp
            8'h31,        // exp_a 98 + 33 in BCD should be 31
            8'h00,        // exp_x
            8'h00,        // exp_y
            8'b0000_1001, // exp_sr (expect carry)
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );

        // ADC $zp,X
        $display("ADC $zp,X, adding $40 to $41...");
        clear_mem();
        test_setup_opcode(8'h75, 8'h00, 8'hEA);  // (ADC $00,X / NOP
        mem[16'h0011] = 8'h41; // load ZP data
        check_state(
            4,            // ADC $zp,X takes 4 cycles
            8'h40,        // test_A
            8'h11,        // test_X
            8'hxx,        // test_Y
            8'hxx,        // test_SP
            8'h00,        // test_SR (clear flags)
            16'h1236,     // exp_pc (2 byte opcode, $1234 + 2)
            8'hFF,        // exp_sp
            8'h81,        // exp_a
            8'h11,        // exp_x
            8'h00,        // exp_y
            8'b1100_0000, // exp_sr (expect overflow and negative)
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );

        // ADC $oper
        $display("ADC $oper, adding $40 to $41...");
        clear_mem();
        test_setup_opcode(8'h6D, 8'h44, 8'h33);  // (ADC $3344
        mem[16'h3344] = 8'h41; // load ZP data
        check_state(
            4,            // ADC $oper takes 4 cycles
            8'h40,        // test_A
            8'hxx,        // test_X
            8'hxx,        // test_Y
            8'hxx,        // test_SP
            8'h00,        // test_SR (clear flags)
            16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
            8'hFF,        // exp_sp
            8'h81,        // exp_a
            8'h00,        // exp_x
            8'h00,        // exp_y
            8'b1100_0000, // exp_sr (expect overflow and negative)
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );

        // ADC $oper,X (no pentalty)
        $display("ADC $oper,X no penalty, adding $40 to $41...");
        clear_mem();
        test_setup_opcode(8'h7D, 8'h44, 8'h33);  // (ADC $3344,X)
        mem[16'h3344 + 16'h11] = 8'h41; // load ZP data
        check_state(
            4,            // ADC $oper,X takes 4 cycles
            8'h40,        // test_A
            8'h11,        // test_X
            8'hxx,        // test_Y
            8'hxx,        // test_SP
            8'h00,        // test_SR (clear flags)
            16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
            8'hFF,        // exp_sp
            8'h81,        // exp_a
            8'h11,        // exp_x
            8'h00,        // exp_y
            8'b1100_0000, // exp_sr (expect overflow and negative)
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );

        // ADC $oper,X (with pentalty)
        $display("ADC $oper,X with penalty, adding $40 to $41...");
        clear_mem();
        test_setup_opcode(8'h7D, 8'h44, 8'h33);  // (ADC $3344,X)
        mem[16'h3344 + 16'hFF] = 8'h41; // load ZP data
        check_state(
            5,            // ADC $oper,X takes 4 cycles
            8'h40,        // test_A
            8'hFF,        // test_X
            8'hxx,        // test_Y
            8'hxx,        // test_SP
            8'h00,        // test_SR (clear flags)
            16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
            8'hFF,        // exp_sp
            8'h81,        // exp_a
            8'hFF,        // exp_x
            8'h00,        // exp_y
            8'b1100_0000, // exp_sr (expect overflow and negative)
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );

        // ADC $oper,Y (no pentalty)
        $display("ADC $oper,Y no penalty, adding $40 to $41...");
        clear_mem();
        test_setup_opcode(8'h79, 8'h44, 8'h33);  // (ADC $3344,Y)
        mem[16'h3344 + 16'h11] = 8'h41; // load ZP data
        check_state(
            4,            // ADC $oper,Y takes 4 cycles
            8'h40,        // test_A
            8'hxx,        // test_X
            8'h11,        // test_Y
            8'hxx,        // test_SP
            8'h00,        // test_SR (clear flags)
            16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
            8'hFF,        // exp_sp
            8'h81,        // exp_a
            8'h00,        // exp_x
            8'h11,        // exp_y
            8'b1100_0000, // exp_sr (expect overflow and negative)
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );

        // ADC $oper,Y (with pentalty)
        $display("ADC $oper,Y with penalty, adding $40 to $41...");
        clear_mem();
        test_setup_opcode(8'h79, 8'h44, 8'h33);  // (ADC $3344,Y)
        mem[16'h3344 + 16'hFF] = 8'h41; // load ZP data
        check_state(
            5,            // ADC $oper,Y takes 4 cycles
            8'h40,        // test_A
            8'hxx,        // test_X
            8'hFF,        // test_Y
            8'hxx,        // test_SP
            8'h00,        // test_SR (clear flags)
            16'h1237,     // exp_pc (3 byte opcode, $1234 + 3)
            8'hFF,        // exp_sp
            8'h81,        // exp_a
            8'h00,        // exp_x
            8'hFF,        // exp_y
            8'b1100_0000, // exp_sr (expect overflow and negative)
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );

        if (fails == 0) begin
            $display("PASS: all checks passed.");
        end else begin
            $display("DONE: %0d failure(s).", fails);
        end
        repeat(4) @(posedge clk); // clock out a bit so we can see better on wave
        $finish;
    end
endmodule
`include "65c02.v"