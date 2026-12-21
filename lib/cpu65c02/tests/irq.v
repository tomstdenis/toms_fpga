// Tests unlatched level-triggered IRQ: waits for bus_cycle == 0, holds irq_n
    // low across `hold_cycles` (defaulting to >= 7 if < 7 is passed), checks
    // stack pushes, vector jump, I-flag masking, D-flag clear, and off-boundary skipping.
    task test_irq;
        input integer    hold_cycles;  // clamped to >= 7 so IRQ is present at bus_cycle == 0
        input [15:0]     irq_vec;      // e.g., 16'hF840
        input [7:0]      init_sp;      // e.g., 8'hFF
        input [7:0]      init_sr;      // must have I (bit 2) == 0 for unmasked test
        integer          eff_hold;
        integer          k;
        integer          guard;
        reg [15:0]       pc_before;
        reg [15:0]       exp_pc;
        reg [7:0]        sp_before;
        reg [7:0]        sr_before;
        reg [7:0]        push0, push1, push2;
        integer          push_cnt;
    begin
        $display("IRQ Test...");
        eff_hold = (hold_cycles < 7) ? 7 : hold_cycles;

        clear_mem();
        mem[16'hFFFE] = irq_vec[7:0];
        mem[16'hFFFF] = irq_vec[15:8];
        mem[irq_vec]  = 8'h40; // RTI at ISR entry

        // Reset -> $1234, then seed SP/SR with I=0
        rst_n = 1'b0;
        irq_n = 1'b1;
        repeat (2) @(posedge clk);
        @(negedge clk);
        rst_n = 1'b1;
        repeat (2) @(posedge clk);

        dut.cpu_SP = init_sp;
        dut.cpu_SR = init_sr & ~8'h04; // ensure I=0

        // Sync to an actual opcode boundary (bus_cycle == 0)
        while (dut.bus_cycle !== 0) @(posedge clk);
        #1;
        pc_before = dut.cpu_PC;
        // The 1-byte NOP at pc_before is already in flight when irq_n drops on negedge;
        // it retires and advances PC to pc_before + 1 before IRQ is sampled.
        exp_pc    = pc_before + 16'd1;
        sp_before = dut.cpu_SP;
        sr_before = dut.cpu_SR;
        push_cnt  = 0;
        push0     = 8'hxx;
        push1     = 8'hxx;
        push2     = 8'hxx;

        // Hold irq_n low across eff_hold posedges so it is guaranteed active at bus_cycle == 0
        @(negedge clk);
        irq_n = 1'b0;
        for (k = 0; k < eff_hold; k = k + 1) begin
            @(posedge clk);
            if (bus_wr_en && (bus_addr[15:8] == 8'h01)) begin
                if (push_cnt == 0) push0 = bus_din;
                else if (push_cnt == 1) push1 = bus_din;
                else if (push_cnt == 2) push2 = bus_din;
                push_cnt = push_cnt + 1;
            end
        end
        @(negedge clk);
        irq_n = 1'b1;

        // Drain remaining IRQ sequence cycles until IRQ entry finishes (with guard)
        guard = 0;
        while (guard < 16) begin
            @(posedge clk);
            if (bus_wr_en && (bus_addr[15:8] == 8'h01)) begin
                if (push_cnt == 0) push0 = bus_din;
                else if (push_cnt == 1) push1 = bus_din;
                else if (push_cnt == 2) push2 = bus_din;
                push_cnt = push_cnt + 1;
            end
            guard = guard + 1;
            #1;
            if (push_cnt == 3 && dut.cpu_PC == irq_vec && dut.bus_cycle == 0) begin
                // Release irq_n as soon as we've entered the ISR so RTI can be checked next
                irq_n = 1'b1;
                guard = 16; // exit loop
            end
        end
        if (push_cnt !== 3) begin
            $display("FAIL @%0t IRQ stack push count: got %0d exp 3", $time, push_cnt);
            fails = fails + 1;
        end
        if ({push0, push1} !== exp_pc) begin
            $display("FAIL @%0t IRQ pushed PC: got %04h exp %04h", $time, {push0, push1}, exp_pc);
            fails = fails + 1;
        end
        if (push2[4] !== 1'b0) begin
            $display("FAIL @%0t IRQ pushed SR B-flag set: %02h", $time, push2);
            fails = fails + 1;
        end
        if (dut.cpu_SP !== (sp_before - 8'd3)) begin
            $display("FAIL @%0t IRQ SP: got %02h exp %02h", $time, dut.cpu_SP, sp_before - 8'd3);
            fails = fails + 1;
        end
        if (dut.cpu_PC !== irq_vec) begin
            $display("FAIL @%0t IRQ PC: got %04h exp %04h", $time, dut.cpu_PC, irq_vec);
            fails = fails + 1;
        end
        if (dut.cpu_SR[2] !== 1'b1) begin
            $display("FAIL @%0t IRQ did not set I flag (SR=%02h)", $time, dut.cpu_SR);
            fails = fails + 1;
        end
        if (dut.cpu_SR[3] !== 1'b0) begin
            $display("FAIL @%0t IRQ did not clear D flag (SR=%02h)", $time, dut.cpu_SR);
            fails = fails + 1;
        end
        if (dut.bus_cycle !== 0) begin
            $display("FAIL @%0t IRQ bus_cycle not 0: %0d", $time, dut.bus_cycle);
            fails = fails + 1;
        end

        if (fails > 0) $fatal;

        // Masked check: I=1 should ignore an eff_hold-cycle irq_n assertion
        $display("IRQ (ignored) test...");
        mem[irq_vec]     = 8'hEA;        // NOP (don't let RTI mutate SP/SR mid-check)
        mem[irq_vec + 1] = 8'h4C;        // JMP irq_vec
        mem[irq_vec + 2] = irq_vec[7:0];
        mem[irq_vec + 3] = irq_vec[15:8];

        dut.cpu_SR = dut.cpu_SR | 8'h04;
        while (dut.bus_cycle !== 0) @(posedge clk);
        #1;
        pc_before = dut.cpu_PC;
        sp_before = dut.cpu_SP;

        @(negedge clk);
        irq_n = 1'b0;
        repeat (eff_hold) begin
            @(posedge clk);
            if (dut.irq_cycle !== 0 || (bus_wr_en && bus_addr[15:8] == 8'h01)) begin
                $display("FAIL @%0t masked IRQ entered during hold", $time);
                fails = fails + 1;
            end
        end
        @(negedge clk);
        irq_n = 1'b1;

        repeat (8) begin
            @(posedge clk);
            if (dut.irq_cycle !== 0 || (bus_wr_en && bus_addr[15:8] == 8'h01)) begin
                $display("FAIL @%0t masked IRQ entered after release", $time);
                fails = fails + 1;
            end
        end
        #1;
        if (dut.cpu_SP !== sp_before) begin
            $display("FAIL @%0t masked IRQ mutated SP: got %02h exp %02h", $time, dut.cpu_SP, sp_before);
            fails = fails + 1;
        end

        if (fails > 0) $fatal;

        // Unlatched check: 1-cycle pulse while bus_cycle != 0 (e.g., during multi-cycle JMP)
        // must be skipped if back high before the next bus_cycle == 0.
        $display("IRQ (missed) test...");
        mem[16'h1234] = 8'h4C; // JMP $1234
        mem[16'h1235] = 8'h34;
        mem[16'h1236] = 8'h12;
        dut.cpu_PC    = 16'h1234;
        dut.cpu_SR    = dut.cpu_SR & ~8'h04; // I=0

        while (dut.bus_cycle !== 0) @(posedge clk);
        @(posedge clk); // now inside multi-cycle op (bus_cycle > 0)
        #1;
        if (dut.bus_cycle !== 0) begin
            @(negedge clk);
            irq_n = 1'b0;
            @(posedge clk);
            @(negedge clk);
            irq_n = 1'b1;
        end

        repeat (8) begin
            @(posedge clk);
            if (dut.irq_cycle !== 0 || (bus_wr_en && bus_addr[15:8] == 8'h01)) begin
                $display("FAIL @%0t unlatched IRQ entered on off-boundary pulse", $time);
                fails = fails + 1;
            end
        end
        #1;
        if (dut.cpu_PC === irq_vec) begin
            $display("FAIL @%0t unlatched IRQ jumped to vector", $time);
            fails = fails + 1;
        end

        if (fails) begin
            $display("Tests failed!!!");
            $fatal;
        end
    end
    endtask