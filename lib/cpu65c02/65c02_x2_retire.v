// common retire tasks
    // retire an ADC opcode
    task retire_adc;
    begin
        if (rhs_done) begin
            fetch_next();
            cpu_A  <= alu_adc_out;
            cpu_SR <= alu_adc_flags;
        end
    end
    endtask

    // retire an AND opcode
    task retire_and;
    begin
        if (rhs_done) begin
            fetch_next();
            cpu_A  <= alu_and_out;
            cpu_SR <= alu_and_flags;
        end
    end
    endtask

    // retire an eor opcode
    task retire_eor;
    begin
        if (rhs_done) begin
            fetch_next();
            cpu_A  <= alu_eor_out;
            cpu_SR <= alu_eor_flags;
        end
    end
    endtask

    // retire an or opcode
    task retire_or;
    begin
        if (rhs_done) begin
            fetch_next();
            cpu_A  <= alu_or_out;
            cpu_SR <= alu_or_flags;
        end
    end
    endtask

    // retire an ASL A opcode
    task retire_asl;
    begin
        if (rhs_done) begin
            fetch_next();
            cpu_A  <= alu_asl_out;
            cpu_SR <= alu_asl_flags;
        end
    end
    endtask

    // retire an ASL RMW opcode
    task retire_asl_rmw;
    input [2:0] op3;
    begin
        if (rhs_done) begin
            rmw_cycle <= rmw_cycle + 1'b1;
            if (rmw_cycle == 3) begin
                fetch_next();
            end else if (rmw_cycle == 2 && op3[0]) begin
                fetch_next();
            end else if (rmw_cycle == 1) begin
                bus_wr_en <= 1'b1;
            end else if (rmw_cycle == 0) begin
                // store value
                bus_addr  <= opcode_addr;
                bus_din   <= alu_asl_out;
                cpu_SR    <= alu_asl_flags;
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
                cpu_SR <= alu_bit_flags;
            end else begin
                // immediates only copy Z
                cpu_SR[FLAGS_Z] <= alu_bit_flags[FLAGS_Z];
            end
        end
    end
    endtask

    task retire_branch;
    begin
        if (rhs_done) begin
            if (bus_cycle == 1) begin
                if (~branch_taken) begin
                    fetch_next();
                end else begin
                    cpu_PC      <= cpu_PC + {{8{bus_dout[7]}}, bus_dout} + 1'b1;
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
        if (rhs_done) begin
            case (lhs)
                0: begin // CMP
                    cpu_SR[FLAGS_C] <= (cpu_A >= bus_dout) ? 1'b1 : 1'b0;
                    cpu_SR[FLAGS_Z] <= (cpu_A == bus_dout) ? 1'b1 : 1'b0;
                    cpu_SR[FLAGS_N] <= (cpu_A < bus_dout) ? 1'b1 : 1'b0;
                end
                1: begin // CPX
                    cpu_SR[FLAGS_C] <= (cpu_X >= bus_dout) ? 1'b1 : 1'b0;
                    cpu_SR[FLAGS_Z] <= (cpu_X == bus_dout) ? 1'b1 : 1'b0;
                    cpu_SR[FLAGS_N] <= (cpu_X < bus_dout) ? 1'b1 : 1'b0;
                end
                2: begin // CPY
                    cpu_SR[FLAGS_C] <= (cpu_Y >= bus_dout) ? 1'b1 : 1'b0;
                    cpu_SR[FLAGS_Z] <= (cpu_Y == bus_dout) ? 1'b1 : 1'b0;
                    cpu_SR[FLAGS_N] <= (cpu_Y < bus_dout) ? 1'b1 : 1'b0;
                end
            endcase
            fetch_next();
        end
    end
    endtask

    // retire reg based INC/DEC
    task retire_incdec;
    input [7:0] val;
    begin
        fetch_next();
        cpu_SR[FLAGS_Z] <= (val == 0) ? 1'b1 : 1'b0;
        cpu_SR[FLAGS_N] <= val[7];
    end
    endtask

    // retire rmw based INC/DEC
    task retire_incdec_rmw;
    input [2:0] op3;
    begin
        if (rhs_done) begin
            rmw_cycle <= rmw_cycle + 1'b1;
            if (rmw_cycle == 3) begin
                fetch_next();
            end else  if (rmw_cycle == 2 && ~op3[1]) begin
                fetch_next();
            end else if (rmw_cycle == 1) begin
                // update flags 
                cpu_SR[FLAGS_N] <= bus_din[7];
                cpu_SR[FLAGS_Z] <= (bus_din == 0) ? 1'b1 : 1'b0;
                bus_wr_en       <= 1'b1;
            end else if (rmw_cycle == 0) begin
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
            rmw_cycle <= rmw_cycle + 1'b1;
            case (rmw_cycle)
            0: begin // address hi byte
                opcode_addr <= {8'h00, bus_dout}; // store lo byte
                bus_addr    <= bus_addr + 1'b1;
                bus_oe      <= 1'b1;
            end
            1: begin  // load hi byte
                bus_addr    <= {bus_dout, opcode_addr[7:0]};
                cpu_PC      <= {bus_dout, opcode_addr[7:0]};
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
                cpu_PC   <= cpu_PC + 1'b1;
            end
            1: begin                                  // load from ZP
                bus_addr <= {8'h00, bus_dout};
                bus_oe   <= 1'b1;
            end
            2: begin                                 // load branch target
                bbr_tmp  <= bus_dout;
                bus_addr <= cpu_PC + 1'b1;
                bus_oe   <= 1'b1;
                cpu_PC   <= cpu_PC + 1'b1;
            end
            3: begin
                if (bbr_tmp[opcode_ea[6:4]] == opcode_ea[7]) begin
                    // take branch
                    opcode_addr <= cpu_PC;  // save old PC
                    cpu_PC      <= cpu_PC + {{8{bus_dout[7]}}, bus_dout} + 1'b1;
                end else begin
                    cpu_PC <= cpu_PC + 1'b1;
                end
            end
            4, 5, 6: begin                          // jump PC
                if (bbr_tmp[opcode_ea[6:4]] == opcode_ea[7]) begin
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
            rmw_cycle <= rmw_cycle + 1'b1;
            case (rmw_cycle)
                0: begin  // latch hi, push hi PC (we advanced one byte to read lo already)
                    opcode_addr <= {bus_dout, opcode_addr[7:0]};
                    bus_addr    <= 16'h0100 + cpu_SP;
                    bus_wr_en   <= 1;
                    bus_din     <= cpu_PC[15:8];
                    cpu_SP      <= cpu_SP - 1'b1;
                end
                1: begin // push lo PC
                    bus_addr    <= 16'h0100 + cpu_SP;
                    bus_wr_en   <= 1;
                    bus_din     <= cpu_PC[7:0];
                    cpu_SP      <= cpu_SP - 1'b1;
                end
                2: begin // retire relocation
                    cpu_PC      <= opcode_addr;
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
                0: cpu_A <= bus_dout;
                1: cpu_X <= bus_dout;
                2: cpu_Y <= bus_dout;
            endcase
            cpu_SR[FLAGS_N] <= bus_dout[7];
            cpu_SR[FLAGS_Z] <= (bus_dout == 0) ? 1'b1 : 1'b0;
        end
    end
    endtask    

// *** LSR ***
    // retire an LSR A opcode
    task retire_lsr;
    begin
        if (rhs_done) begin
            fetch_next();
            cpu_A  <= alu_lsr_out;
            cpu_SR <= alu_lsr_flags;
        end
    end
    endtask

    // retire an LSR RMW opcode
    task retire_lsr_rmw;
    input [2:0] op3;
    begin
        if (rhs_done) begin
            rmw_cycle <= rmw_cycle + 1'b1;
            if (rmw_cycle == 3) begin
                fetch_next();
            end else if (rmw_cycle == 2 && op3[0]) begin
                fetch_next();
            end else if (rmw_cycle == 1) begin
                bus_wr_en <= 1'b1;
            end else if (rmw_cycle == 0) begin
                // store value
                bus_addr  <= opcode_addr;
                bus_din   <= alu_lsr_out;
                cpu_SR    <= alu_lsr_flags;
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
                    cpu_SP    <= cpu_SP - 1'b1;
                end
                2: begin
                    fetch_next();
                end
            endcase
        end else begin
            // POP
            case (bus_cycle)
                0: begin // advance SP
                    cpu_SP <= cpu_SP + 1'b1;
                end
                1: begin // issue read
                    bus_addr <= 16'h0100 + cpu_SP;
                    bus_oe   <= 1'b1;
                end
                2: begin
                    case (op3[1:0])
                        0: cpu_A  <= bus_dout;
                        1: cpu_SR <= bus_dout & ~((1<<FLAGS_B) | 8'h20);
                        2: cpu_X  <= bus_dout;
                        3: cpu_Y  <= bus_dout;
                    endcase
                    if (op3[1:0] != 1) begin
                        cpu_SR[FLAGS_N] <= bus_dout[7];
                        cpu_SR[FLAGS_Z] <= (bus_dout == 0) ? 1'b1 : 1'b0;
                    end
                end
                3: begin
                    fetch_next();
                end
            endcase
        end
    end
    endtask

// *** ROL ***
    // retire an ROL A opcode
    task retire_rol;
    begin
        if (rhs_done) begin
            fetch_next();
            cpu_A  <= alu_rol_out;
            cpu_SR <= alu_rol_flags;
        end
    end
    endtask

    // retire an LSR RMW opcode
    task retire_rol_rmw;
    input delay;
    begin
        if (rhs_done) begin
            rmw_cycle <= rmw_cycle + 1'b1;
            if (rmw_cycle == 3) begin
                fetch_next();
            end else if (rmw_cycle == 2 && !delay) begin
                fetch_next();
            end else if (rmw_cycle == 1) begin
                bus_wr_en <= 1'b1;
            end else if (rmw_cycle == 0) begin
                // store value
                bus_addr  <= opcode_addr;
                bus_din   <= alu_rol_out;
                cpu_SR    <= alu_rol_flags;
            end
        end
    end
    endtask

// *** ROR ***
    // retire an ROR A opcode
    task retire_ror;
    begin
        if (rhs_done) begin
            fetch_next();
            cpu_A  <= alu_ror_out;
            cpu_SR <= alu_ror_flags;
        end
    end
    endtask

    // retire an LSR RMW opcode
    task retire_ror_rmw;
    input delay;
    begin
        if (rhs_done) begin
            rmw_cycle <= rmw_cycle + 1'b1;
            if (rmw_cycle == 3) begin
                fetch_next();
            end else if (rmw_cycle == 2 && !delay) begin
                fetch_next();
            end else if (rmw_cycle == 1) begin
                bus_wr_en <= 1'b1;
            end else if (rmw_cycle == 0) begin
                // store value
                bus_addr  <= opcode_addr;
                bus_din   <= alu_ror_out;
                cpu_SR    <= alu_ror_flags;
            end
        end
    end
    endtask

// *** RTS/RTI ***
    task retire_rts;
    begin
        case (bus_cycle)
        0: begin // preincrement SP
            cpu_SP      <= cpu_SP + 1'b1;
        end
        1: begin // fetch lo byte 
            bus_addr    <= 16'h0100 + cpu_SP;
            bus_oe      <= 1'b1;
            cpu_SP      <= cpu_SP + 1'b1;
        end
        2: begin // latch lo byte fetch hi
            bus_addr    <= bus_addr + 1'b1;
            bus_oe      <= 1'b1;
            opcode_addr <= { 8'h00, bus_dout };
        end
        3: begin // latch hi byte
            cpu_PC <= { bus_dout, opcode_addr[7:0] }; // next_PC - 1 is what is pushed 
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
            cpu_SP      <= cpu_SP + 1'b1;
        end
        1: begin // fetch flags
            bus_addr    <= 16'h0100 + cpu_SP;
            bus_oe      <= 1'b1;
            cpu_SP      <= cpu_SP + 1'b1;
        end
        2: begin // latch lo byte fetch hi
            bus_addr    <= bus_addr + 1'b1;
            bus_oe      <= 1'b1;
            cpu_SP      <= cpu_SP + 1'b1;
            cpu_SR      <= bus_dout & 8'b1100_1111;
        end
        3: begin // latch hi byte
            bus_addr    <= bus_addr + 1'b1;
            bus_oe      <= 1'b1;
            opcode_addr <= { 8'h00, bus_dout };
        end
        4: begin // increment PC
            cpu_PC      <= { bus_dout, opcode_addr[7:0] } - 1'b1; //fetch_next increments PC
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
            cpu_A  <= alu_sbc_out;
            cpu_SR <= alu_sbc_flags;
        end
    end
    endtask

// *** STORES ***
    task retire_store;
    input [2:0] op3;
    begin
        if (addr_done) begin
            rmw_cycle <= rmw_cycle + 1'b1;
            case (rmw_cycle)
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
                cpu_SR[FLAGS_N] <= val[7];
                cpu_SR[FLAGS_Z] <= (val == 0) ? 1'b1 : 1'b0;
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
            cpu_SP          <= cpu_SP - 1'b1;
        end
        2: begin // write lo PC
            bus_addr        <= 16'h0100 + cpu_SP;
            bus_din         <= opcode_addr[7:0];
            bus_wr_en       <= 1'b1;
            cpu_SP          <= cpu_SP - 1'b1;
        end
        3: begin // write SR | 0x20|0x10
            bus_addr        <= 16'h0100 + cpu_SP;
            bus_din         <= cpu_SR | 8'b0011_0000;
            bus_wr_en       <= 1'b1;
            cpu_SP          <= cpu_SP - 1'b1;
            cpu_SR[FLAGS_I] <= 1'b1;
            cpu_SR[FLAGS_D] <= 1'b0; // clear D inside IRQ handler
        end
        4: begin // read vector at FFFE
            bus_addr        <= 16'hFFFE;
            bus_oe          <= 1'b1;
        end
        5: begin // read lo
            bus_addr        <= bus_addr + 1'b1;
            bus_oe          <= 1'b1;
            cpu_PC[7:0]     <= bus_dout;
        end
        6: begin // read hi
            bus_addr        <= {bus_dout, cpu_PC[7:0]};
            bus_oe          <= 1'b1;
            cpu_PC[15:8]    <= bus_dout;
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
            cpu_PC      <= cpu_PC + 1'b1;
        end
        1: begin // fetch from ZP
            opcode_addr <= {8'h00, bus_dout};
            bus_addr    <= {8'h00, bus_dout};
            bus_oe      <= 1'b1;
        end
        2: begin // modify
            bus_din                 <= bus_dout;
            bus_din[opcode_ea[6:4]] <= opcode_ea[7];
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
            rmw_cycle <= rmw_cycle + 1'b1;
            case (rmw_cycle)
            0: begin
                cpu_SR[FLAGS_Z] <= ((cpu_A & bus_dout) == 0) ? 1'b1 : 1'b0;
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
