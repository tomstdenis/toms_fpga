`default_nettype none
`timescale 1ns/1ps

module cpu65c02_tb;
    reg         clk;
    reg         clk2x;
    reg         mem_clk;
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
    reg [15:0] mem_read_addr;

    // Async read, sync write (matches your live-bus <10 MHz assumption)
    assign bus_dout = bus_oe ? mem[mem_read_addr] : 8'h00;

    always @(posedge mem_clk) begin
        if (bus_wr_en) begin
            mem[bus_addr] <= bus_din;
        end
        mem_read_addr <= bus_addr;
    end

    // DUT
    cpu_65c02 dut (
        .rdy       (1'b1),
        .clk       (clk2x),
        .rst_n     (rst_n),
        .nmi_n     (nmi_n),
        .irq_n     (irq_n),
        .bus_addr  (bus_addr),
        .bus_din   (bus_din),
        .bus_dout  (bus_dout),
        .bus_wr_en (bus_wr_en),
        .bus_oe    (bus_oe)
    );

    // SoC clocks 20MHz
    initial begin
        clk2x = 1'b0;
        forever #25 clk2x = ~clk2x;
    end
    // mem is 90 degrees out of phase
    initial begin
        mem_clk = 1'b0;
        #12.5;
        forever #25 mem_clk = ~mem_clk;
    end
    // CPU "FSM" tick rate is half the SoC clock rate, starts out of phase
    initial begin
        clk = 1'b1;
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
            repeat (1) @(posedge dut.phase);
            if (cycles) begin
                if (test_A  !== 8'hxx) begin dut.cpu_A  = test_A;  dut.ncpu_A  = test_A;  end
                if (test_X  !== 8'hxx) begin dut.cpu_X  = test_X;  dut.ncpu_X  = test_X;  end
                if (test_Y  !== 8'hxx) begin dut.cpu_Y  = test_Y;  dut.ncpu_Y  = test_Y;  end
                if (test_SP !== 8'hxx) begin dut.cpu_SP = test_SP; dut.ncpu_SP = test_SP; end
                if (test_SR !== 8'hxx) begin dut.cpu_SR = test_SR; dut.ncpu_SR = test_SR; end
            end
            repeat (cycles+1) @(posedge dut.phase);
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
            if (dut.bus_cycle != 0) begin
                $display("FAIL @%0t bus_cycle not zero, %d", $time, dut.bus_cycle);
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
`ifndef CPU65C02_DUALCLOCK
        $dumpfile("65c02.vcd");
`else
        $dumpfile("65c02_x2.vcd");
`endif        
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
            8'b0000_0000, // exp_sr 
            16'hxxxx,     // test addr
            8'hxx         // test_mem_val     
        );
        if (bus_addr !== 16'h1234 || dut.bus_cycle !== 3'd0) begin
            $display("FAIL @%0t post-RST bus: addr=%04h cycle=%0d", $time, bus_addr, dut.bus_cycle);
            fails = fails + 1;
        end
        
        // test IRQ
        test_irq(7, 16'hF840, 8'hFF, 8'b0000_1000);

    // **** test opcodes ****
        test_adc_opcodes();
        test_and_opcodes();
        test_asl_opcodes();
        test_bbrbbs_opcodes();
        test_bit_opcodes();
        test_bra_opcode();
        test_flag_opcodes();
        test_cmp_opcodes();
        test_incdec_opcodes();
        test_eor_opcodes();
        test_or_opcodes();
        test_jmp_opcodes();
        test_load_opcodes();
        test_lsr_opcodes();
        test_stack_opcodes();
        test_rotate_opcodes();
        test_return_opcodes();
        test_sbc_opcodes();
        test_store_opcodes();
        test_transfer_opcodes();
        test_brk_opcode();
        test_rmb_smb_opcodes();
        test_trb_tsb_opcodes();

        if (fails == 0) begin
            $display("PASS: all checks passed.");
        end else begin
            $display("DONE: %0d failure(s).", fails);
        end
        repeat(4) @(posedge clk); // clock out a bit so we can see better on wave
        $finish;
    end
`include "tests/irq.v"
`include "tests/adc.v"
`include "tests/and.v"
`include "tests/asl.v"
`include "tests/bbrbbs.v"
`include "tests/bit.v"
`include "tests/bra.v"
`include "tests/flags.v"
`include "tests/cmp.v"
`include "tests/incdec.v"
`include "tests/eor.v"
`include "tests/or.v"
`include "tests/jmp.v"
`include "tests/ld.v"
`include "tests/lsr.v"
`include "tests/stack.v"
`include "tests/rotate.v"
`include "tests/ret.v"
`include "tests/sbc.v"
`include "tests/stores.v"
`include "tests/transfers.v"
`include "tests/brk.v"
`include "tests/rmbsmb.v"
`include "tests/trbtsb.v"
endmodule
`ifndef CPU65C02_DUALCLOCK    
    `include "65c02.v"
`else
    `include "65c02_x2.v"
`endif