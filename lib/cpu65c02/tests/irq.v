// IRQ tests: entry + RTI, masked IRQ, and a missed (unlatched) pulse.
// Everything is stepped in whole CPU cycles, so state is only sampled or
// poked after it has been committed.

    // Advance one CPU cycle
    task irq_tick;
    begin
`ifdef CPU65C02_DUALCLOCK
        @(posedge dut.phase);
`else
        @(posedge clk);
`endif
        #1;
    end
    endtask

    // Advance to the next opcode boundary (at least one cycle)
    task irq_next_op;
        integer guard;
    begin
        irq_tick();
        guard = 0;
        while (dut.bus_cycle !== 0 && guard < 16) begin
            irq_tick();
            guard = guard + 1;
        end
    end
    endtask

    // Reset and run the reset JMP, leaving us at $1234
    task irq_reset;
    begin
        rst_n = 1'b0;
        irq_n = 1'b1;
        repeat (2) @(posedge clk);
        @(negedge clk);
        rst_n = 1'b1;
        irq_next_op();
    end
    endtask

    // Pokes must hit both the committed and next-state copies
    task irq_set_sp;
        input [7:0] val;
    begin
        dut.cpu_SP = val;
`ifdef CPU65C02_DUALCLOCK
        dut.ncpu_SP = val;
`endif
    end
    endtask

    task irq_set_sr;
        input [7:0] val;
    begin
        dut.cpu_SR = val;
`ifdef CPU65C02_DUALCLOCK
        dut.ncpu_SR = val;
`endif
    end
    endtask

    task irq_check;
        input           ok;
        input [255:0]   msg;
    begin
        if (ok !== 1'b1) begin
            $display("FAIL @%0t IRQ: %0s (PC=%04h SP=%02h SR=%02h cycle=%0d)",
                     $time, msg, dut.cpu_PC, dut.cpu_SP, dut.cpu_SR, dut.bus_cycle);
            fails = fails + 1;
        end
    end
    endtask

    // Nothing may look like interrupt entry for n cycles
    task irq_expect_quiet;
        input integer n;
    begin
        repeat (n) begin
            irq_tick();
            irq_check(dut.irq_cycle === 0 && !(bus_wr_en && bus_addr[15:8] == 8'h01),
                      "unexpected IRQ entry");
        end
    end
    endtask

    task test_irq;
        input integer    hold_cycles;  // clamped to >= 7
        input [15:0]     irq_vec;      // e.g. 16'hF840
        input [7:0]      init_sp;      // e.g. 8'hFF
        input [7:0]      init_sr;      // I is forced low for the first test
        integer          eff_hold;
        integer          k;
        integer          push_cnt;
        reg              entered;
        reg [15:0]       exp_pc;
        reg [7:0]        sr_before;
        reg [7:0]        sp_before;
        reg [7:0]        push [0:2];
    begin
        $display("IRQ Test...");
        eff_hold = (hold_cycles < 7) ? 7 : hold_cycles;

        clear_mem();
        mem[16'hFFFE] = irq_vec[7:0];
        mem[16'hFFFF] = irq_vec[15:8];
        mem[irq_vec]  = 8'h40; // RTI

        irq_reset();
        irq_set_sp(init_sp);
        irq_set_sr(init_sr & ~8'h04);
        sr_before = init_sr & ~8'h04;

        // irq_n drops on an opcode boundary, so the IRQ is taken instead of
        // the instruction at cpu_PC, and that address is what gets pushed
        exp_pc   = dut.cpu_PC;
        push_cnt = 0;
        entered  = 1'b0;
        irq_n    = 1'b0;

        for (k = 0; k < 24 && !entered; k = k + 1) begin
            irq_tick();
            if (k == eff_hold - 1) irq_n = 1'b1;
            if (bus_wr_en && bus_addr[15:8] == 8'h01) begin
                if (push_cnt < 3) push[push_cnt] = bus_din;
                push_cnt = push_cnt + 1;
            end
            entered = (push_cnt == 3 && dut.cpu_PC === irq_vec && dut.bus_cycle === 0);
        end
        irq_n = 1'b1;

        irq_check(entered,                                  "never reached the ISR");
        irq_check(push_cnt == 3,                            "push count != 3");
        irq_check({push[0], push[1]} === exp_pc,            "wrong pushed PC");
        irq_check(push[2] === ((sr_before | 8'h20) & 8'hEF), "wrong pushed SR");
        irq_check(dut.cpu_SP === init_sp - 8'd3,            "wrong SP after entry");
        irq_check(dut.cpu_SR[2] === 1'b1,                   "I flag not set");
        irq_check(dut.cpu_SR[3] === 1'b0,                   "D flag not cleared");
        if (fails) $fatal;

        // RTI must restore PC, SP and SR
        irq_next_op();
        irq_check(dut.cpu_PC === exp_pc,    "RTI: wrong PC");
        irq_check(dut.cpu_SP === init_sp,   "RTI: wrong SP");
        irq_check(dut.cpu_SR === sr_before, "RTI: wrong SR");
        if (fails) $fatal;

        // Masked: I=1 ignores irq_n (we're back in the NOP sled)
        $display("IRQ (ignored) test...");
        irq_set_sr(dut.cpu_SR | 8'h04);
        sp_before = dut.cpu_SP;
        irq_n = 1'b0;
        irq_expect_quiet(eff_hold);
        irq_n = 1'b1;
        irq_expect_quiet(8);
        irq_check(dut.cpu_SP === sp_before, "masked IRQ changed SP");
        if (fails) $fatal;

        // Missed: a one-cycle pulse in the middle of an opcode is not latched
        $display("IRQ (missed) test...");
        mem[16'h1234] = 8'h4C; // JMP $1234
        mem[16'h1235] = 8'h34;
        mem[16'h1236] = 8'h12;
        irq_reset();           // I=0 after reset

        irq_tick();            // now inside the JMP
        irq_check(dut.bus_cycle !== 0, "not mid-opcode");
        irq_n = 1'b0;
        irq_tick();
        irq_n = 1'b1;
        irq_expect_quiet(8);
        irq_check(dut.cpu_SP === 8'hFF, "missed IRQ changed SP");
        if (fails) begin
            $display("Tests failed!!!");
            $fatal;
        end
    end
    endtask