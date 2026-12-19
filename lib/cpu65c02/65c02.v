`default_nettype none
`timescale 1ns/1ps

module cpu_65c02(
    input wire clk,

    // Interrupts
    input wire rst_n,               // reset   
    input wire nmi_n,               // non maskable interrupt
    input wire irq_n,               // normal IRQ

    // bus
    output reg [15:0] bus_addr,     // address
    output reg [7:0]  bus_din,      // cpu output to the bus
    input wire [7:0]  bus_dout,     // bus output to the cpu
    output reg        bus_wr_en,    // write enable
    output reg        bus_oe        // output (read) enable
);

    // ISA state
    reg [7:0]  cpu_A;               // accumulator
    reg [7:0]  cpu_X;               // X register
    reg [7:0]  cpu_Y;               // Y register
    reg [7:0]  cpu_SP;              // Stack pointer
    reg [15:0] cpu_PC;              // PC address 
    reg [7:0]  cpu_SR;              // status register

    // FSM state
    reg [2:0]  bus_cycle;           // which cycle of the opcode are we
    reg [7:0]  opcode_l;            // latched opcode
    reg [7:0]  opcode_ea;           // effective opcode (cycle 0 uses bus_dout)
    reg [15:0] opcode_addr;         // addr produced during opcode 
    reg        rhs_done;            // have we fetched the RHS yet
    reg [1:0]  rmw_cycle;           // which cycle of the write back are we in?

    // TODO: per opcode class output "next" nets
    reg [7:0]  alu_adc_out;         // A output
    reg [7:0]  alu_adc_flags;       // SR output
    reg [7:0]  alu_and_out;         // A output
    reg [7:0]  alu_and_flags;       // SR output
    reg [7:0]  alu_eor_out;         // A output
    reg [7:0]  alu_eor_flags;       // SR output
    reg [7:0]  alu_or_out;          // A output
    reg [7:0]  alu_or_flags;        // SR output
    reg [7:0]  alu_asl_out;         // A output
    reg [7:0]  alu_asl_flags;       // SR output
    reg [7:0]  alu_bit_flags;       // SR output

    reg [8:0]  alu_tmp;
    reg [7:0]  bbr_tmp;
    reg        branch_taken;

    // flags
    localparam
        FLAGS_N = 7,
        FLAGS_V = 6,
        FLAGS_B = 4,
        FLAGS_D = 3,
        FLAGS_I = 2,
        FLAGS_Z = 1,
        FLAGS_C = 0;

    // drive opcode_ea
    always @(*) begin
        opcode_ea = opcode_l;
        if (bus_cycle == 0) begin
            opcode_ea = bus_dout;
        end
    end

    // **** ALU *****
    always @(*) begin
        // ADC
        if (cpu_SR[FLAGS_D]) begin
            // handle BCD math...
            alu_tmp = cpu_A[3:0] + bus_dout[3:0] + cpu_SR[FLAGS_C];
            if (alu_tmp > 9) begin
                alu_adc_out[3:0] = alu_tmp - 5'd10;
                alu_tmp[0]       = 1;
            end else begin
                alu_adc_out[3:0] = alu_tmp;
                alu_tmp[0]       = 0;
            end
            alu_tmp       = cpu_A[7:4] + bus_dout[7:4] + alu_tmp[0];
            alu_adc_flags = cpu_SR; // copy all by default
            if (alu_tmp > 9) begin
                alu_adc_out[7:4]       = alu_tmp - 5'd10;
                alu_adc_flags[FLAGS_C] = 1'b1;
            end else begin
                alu_adc_out[7:4]       = alu_tmp;
                alu_adc_flags[FLAGS_C] = 1'b0;
            end
            // set NZ
            alu_adc_flags[FLAGS_N] = alu_tmp[7];
            alu_adc_flags[FLAGS_Z] = (alu_tmp[7:0] == 0) ? 1'b1 : 1'b0;
        end else begin
            // normal math for real people...
            alu_tmp                = cpu_A + bus_dout + cpu_SR[FLAGS_C];
            alu_adc_out            = alu_tmp[7:0];
            alu_adc_flags          = cpu_SR; // copy all by default
            // TODO: we can probably common the flags settings between various opcode classes
            alu_adc_flags[FLAGS_C] = alu_tmp[8];
            alu_adc_flags[FLAGS_N] = alu_tmp[7];
            alu_adc_flags[FLAGS_Z] = (alu_tmp[7:0] == 0) ? 1'b1 : 1'b0;
            alu_adc_flags[FLAGS_V] = (cpu_A[7] ^ bus_dout[7] ^ 1) & (cpu_A[7] ^ alu_adc_out[7]);
        end

        // AND
        alu_and_out   = cpu_A & bus_dout;
        alu_and_flags = cpu_SR;
        alu_and_flags[FLAGS_N] = alu_and_out[7];
        alu_and_flags[FLAGS_Z] = (alu_and_out == 0) ? 1'b1 : 1'b0;

        // EOR
        alu_eor_out   = cpu_A ^ bus_dout;
        alu_eor_flags = cpu_SR;
        alu_eor_flags[FLAGS_N] = alu_eor_out[7];
        alu_eor_flags[FLAGS_Z] = (alu_eor_out == 0) ? 1'b1 : 1'b0;

        // OR
        alu_or_out   = cpu_A | bus_dout;
        alu_or_flags = cpu_SR;
        alu_or_flags[FLAGS_N] = alu_or_out[7];
        alu_or_flags[FLAGS_Z] = (alu_or_out == 0) ? 1'b1 : 1'b0;

        // ASL
        alu_asl_flags = cpu_SR;
        if (opcode_ea == 8'h0A) begin
            alu_asl_flags[FLAGS_C] = cpu_A[7];
            alu_asl_out            = {cpu_A[6:0], 1'b0};
        end else begin
            alu_asl_flags[FLAGS_C] = bus_dout[7];
            alu_asl_out            = {bus_dout[6:0], 1'b0};
        end
        alu_asl_flags[FLAGS_N] = alu_asl_out[7];
        alu_asl_flags[FLAGS_Z] = (alu_asl_out == 0) ? 1'b1 : 1'b0;

        // BIT
        alu_bit_flags          = cpu_SR;
        alu_tmp                = cpu_A & bus_dout;
        alu_bit_flags[FLAGS_Z] = (alu_tmp == 0) ? 1'b1 : 1'b0;
        alu_bit_flags[FLAGS_N] = alu_tmp[7];
        alu_bit_flags[FLAGS_V] = alu_tmp[6];
    end

    // main core
    always @(posedge clk) begin
        bus_cycle <= bus_cycle + 1'b1;
        bus_wr_en <= 1'b0;
        bus_oe    <= 1'b0;
        rmw_cycle <= 1'b0;

        if (~rst_n) begin
            // we're in reset so we effective start a JMP opcode at $FFFB reading the 
            // abs16 from $FFFC.$FFFD
            opcode_l        <= 8'h4C;             // JMP abs16
            rhs_done        <= 1'b0;
            cpu_SP          <= 8'hFF;             // SP == FF
            cpu_X           <= 8'h00;             // X = 0
            cpu_Y           <= 8'h00;             // Y = 0
            cpu_A           <= 8'h00;             // A = 0
            cpu_SR          <= 8'h00;             // clear flags (TODO real values!!!)
            cpu_SR[FLAGS_D] <= 1'b1;              // Decimal mode is POR default
            cpu_PC          <= 16'hFFFC;          // we already "read" the JMP opcode

            bus_cycle       <= 1;                 // start on cycle 1 of the JMP
            bus_addr        <= 16'hFFFC;          // start bus read of first byte
            bus_oe          <= 1'b1;
        end else begin
            // main core execution
            if (bus_cycle == 0) begin
                opcode_l     <= bus_dout;         // latch the opcode
                branch_taken <= 1'b0;             // reset branch taken flag
            end

            case (opcode_ea)
            // **** ADC opcodes ****
                8'h72: begin rhs_zp_ind(); retire_adc(); end // ADC ($zp)
                8'h69: begin rhs_imm();    retire_adc(); end // ADC #imm
                8'h65: begin rhs_zp();     retire_adc(); end // ADC $zp
                8'h75: begin rhs_zpx();    retire_adc(); end // ADC zp,X
                8'h6D: begin rhs_abs16();  retire_adc(); end // ADC $oper
                8'h7D: begin rhs_absx(1);  retire_adc(); end // ADC $oper,X
                8'h79: begin rhs_absy(1);  retire_adc(); end // ADC $oper,Y
                8'h61: begin rhs_indx();   retire_adc(); end // ADC ($oper,X)
                8'h71: begin rhs_indy();   retire_adc(); end // ADC ($oper),Y

            // **** AND opcodes ****
                8'h32: begin rhs_zp_ind(); retire_and(); end // AND ($zp)
                8'h29: begin rhs_imm();    retire_and(); end // AND #imm
                8'h25: begin rhs_zp();     retire_and(); end // AND $zp
                8'h35: begin rhs_zpx();    retire_and(); end // AND zp,X
                8'h2D: begin rhs_abs16();  retire_and(); end // AND $oper
                8'h3D: begin rhs_absx(1);  retire_and(); end // AND $oper,X
                8'h39: begin rhs_absy(1);  retire_and(); end // AND $oper,Y
                8'h21: begin rhs_indx();   retire_and(); end // AND ($oper,X)
                8'h31: begin rhs_indy();   retire_and(); end // AND ($oper),Y

            // **** ASL opcodes ****
                8'h0A: begin rhs_done <= 1'b1; retire_asl(); end // ASL A
                8'h06: begin rhs_zp();     retire_asl_rmw(); end // ASL $zp
                8'h16: begin rhs_zpx();    retire_asl_rmw(); end // ASL zp,X
                8'h0E: begin rhs_abs16();  retire_asl_rmw(); end // ASL $oper
                8'h1E: begin rhs_absx(1);  retire_asl_rmw(); end // ASL $oper,X

            // **** BBR/BBS instructions ****
                8'h0F,8'h1F,8'h2F,8'h3F,8'h4F,8'h5F,8'h6F,8'h7F,
                8'h8F,8'h9F,8'hAF,8'hBF,8'hCF,8'hDF,8'hEF,8'hFF: begin
                    execute_bbrbbs();
                end

            // **** BIT ****
                8'h24: begin rhs_zp();     retire_bit(); end // BIT $zp
                8'h2C: begin rhs_abs16();  retire_bit(); end // BIT $oper
                8'h89: begin rhs_imm();    retire_bit(); end // BIT #oper
                8'h3C: begin rhs_absx(1);  retire_bit(); end // BIT oper,X
                8'h34: begin rhs_zpx();    retire_bit(); end // BIT zp,X

            // **** BRK **** (TODO!)

            // **** BRA ****
                8'h80: begin // BRA
                    branch_taken <= 1'b1; rhs_imm(); retire_branch();
                end
                8'h90: begin // BCC
                    branch_taken <= ~cpu_SR[FLAGS_C]; rhs_imm(); retire_branch();
                end
                8'hB0: begin // BCS
                    branch_taken <= cpu_SR[FLAGS_C];  rhs_imm(); retire_branch();
                end
                8'hF0: begin // BEQ
                    branch_taken <= cpu_SR[FLAGS_Z];  rhs_imm(); retire_branch();
                end
                8'hD0: begin // BNE
                    branch_taken <= ~cpu_SR[FLAGS_Z]; rhs_imm(); retire_branch();
                end
                8'h30: begin // BMI
                    branch_taken <= cpu_SR[FLAGS_N];  rhs_imm(); retire_branch();
                end
                8'h10: begin // BPL
                    branch_taken <= ~cpu_SR[FLAGS_N]; rhs_imm(); retire_branch();
                end
                8'h70: begin // BVS
                    branch_taken <= cpu_SR[FLAGS_V];  rhs_imm(); retire_branch();
                end
                8'h50: begin // BVC
                    branch_taken <= ~cpu_SR[FLAGS_V]; rhs_imm(); retire_branch();
                end

                8'h18: begin // CLC
                    cpu_SR[FLAGS_C] <= 1'b0;
                    if (bus_cycle == 1) begin
                        fetch_next();
                    end
                end
                8'hD8: begin // CLD
                    cpu_SR[FLAGS_D] <= 1'b0;
                    if (bus_cycle == 1) begin
                        fetch_next();
                    end
                end
                8'h58: begin // CLI
                    cpu_SR[FLAGS_I] <= 1'b0;
                    if (bus_cycle == 1) begin
                        fetch_next();
                    end
                end
                8'hB8: begin // CLV
                    cpu_SR[FLAGS_V] <= 1'b0;
                    if (bus_cycle == 1) begin
                        fetch_next();
                    end
                end

            // CMP opcodes
                8'hD2: begin rhs_zp_ind(); retire_cmp(cpu_A); end // CMP ($zp)
                8'hC9: begin rhs_imm();    retire_cmp(cpu_A); end // CMP #oper
                8'hC5: begin rhs_zp();     retire_cmp(cpu_A); end // CMP $zp
                8'hD5: begin rhs_zpx();    retire_cmp(cpu_A); end // CMP zp,X
                8'hCD: begin rhs_abs16();  retire_cmp(cpu_A); end // CMP $oper
                8'hDD: begin rhs_absx(1);  retire_cmp(cpu_A); end // CMP $oper,X
                8'hD9: begin rhs_absy(1);  retire_cmp(cpu_A); end // CMP $oper,Y
                8'hC1: begin rhs_indx();   retire_cmp(cpu_A); end // CMP ($oper,X)
                8'hD1: begin rhs_indy();   retire_cmp(cpu_A); end // CMP ($oper),Y

                8'hE0: begin rhs_imm();    retire_cmp(cpu_X); end // CPX #oper
                8'hE4: begin rhs_zp();     retire_cmp(cpu_X); end // CPX $zp
                8'hEC: begin rhs_abs16();  retire_cmp(cpu_X); end // CPX $oper

                8'hC0: begin rhs_imm();    retire_cmp(cpu_Y); end // CPY #oper
                8'hC4: begin rhs_zp();     retire_cmp(cpu_Y); end // CPY $zp
                8'hCC: begin rhs_abs16();  retire_cmp(cpu_Y); end // CPY $oper

            // DEC/INCs (I haven't tesed anything beyond this point!!!)
                8'h3A: begin // DEC A
                    if (bus_cycle == 1) begin
                        cpu_A <= cpu_A - 1'b1;
                        retire_incdec(cpu_A - 1'b1);
                    end
                end
                8'hCA: begin // DEX
                    if (bus_cycle == 1) begin
                        cpu_X <= cpu_X - 1'b1;
                        retire_incdec(cpu_X - 1'b1);
                    end
                end
                8'h88: begin // DEY
                    if (bus_cycle == 1) begin
                        cpu_Y <= cpu_Y - 1'b1;
                        retire_incdec(cpu_Y - 1'b1);
                    end
                end
                8'h1A: begin // INC A
                    if (bus_cycle == 1) begin
                        cpu_A <= cpu_A + 1'b1;
                        retire_incdec(cpu_A + 1'b1);
                    end
                end
                8'hE8: begin // INX
                    if (bus_cycle == 1) begin
                        cpu_X <= cpu_X - 1'b1;
                        retire_incdec(cpu_X + 1'b1);
                    end
                end
                8'hC8: begin // INY
                    if (bus_cycle == 1) begin
                        cpu_Y <= cpu_Y - 1'b1;
                        retire_incdec(cpu_Y + 1'b1);
                    end
                end
                8'hC6: begin rhs_zp();    retire_incdec_rmw(8'hFF); end // DEC $zp
                8'hD6: begin rhs_zpx();   retire_incdec_rmw(8'hFF); end // DEC $zp,X
                8'hCE: begin rhs_abs16(); retire_incdec_rmw(8'hFF); end // DEC $oper
                8'hDE: begin rhs_absx(1); retire_incdec_rmw(8'hFF); end // DEC $oper,X
                8'hE6: begin rhs_zp();    retire_incdec_rmw(8'h01); end // INC $zp
                8'hF6: begin rhs_zpx();   retire_incdec_rmw(8'h01); end // INC $zp,X
                8'hEE: begin rhs_abs16(); retire_incdec_rmw(8'h01); end // INC $oper
                8'hFE: begin rhs_absx(1); retire_incdec_rmw(8'h01); end // INC $oper,X

            // *** EOR ***
                8'h52: begin rhs_zp_ind(); retire_eor(); end // EOR ($zp)
                8'h49: begin rhs_imm();    retire_eor(); end // EOR #oper
                8'h45: begin rhs_zp();     retire_eor(); end // EOR $zp
                8'h55: begin rhs_zpx();    retire_eor(); end // EOR $zp,X
                8'h4D: begin rhs_abs16();  retire_eor(); end // EOR $oper
                8'h5D: begin rhs_absx(1);  retire_eor(); end // EOR $oper,X
                8'h59: begin rhs_absy(1);  retire_eor(); end // EOR $oper,Y
                8'h41: begin rhs_indx();   retire_eor(); end // EOR ($oper,X)
                8'h51: begin rhs_indy();   retire_eor(); end // EOR ($oper),Y

                8'h7C: begin // JMP (abs,X)
                    rhs_absx(1); retire_indirect_jmp();
                end
                8'h6C: begin // JMP ($oper)
                    rhs_abs16(); retire_indirect_jmp();
                end
                8'h4C: begin // JMP abs16
                    rhs_jmp16();
                    if (rhs_done) begin
                        // fetch from new address
                        bus_cycle <= 0;
                        rhs_done  <= 0;
                        bus_addr  <= {bus_dout, opcode_addr[7:0]}; // new PC
                        bus_oe    <= 1'b1;
                        // setup new PC 
                        cpu_PC    <= {bus_dout, opcode_addr[7:0]}; // new PC
                    end
                end

            // *** OR ***
                8'h12: begin rhs_zp_ind(); retire_or(); end // ORA ($zp)
                8'h09: begin rhs_imm();    retire_or(); end // ORA #oper
                8'h05: begin rhs_zp();     retire_or(); end // ORA $zp
                8'h15: begin rhs_zpx();    retire_or(); end // ORA $zp,X
                8'h0D: begin rhs_abs16();  retire_or(); end // ORA $oper
                8'h1D: begin rhs_absx(1);  retire_or(); end // ORA $oper,X
                8'h19: begin rhs_absy(1);  retire_or(); end // ORA $oper,Y
                8'h01: begin rhs_indx();   retire_or(); end // ORA ($oper,X)
                8'h11: begin rhs_indy();   retire_or(); end // ORA ($oper),Y

                default: begin
                    fetch_next();                // default is just jump to the next byte
                end
            endcase
        end            
    end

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
    begin
        if (rhs_done) begin
            rmw_cycle <= rmw_cycle + 1'b1;
            if (rmw_cycle == 2) begin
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
    begin
        if (rhs_done) begin
            fetch_next();
            cpu_SR <= alu_bit_flags;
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
                        bus_cycle <= 0;
                    end
                end else begin
                    bus_oe    <= 1'b1;
                    rhs_done  <= 1'b0;
                    bus_cycle <= 0;
                end
            end
        end
    end
    endtask

    // retire CMP/CPX/CPY instructions
    task retire_cmp;
    input [7:0] lhs;
    begin
        if (rhs_done) begin
            cpu_SR[FLAGS_C] <= (lhs >= bus_dout) ? 1'b1 : 1'b0;
            cpu_SR[FLAGS_Z] <= (lhs == bus_dout) ? 1'b1 : 1'b0;
            cpu_SR[FLAGS_N] <= (lhs < bus_dout) ? 1'b1 : 1'b0;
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
    input [7:0] delta;
    begin
        if (rhs_done) begin
            rmw_cycle <= rmw_cycle + 1'b1;
            if (rmw_cycle == 2) begin
                fetch_next();
            end else if (rmw_cycle == 1) begin
                // update flags 
                cpu_SR[FLAGS_N] <= bus_din[7];
                cpu_SR[FLAGS_Z] <= (bus_din == 0) ? 1'b1 : 1'b0;
                bus_wr_en       <= 1'b1;
            end else if (rmw_cycle == 0) begin
                // store value
                bus_addr  <= opcode_addr;
                bus_din   <= bus_dout + delta;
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
                bus_oe      <= 1'b1;
                bus_cycle   <= 0;
                cpu_PC      <= {bus_dout, opcode_addr[7:0]};
                rhs_done    <= 1'b0;
            end
            endcase
        end
    end
    endtask

// common RHS tasks
    // produce RHS for 8-bit imm
    task rhs_imm;
    begin
        case (bus_cycle)
            0: begin // fetch imm
                bus_addr <= cpu_PC + 1'b1;
                bus_oe   <= 1'b1;
                cpu_PC   <= cpu_PC + 1'b1;
                rhs_done <= 1'b1;
            end
        endcase
    end
    endtask

    // produce RHS for $zp
    task rhs_zp;
    begin
        case (bus_cycle)
            0: begin // fetch ZP offset
                bus_addr    <= cpu_PC + 1'b1;          // read ZP address
                bus_oe      <= 1'b1;
                cpu_PC      <= cpu_PC + 1'b1;          // advance PC 
            end
            1: begin // fetch ZP byte
                bus_addr    <= {8'h00, bus_dout};
                opcode_addr <= {8'h00, bus_dout};
                bus_oe      <= 1'b1;
                rhs_done    <= 1'b1;
            end
        endcase
    end
    endtask

    // produces RHS for $zp,X
    task rhs_zpx;
    begin
        case (bus_cycle)
            0: begin // fetch ZP offset
                bus_addr          <= cpu_PC + 1'b1;          // read ZP address
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;          // advance PC 
            end
            // address gen cycle to be accurate
            1: begin
                // latch (zp)+X
                opcode_addr[15:8] <= 8'h00;
                opcode_addr[7:0]  <= bus_dout + cpu_X;
            end
            2: begin // fetch ZP+x byte
                bus_addr          <= {8'h00, opcode_addr[7:0]};
                opcode_addr       <= {8'h00, opcode_addr[7:0]};
                bus_oe            <= 1'b1;
                rhs_done          <= 1'b1;
            end
        endcase
    end
    endtask

    // produce RHS for indirect via ZP ($zp)
    // this loads a 16-bit pointer in ZP at the IMM following opcode address then loads it
    task rhs_zp_ind;
    begin
        case (bus_cycle)
            0: begin // fetch ZP offset
                bus_addr          <= cpu_PC + 1'b1;          // read ZP address
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;          // advance PC 
            end
            1: begin // fetch lo byte
                bus_addr          <= {8'h00, bus_dout};      // read ZP indirectly from pointer
                bus_oe            <= 1'b1;
            end
            2: begin // fetch hi byte
                opcode_addr[15:8] <= 8'h00;
                opcode_addr[7:0]  <= bus_dout;           // save lo byte
                bus_addr          <= (bus_addr + 1'b1) & 8'hFF;   // advance to hi byte
                bus_oe            <= 1'b1;
            end
            3: begin // now fetch rhs
                bus_addr          <= {bus_dout, opcode_addr[7:0]};
                opcode_addr       <= {bus_dout, opcode_addr[7:0]};
                bus_oe            <= 1'b1;
                rhs_done          <= 1'b1;
            end
        endcase
    end
    endtask

    // produce a 8-bit value from 16-bit abs address
    task rhs_abs16;
    begin
        case (bus_cycle)
            0: begin
                bus_addr          <= cpu_PC + 1'b1;      // PC points to the opcode byte
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;
            end
            1: begin
                bus_addr          <= bus_addr + 1'b1;
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;
                opcode_addr[15:8] <= 0;
                opcode_addr[7:0]  <= bus_dout;           // latch the lower byte of the abs16
            end
            2: begin
                bus_addr          <= {bus_dout, opcode_addr[7:0]};
                opcode_addr       <= {bus_dout, opcode_addr[7:0]};
                bus_oe            <= 1'b1;
                rhs_done          <= 1'b1;               // bus_dout is the rhs next
            end
        endcase
    end
    endtask

    // produce a 8-bit value from 16-bit abs,X address
    // if abs + X crosses a page (256 byte) boundary we need to consume an
    // extra cycle
    task rhs_absx;
    input penalty;
    begin
        case (bus_cycle)
            0: begin
                bus_addr          <= cpu_PC + 1'b1;      // PC points to the opcode byte
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;
            end
            1: begin
                bus_addr          <= bus_addr + 1'b1;
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;
                opcode_addr[15:8] <= 0;
                opcode_addr[7:0]  <= bus_dout;           // latch the lower byte of the abs16
            end
            2: begin
                bus_addr          <= {bus_dout, opcode_addr[7:0]} + cpu_X;
                opcode_addr       <= {bus_dout, opcode_addr[7:0]} + cpu_X;
                if (~penalty || ({1'b0, opcode_addr[7:0]} + cpu_X) < 9'd256) begin
                    bus_oe        <= 1'b1;
                    rhs_done      <= 1'b1;               // bus_dout is the rhs next
                end
            end
            3: begin                                     // 1 cycle penalty for crossing page
                bus_oe            <= 1'b1;
                rhs_done          <= 1'b1;               // bus_dout is the rhs next
            end
        endcase
    end
    endtask

    // produce a 8-bit value from 16-bit abs,Y address
    // if abs + Y crosses a page (256 byte) boundary we need to consume an
    // extra cycle
    task rhs_absy;
    input penalty;
    begin
        case (bus_cycle)
            0: begin
                bus_addr          <= cpu_PC + 1'b1;      // PC points to the opcode byte
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;
            end
            1: begin
                bus_addr          <= bus_addr + 1'b1;
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;
                opcode_addr[15:8] <= 0;
                opcode_addr[7:0]  <= bus_dout;           // latch the lower byte of the abs16
            end
            2: begin
                bus_addr          <= {bus_dout, opcode_addr[7:0]} + cpu_Y;
                opcode_addr       <= {bus_dout, opcode_addr[7:0]} + cpu_Y;
                if (~penalty || ({1'b0, opcode_addr[7:0]} + cpu_Y) < 9'd256) begin
                    bus_oe        <= 1'b1;
                    rhs_done      <= 1'b1;               // bus_dout is the rhs next
                end
            end
            3: begin                                     // 1 cycle penalty for crossing page
                bus_oe            <= 1'b1;
                rhs_done          <= 1'b1;               // bus_dout is the rhs next
            end
        endcase
    end
    endtask

    // produce RHS for ($oper,X) addressing
//	cpu6502_count(6);
//	return cache_read_word((cache_read_byte(cpu6502.regPC++) + cpu6502.regX) & 0xFF);
    task rhs_indx;
    begin
        case (bus_cycle)
        0: begin // read $oper
            bus_addr    <= cpu_PC + 1'b1;
            bus_oe      <= 1'b1;
            cpu_PC      <= cpu_PC + 1'b1;
        end
        1: begin // read lo byte of 16-bit at $oper + X from ZP
            bus_addr    <= (bus_dout + cpu_X) & 8'hFF;
            bus_oe      <= 1'b1;
        end
        2: begin // read hi byte and latch lo byte
            opcode_addr <= {8'h00, bus_dout};
            bus_addr    <= (bus_addr + 1'b1) & 8'hFF;
            bus_oe      <= 1'b1;
        end
        3: begin // latch address
            bus_addr    <= {bus_dout, opcode_addr[7:0]};
            opcode_addr <= {bus_dout, opcode_addr[7:0]};
        end
        4: begin // now read from 16-bit pointer
            bus_oe      <= 1'b1;
            rhs_done    <= 1'b1;
        end
        endcase
    end
    endtask

    // produce RHS for ($oper),Y addressing
    task rhs_indy;
    begin
        case (bus_cycle)
            0: begin
                bus_addr          <= cpu_PC + 1'b1;      // load ZP address
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;
            end
            1: begin
                bus_addr          <= {8'h00, bus_dout};  // start load lo byte of address
                bus_oe            <= 1'b1;
                opcode_addr[15:8] <= 8'h00;
                opcode_addr[7:0]  <= bus_dout + 1'b1;    // latch hi byte address
            end
            2: begin
                bus_addr          <= opcode_addr;        // load hi byte
                bus_oe            <= 1'b1; 
                opcode_addr[7:0]  <= bus_dout;           // latch lo byte
            end
            3: begin
                bus_addr          <= {bus_dout, opcode_addr[7:0]} + cpu_Y; // address of RHS
                opcode_addr       <= {bus_dout, opcode_addr[7:0]} + cpu_Y; // address of RHS
                if (({1'b0, opcode_addr[7:0]} + cpu_Y) < 9'd256) begin
                    // no penalty
                    bus_oe        <= 1'b1;
                    rhs_done      <= 1'b1;
                end
            end
            4: begin
                bus_oe            <= 1'b1;
                rhs_done          <= 1'b1;
            end
        endcase
    end
    endtask

    // produce a 16-bit absolute following the opcode byte made up of the nets
    // {bus_dout, opcode_addr[7:0]}
    task rhs_jmp16;
    begin
        case (bus_cycle)
            0: begin
                bus_addr          <= cpu_PC + 1'b1;      // PC points to the opcode byte
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;
            end
            1: begin
                bus_addr          <= bus_addr + 1'b1;
                bus_oe            <= 1'b1;
                cpu_PC            <= cpu_PC + 1'b1;
                opcode_addr[15:8] <= 0;
                opcode_addr[7:0]  <= bus_dout;           // latch the lower byte of the abs16
                rhs_done          <= 1'b1;               // next cycle we have the abs16 value
            end
        endcase
    end
    endtask

    // fetch the next opcode (advances PC as well)
    task fetch_next;
    begin
        bus_addr  <= cpu_PC + 1'b1;
        bus_oe    <= 1'b1;
        bus_cycle <= 0;
        rhs_done  <= 1'b0;
        cpu_PC    <= cpu_PC + 1'b1;
    end
    endtask

    task execute_bbrbbs;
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
endmodule