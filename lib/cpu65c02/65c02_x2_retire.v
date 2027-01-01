// common retire tasks
    // retire an ADC opcode
    task retire_adc;
    begin
        if (rhs_done) begin
            fetch_next();
            ncpu_A  <= alu_adc_out;
            ncpu_SR <= alu_adc_flags;
        end
    end
    endtask

    // retire an AND opcode
    task retire_and;
    begin
        if (rhs_done) begin
            fetch_next();
            ncpu_A  <= alu_and_out;
            ncpu_SR <= alu_and_flags;
        end
    end
    endtask

    // retire an eor opcode
    task retire_eor;
    begin
        if (rhs_done) begin
            fetch_next();
            ncpu_A  <= alu_eor_out;
            ncpu_SR <= alu_eor_flags;
        end
    end
    endtask

    // retire an or opcode
    task retire_or;
    begin
        if (rhs_done) begin
            fetch_next();
            ncpu_A  <= alu_or_out;
            ncpu_SR <= alu_or_flags;
        end
    end
    endtask

    // retire an ASL A opcode
    task retire_asl;
    begin
        if (rhs_done) begin
            fetch_next();
            ncpu_A  <= alu_asl_out;
            ncpu_SR <= alu_asl_flags;
        end
    end
    endtask

    // retire an ASL RMW opcode
    task retire_asl_rmw;
    input [2:0] op3;
    begin
        if (rhs_done) begin
            asl_rmw_cycle <= asl_rmw_cycle + 1'b1;
            if (asl_rmw_cycle == 3) begin
                fetch_next();
            end else if (asl_rmw_cycle == 2 && op3[0]) begin
                fetch_next();
            end else if (asl_rmw_cycle == 1) begin
                bus_wr_en <= 1'b1;
            end else if (asl_rmw_cycle == 0) begin
                // store value
                bus_addr  <= opcode_addr;
                bus_din   <= alu_asl_out;
                ncpu_SR   <= alu_asl_flags;
            end
        end
    end
    endtask

    // retire an BIT opcode
    task retire_bit;
    input mem;
    begin
        if (rhs_done) begin
            fetch_next();
            if (mem) begin
                ncpu_SR <= alu_bit_flags;
            end else begin
                // immediates only copy Z
                ncpu_SR[FLAGS_Z] <= alu_bit_flags[FLAGS_Z];
            end
        end
    end
    endtask

    task retire_branch;
    begin
        case (opcode_l)
        8'h80: begin // BRA
            branch_taken <= 1'b1;
        end
        8'h90: begin // BCC
            branch_taken <= ~cpu_SR[FLAGS_C];
        end
        8'hB0: begin // BCS
            branch_taken <= cpu_SR[FLAGS_C];
        end
        8'hF0: begin // BEQ
            branch_taken <= cpu_SR[FLAGS_Z];
        end
        8'hD0: begin // BNE
            branch_taken <= ~cpu_SR[FLAGS_Z];
        end
        8'h30: begin // BMI
            branch_taken <= cpu_SR[FLAGS_N];
        end
        8'h10: begin // BPL
            branch_taken <= ~cpu_SR[FLAGS_N];
        end
        8'h70: begin // BVS
            branch_taken <= cpu_SR[FLAGS_V];
        end
        8'h50: begin // BVC
            branch_taken <= ~cpu_SR[FLAGS_V];
        end
        endcase
        if (rhs_done) begin
            if (bus_cycle == 1) begin
                if (~branch_taken) begin
                    fetch_next();
                end else begin
                    ncpu_PC     <= cpu_PC + {{8{bus_dout[7]}}, bus_dout} + 1'b1;
                    bus_addr    <= cpu_PC + {{8{bus_dout[7]}}, bus_dout} + 1'b1;
                    opcode_addr <= cpu_PC + 1'b1; // address of next opcode
                end
            end else begin
                if ((cpu_PC[15:8] ^ opcode_addr[15:8]) != 0) begin
                    if (bus_cycle == 3) begin
                        // added cycle for crossing a page boundary
                        bus_oe    <= 1'b1;
                        rhs_done  <= 1'b0;
                        addr_done <= 1'b0;
                        bus_cycle <= 0;
                    end
                end else begin
                    bus_oe    <= 1'b1;
                    rhs_done  <= 1'b0;
                    addr_done <= 1'b0;
                    bus_cycle <= 0;
                end
            end
        end
    end
    endtask

    // retire CMP/CPX/CPY instructions
    task retire_cmp;
    input [1:0] lhs;
    begin
        case (lhs)
            0: begin // CMP
                cmp_tmp <= cpu_A;
            end
            1: begin // CPX
                cmp_tmp <= cpu_X;
            end
            2: begin // CPY
                cmp_tmp <= cpu_Y;
            end
        endcase
        if (rhs_done) begin
            ncpu_SR[FLAGS_C] <= (cmp_tmp >= bus_dout) ? 1'b1 : 1'b0;
            ncpu_SR[FLAGS_Z] <= (cmp_tmp == bus_dout) ? 1'b1 : 1'b0;
            ncpu_SR[FLAGS_N] <= (cmp_tmp < bus_dout) ? 1'b1 : 1'b0;
            fetch_next();
        end
    end
    endtask

    // retire reg based INC/DEC
    task retire_incdec;
    input [2:0] op3;
    begin
        case (op3)
        3'd0: begin // DEC A
            incdec_tmp <= cpu_A - 1'b1;
            if (bus_cycle == 1) begin
                ncpu_A  <= incdec_tmp;
            end
        end
        3'd1: begin // DEX
            incdec_tmp <= cpu_X - 1'b1;
            if (bus_cycle == 1) begin
                ncpu_X  <= incdec_tmp;
            end
        end
        3'd2: begin // DEY
            incdec_tmp <= cpu_Y - 1'b1;
            if (bus_cycle == 1) begin
                ncpu_Y  <= incdec_tmp;
            end
        end
        3'd3: begin // INC A
            incdec_tmp <= cpu_A + 1'b1;
            if (bus_cycle == 1) begin
                ncpu_A  <= incdec_tmp;
            end
        end
        3'd4: begin // INX
            incdec_tmp <= cpu_X + 1'b1;
            if (bus_cycle == 1) begin
                ncpu_X  <= incdec_tmp;
            end
        end
        3'd5: begin // INY
            incdec_tmp <= cpu_Y + 1'b1;
            if (bus_cycle == 1) begin
                ncpu_Y  <= incdec_tmp;
            end
        end
        endcase

        if (bus_cycle == 1) begin
            fetch_next();
            ncpu_SR[FLAGS_Z] <= (incdec_tmp == 0) ? 1'b1 : 1'b0;
            ncpu_SR[FLAGS_N] <= incdec_tmp[7];
        end
    end
    endtask

    // retire rmw based INC/DEC
    task retire_incdec_rmw;
    input [2:0] op3;
    begin
        if (rhs_done) begin
            incdec_rmw_cycle <= incdec_rmw_cycle + 1'b1;
            if (incdec_rmw_cycle == 3) begin
                fetch_next();
            end else  if (incdec_rmw_cycle == 2 && ~op3[1]) begin
                fetch_next();
            end else if (incdec_rmw_cycle == 1) begin
                // update flags 
                ncpu_SR[FLAGS_N] <= bus_din[7];
                ncpu_SR[FLAGS_Z] <= (bus_din == 0) ? 1'b1 : 1'b0;
                bus_wr_en       <= 1'b1;
            end else if (incdec_rmw_cycle == 0) begin
                // store value
                bus_addr  <= opcode_addr;
                bus_din   <= bus_dout + (op3[0] ? 8'hFF : 8'h01);
            end
        end
    end
    endtask

    // retire indirect jumps like JMP ($oper,X) or JMP ($oper)
    // when rhs_done is high dout/addr holds the lo byte of what would be
    // jump target so we load the hi byte and then relocate the PC
    task retire_indirect_jmp;
    begin
        if (rhs_done) begin
            ijmp_rmw_cycle <= ijmp_rmw_cycle + 1'b1;
            case (ijmp_rmw_cycle)
            0: begin // address hi byte
                opcode_addr <= {8'h00, bus_dout}; // store lo byte
                bus_addr    <= bus_addr + 1'b1;
                bus_oe      <= 1'b1;
            end
            1: begin  // load hi byte
                bus_addr    <= {bus_dout, opcode_addr[7:0]};
                ncpu_PC     <= {bus_dout, opcode_addr[7:0]};
            end
            2: begin
                bus_oe      <= 1'b1;
                bus_cycle   <= 0;
                rhs_done    <= 1'b0;
                addr_done   <= 1'b0;
            end
            endcase
        end
    end
    endtask

    task retire_bbrbbs;
        case (bus_cycle)
            0: begin                                 // load ZP address
                bus_addr <= cpu_PC + 1'b1;
                bus_oe   <= 1'b1;
                ncpu_PC  <= cpu_PC + 1'b1;
            end
            1: begin                                  // load from ZP
                bus_addr <= {8'h00, bus_dout};
                bus_oe   <= 1'b1;
            end
            2: begin                                 // load branch target
                bbr_tmp  <= bus_dout;
                bus_addr <= cpu_PC + 1'b1;
                bus_oe   <= 1'b1;
                ncpu_PC  <= cpu_PC + 1'b1;
            end
            3: begin
                if (bbr_tmp[opcode_l[6:4]] == opcode_l[7]) begin
                    // take branch
                    opcode_addr <= cpu_PC;  // save old PC
                    ncpu_PC     <= cpu_PC + {{8{bus_dout[7]}}, bus_dout} + 1'b1;
                end else begin
                    ncpu_PC     <= cpu_PC + 1'b1;
                end
            end
            4, 5, 6: begin                          // jump PC
                if (bbr_tmp[opcode_l[6:4]] == opcode_l[7]) begin
                    // if jump is taken we only advance on cycles 5 or 6 depending on if we crossed a page
                    if (bus_cycle == 6 || (bus_cycle == 5 && ((cpu_PC[15:8] ^ opcode_addr[15:8]) == 0 ? 1'b1 : 1'b0))) begin
                        bus_addr  <= cpu_PC;
                        bus_oe    <= 1'b1;
                        bus_cycle <= 0;
                    end
                end else begin
                    // branch not taken
                    bus_addr  <= cpu_PC;
                    bus_oe    <= 1'b1;
                    bus_cycle <= 0;
                end
            end
        endcase
    endtask

// *** JSR ***
    // when this is active dout has the lo byte of the destination
    task retire_jsr;
    begin
        if (addr_done) begin
            jsr_rmw_cycle <= jsr_rmw_cycle + 1'b1;
            case (jsr_rmw_cycle)
                0: begin  // latch hi, push hi PC (we advanced one byte to read lo already)
                    opcode_addr <= {bus_dout, opcode_addr[7:0]};
                    bus_addr    <= 16'h0100 + cpu_SP;
                    bus_wr_en   <= 1;
                    bus_din     <= cpu_PC[15:8];
                    ncpu_SP     <= cpu_SP - 1'b1;
                end
                1: begin // push lo PC
                    bus_addr    <= 16'h0100 + cpu_SP;
                    bus_wr_en   <= 1;
                    bus_din     <= cpu_PC[7:0];
                    ncpu_SP     <= cpu_SP - 1'b1;
                end
                2: begin // retire relocation
                    ncpu_PC     <= opcode_addr;
                    bus_addr    <= opcode_addr;
                end
                3: begin
                    bus_oe      <= 1'b1;
                    rhs_done    <= 1'b0;
                    addr_done   <= 1'b0;
                    bus_cycle   <= 0;
                end
            endcase
        end
    end
    endtask

// *** LOADS ***
    task retire_load;
    input [1:0] dst; // 0 == A, 1 == X, 2 == Y
    begin
        if (rhs_done) begin
            fetch_next();
            case (dst)
                0: ncpu_A <= bus_dout;
                1: ncpu_X <= bus_dout;
                2: ncpu_Y <= bus_dout;
            endcase
            ncpu_SR[FLAGS_N] <= bus_dout[7];
            ncpu_SR[FLAGS_Z] <= (bus_dout == 0) ? 1'b1 : 1'b0;
        end
    end
    endtask    

// *** LSR ***
    // retire an LSR A opcode
    task retire_lsr;
    begin
        if (rhs_done) begin
            fetch_next();
            ncpu_A  <= alu_lsr_out;
            ncpu_SR <= alu_lsr_flags;
        end
    end
    endtask

    // retire an LSR RMW opcode
    task retire_lsr_rmw;
    input [2:0] op3;
    begin
        if (rhs_done) begin
            lsr_rmw_cycle <= lsr_rmw_cycle + 1'b1;
            if (lsr_rmw_cycle == 3) begin
                fetch_next();
            end else if (lsr_rmw_cycle == 2 && op3[0]) begin
                fetch_next();
            end else if (lsr_rmw_cycle == 1) begin
                bus_wr_en <= 1'b1;
            end else if (lsr_rmw_cycle == 0) begin
                // store value
                bus_addr  <= opcode_addr;
                bus_din   <= alu_lsr_out;
                ncpu_SR    <= alu_lsr_flags;
            end
        end
    end
    endtask

    // STACK
    task retire_stack;
    input [2:0] op3;
    begin
        if (op3[2] == 0) begin
            // PUSH
            case (bus_cycle)
                0: begin // write val out
                    bus_addr  <= 16'h0100 + cpu_SP;
                    case (op3[1:0])
                        2'b00: bus_din <= cpu_A;
                        2'b01: bus_din <= cpu_SR | (1<<FLAGS_B) | 8'h20;
                        2'b10: bus_din <= cpu_X;
                        2'b11: bus_din <= cpu_Y;
                    endcase
                    bus_wr_en <= 1'b1;
                end
                1: begin
                    ncpu_SP    <= cpu_SP - 1'b1;
                end
                2: begin
                    fetch_next();
                end
            endcase
        end else begin
            // POP
            case (bus_cycle)
                0: begin // advance SP
                    ncpu_SP <= cpu_SP + 1'b1;
                end
                1: begin // issue read
                    bus_addr <= 16'h0100 + cpu_SP;
                    bus_oe   <= 1'b1;
                end
                2: begin
                    case (op3[1:0])
                        0: ncpu_A  <= bus_dout;
                        1: ncpu_SR <= bus_dout & ~((1<<FLAGS_B) | 8'h20);
                        2: ncpu_X  <= bus_dout;
                        3: ncpu_Y  <= bus_dout;
                    endcase
                    if (op3[1:0] != 1) begin
                        ncpu_SR[FLAGS_N] <= bus_dout[7];
                        ncpu_SR[FLAGS_Z] <= (bus_dout == 0) ? 1'b1 : 1'b0;
                    end
                end
                3: begin
                    fetch_next();
                end
            endcase
        end
    end
    endtask

// *** RTS/RTI ***
    task retire_rts;
    begin
        case (bus_cycle)
        0: begin // preincrement SP
            ncpu_SP     <= cpu_SP + 1'b1;
        end
        1: begin // fetch lo byte 
            bus_addr    <= 16'h0100 + cpu_SP;
            bus_oe      <= 1'b1;
            ncpu_SP     <= cpu_SP + 1'b1;
        end
        2: begin // latch lo byte fetch hi
            bus_addr    <= bus_addr + 1'b1;
            bus_oe      <= 1'b1;
            opcode_addr <= { 8'h00, bus_dout };
        end
        3: begin // latfch hi byte
            ncpu_PC     <= { bus_dout, opcode_addr[7:0] }; // next_PC - 1 is what is pushed 
        end
        4: begin // navel gazing
        end
        5: begin // jump (this increments the PC too)
            fetch_next();
        end
        endcase
    end
    endtask
    
    task retire_rti;
    begin
        case (bus_cycle)
        0: begin // preincrement SP
            ncpu_SP     <= cpu_SP + 1'b1;
        end
        1: begin // fetch flags
            bus_addr    <= 16'h0100 + cpu_SP;
            bus_oe      <= 1'b1;
            ncpu_SP     <= cpu_SP + 1'b1;
        end
        2: begin // latch lo byte fetch hi
            bus_addr    <= bus_addr + 1'b1;
            bus_oe      <= 1'b1;
            ncpu_SP     <= cpu_SP + 1'b1;
            ncpu_SR     <= bus_dout & 8'b1100_1111;
        end
        3: begin // latch hi byte
            bus_addr    <= bus_addr + 1'b1;
            bus_oe      <= 1'b1;
            opcode_addr <= { 8'h00, bus_dout };
        end
        4: begin // increment PC
            ncpu_PC     <= { bus_dout, opcode_addr[7:0] } - 1'b1; //fetch_next increments PC
        end
        5: begin // jump
            fetch_next();
        end
        endcase
    end
    endtask

    // retire an SBC opcode
    task retire_sbc;
    begin
        if (rhs_done) begin
            fetch_next();
            ncpu_A  <= alu_sbc_out;
            ncpu_SR <= alu_sbc_flags;
        end
    end
    endtask

// *** STORES ***
    task retire_store;
    input [2:0] op3;
    begin
        if (addr_done) begin
            store_rmw_cycle <= store_rmw_cycle + 1'b1;
            bus_oe          <= 1'b0;                    // store uses rhs_*() tasks which fetch the byte
            case (store_rmw_cycle)
            0: begin // 
                bus_wr_en <= 1'b1;
                case (op3[1:0])
                    2'b00: bus_din <= cpu_A;
                    2'b01: bus_din <= cpu_X;
                    2'b10: bus_din <= cpu_Y;
                    2'b11: bus_din <= 0;
                endcase
                bus_addr  <= bus_effaddr;
            end
            1: begin
                if (op3[2]) begin
                    fetch_next();
                end
            end
            2: begin
                fetch_next();
            end
            endcase
        end
    end
    endtask

// *** TRANSFERS ***
    task retire_transfer;
    input flags;
    input [7:0] val;
    begin
        if (bus_cycle == 1) begin
            fetch_next();
            if (flags) begin
                ncpu_SR[FLAGS_N] <= val[7];
                ncpu_SR[FLAGS_Z] <= (val == 0) ? 1'b1 : 1'b0;
            end
        end
    end
    endtask

// *** BRK ***
    task retire_brk;
    begin
        case (bus_cycle)
        0: begin 
            opcode_addr     <= cpu_PC + 2'd2;
        end
        1: begin // write hi PC
            bus_addr        <= 16'h0100 + cpu_SP;
            bus_din         <= opcode_addr[15:8];
            bus_wr_en       <= 1'b1;
            ncpu_SP         <= cpu_SP - 1'b1;
        end
        2: begin // write lo PC
            bus_addr        <= 16'h0100 + cpu_SP;
            bus_din         <= opcode_addr[7:0];
            bus_wr_en       <= 1'b1;
            ncpu_SP         <= cpu_SP - 1'b1;
        end
        3: begin // write SR | 0x20|0x10
            bus_addr        <= 16'h0100 + cpu_SP;
            bus_din         <= cpu_SR | 8'b0011_0000;
            bus_wr_en       <= 1'b1;
            ncpu_SP          <= cpu_SP - 1'b1;
            ncpu_SR[FLAGS_I] <= 1'b1;
            ncpu_SR[FLAGS_D] <= 1'b0; // clear D inside IRQ handler
        end
        4: begin // read vector at IRQ_VECTOR
            bus_addr        <= IRQ_VECTOR;
            bus_oe          <= 1'b1;
        end
        5: begin // read lo
            bus_addr        <= bus_addr + 1'b1;
            bus_oe          <= 1'b1;
            ncpu_PC[7:0]    <= bus_dout;
        end
        6: begin // read hi
            bus_addr        <= {bus_dout, cpu_PC[7:0]};
            bus_oe          <= 1'b1;
            ncpu_PC[15:8]   <= bus_dout;
            bus_cycle       <= 0;
            addr_done       <= 1'b0;
            rhs_done        <= 1'b0;
        end
        endcase
    end
    endtask


// *** RMB/SMB ***
// read PC+1
// read from ZP
// modify
// write
// fetch_next
    task retire_rmbsmb;
    begin
        case (bus_cycle)
        0: begin // fetch ZP addr
            bus_addr    <= cpu_PC + 1'b1;
            bus_oe      <= 1'b1;
            ncpu_PC     <= cpu_PC + 1'b1;
        end
        1: begin // fetch from ZP
            opcode_addr <= {8'h00, bus_dout};
            bus_addr    <= {8'h00, bus_dout};
            bus_oe      <= 1'b1;
        end
        2: begin // modify
            bus_din                 <= bus_dout;
            bus_din[opcode_l[6:4]] <= opcode_l[7];
        end
        3: begin // write
            bus_addr    <= opcode_addr;
            bus_wr_en   <= 1'b1;
        end
        4: begin
            fetch_next();
        end
        endcase
    end
    endtask

// *** TRB/TSB ***
    task retire_trbtsb;
    input [2:0] op3;//(op3[0] == 1 => TRB)
    begin
        if (rhs_done) begin
            trbtsb_rmw_cycle <= trbtsb_rmw_cycle + 1'b1;
            case (trbtsb_rmw_cycle)
            0: begin
                ncpu_SR[FLAGS_Z] <= ((cpu_A & bus_dout) == 0) ? 1'b1 : 1'b0;
                bus_din         <= op3[0] ? (bus_dout & ~cpu_A) : (bus_dout | cpu_A);
                bus_addr        <= opcode_addr;
                bus_wr_en       <= 1'b1;
            end
            2: begin
                fetch_next();
            end
            endcase
        end
    end
    endtask
