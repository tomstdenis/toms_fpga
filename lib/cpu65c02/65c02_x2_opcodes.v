    task remaining_opcodes;
    begin
        case (opcode_l) // opcode is latched by time phase is true
        // **** Tom's Custom Instructions ****
        8'h03: begin // MUL $zp, {X, A} <= A * $zp, sets NZ
            if (CPU65C02_TCI) begin
                rhs_zp();
                if (rhs_done) begin
                    mul_cycle <= mul_cycle + 1'b1;
                    case (mul_cycle)
                    0: begin
                        tci_mul_tmp      <= cpu_A * bus_dout;
                        ncpu_SR[FLAGS_Z] <= (cpu_A == 0 || bus_dout == 0) ? 1'b1 : 1'b0;
                    end
                    1: begin
                        {ncpu_X, ncpu_A} <= tci_mul_tmp;
                        ncpu_SR[FLAGS_N] <= tci_mul_tmp[15];
                        mul_cycle        <= 0;
                        fetch_next();
                    end
                    endcase
                end
            end else begin
                fetch_next();
            end
        end
        8'h13: begin // MAC $zp, {X,Y} <= {X,Y} + A * $zp, sets NZC
            if (CPU65C02_TCI) begin
                rhs_zp();
                if (rhs_done) begin
                    mul_cycle <= mul_cycle + 1'b1;
                    case (mul_cycle)
                    0: begin
                        tci_mul_tmp      <= cpu_A * bus_dout;
                    end
                    1: begin
                        {ncpu_SR[FLAGS_C], ncpu_X, ncpu_Y}  <= {cpu_X, cpu_Y} + tci_mul_tmp;
                    end
                    2: begin
                        ncpu_SR[FLAGS_N] <= cpu_X[7];
                        ncpu_SR[FLAGS_Z] <= {cpu_X,cpu_Y} == 0 ? 1'b1 : 1'b0;
                        mul_cycle        <= 0;
                        fetch_next();
                    end
                    endcase
                end
            end else begin
                fetch_next();
            end
        end

        // **** ADC opcodes ****
//                    8'h72: begin rhs_zp_ind(); retire_adc(); end // ADC ($zp)
//                    8'h69: begin rhs_imm();    retire_adc(); end // ADC #imm
//                    8'h65: begin rhs_zp();     retire_adc(); end // ADC $zp
//                    8'h75: begin rhs_zpx();    retire_adc(); end // ADC zp,X
//                    8'h6D: begin rhs_abs16();  retire_adc(); end // ADC $oper
//                    8'h7D: begin rhs_absx(1);  retire_adc(); end // ADC $oper,X
//                    8'h79: begin rhs_absy(1);  retire_adc(); end // ADC $oper,Y
//                    8'h61: begin rhs_indx();   retire_adc(); end // ADC ($oper,X)
//                    8'h71: begin rhs_indy();   retire_adc(); end // ADC ($oper),Y

        // **** AND opcodes ****
//                    8'h32: begin rhs_zp_ind(); retire_and(); end // AND ($zp)
//                    8'h29: begin rhs_imm();    retire_and(); end // AND #imm
//                    8'h25: begin rhs_zp();     retire_and(); end // AND $zp
//                    8'h35: begin rhs_zpx();    retire_and(); end // AND zp,X
//                    8'h2D: begin rhs_abs16();  retire_and(); end // AND $oper
//                    8'h3D: begin rhs_absx(1);  retire_and(); end // AND $oper,X
//                    8'h39: begin rhs_absy(1);  retire_and(); end // AND $oper,Y
//                    8'h21: begin rhs_indx();   retire_and(); end // AND ($oper,X)
//                    8'h31: begin rhs_indy();   retire_and(); end // AND ($oper),Y

        // **** ASL opcodes ****
            8'h0A: begin rhs_done <= 1'b1; retire_asl(); end // ASL A
//                    8'h06: begin rhs_zp();     retire_asl_rmw(0); end // ASL $zp
//                    8'h16: begin rhs_zpx();    retire_asl_rmw(0); end // ASL zp,X
//                    8'h0E: begin rhs_abs16();  retire_asl_rmw(0); end // ASL $oper
//                    8'h1E: begin rhs_absx(1);  retire_asl_rmw(1); end // ASL $oper,X

        // **** BBR/BBS instructions ****
//                    8'h0F,8'h1F,8'h2F,8'h3F,8'h4F,8'h5F,8'h6F,8'h7F,
//                    8'h8F,8'h9F,8'hAF,8'hBF,8'hCF,8'hDF,8'hEF,8'hFF: begin
//                        retire_bbrbbs();
//                    end

        // **** BIT ****
//                    8'h24: begin rhs_zp();     retire_bit(1); end // BIT $zp
//                    8'h2C: begin rhs_abs16();  retire_bit(1); end // BIT $oper
//                    8'h89: begin rhs_imm();    retire_bit(0); end // BIT #oper
//                    8'h3C: begin rhs_absx(1);  retire_bit(1); end // BIT oper,X
//                    8'h34: begin rhs_zpx();    retire_bit(1); end // BIT zp,X

        // **** BRK ****
            8'h00: begin retire_brk(); end // BRK

        // **** BRA ****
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

            8'h18: begin // CLC
                ncpu_SR[FLAGS_C] <= 1'b0;
                if (bus_cycle == 1) begin
                    fetch_next();
                end
            end
            8'hD8: begin // CLD
                ncpu_SR[FLAGS_D] <= 1'b0;
                if (bus_cycle == 1) begin
                    fetch_next();
                end
            end
            8'h58: begin // CLI
                ncpu_SR[FLAGS_I] <= 1'b0;
                if (bus_cycle == 1) begin
                    fetch_next();
                end
            end
            8'hB8: begin // CLV
                ncpu_SR[FLAGS_V] <= 1'b0;
                if (bus_cycle == 1) begin
                    fetch_next();
                end
            end

        // CMP opcodes
//                    8'hD2: begin rhs_zp_ind(); retire_cmp(cpu_A); end // CMP ($zp)
//                    8'hC9: begin rhs_imm();    retire_cmp(cpu_A); end // CMP #oper
//                    8'hC5: begin rhs_zp();     retire_cmp(cpu_A); end // CMP $zp
//                    8'hD5: begin rhs_zpx();    retire_cmp(cpu_A); end // CMP zp,X
//                    8'hCD: begin rhs_abs16();  retire_cmp(cpu_A); end // CMP $oper
//                    8'hDD: begin rhs_absx(1);  retire_cmp(cpu_A); end // CMP $oper,X
//                    8'hD9: begin rhs_absy(1);  retire_cmp(cpu_A); end // CMP $oper,Y
//                    8'hC1: begin rhs_indx();   retire_cmp(cpu_A); end // CMP ($oper,X)
//                    8'hD1: begin rhs_indy();   retire_cmp(cpu_A); end // CMP ($oper),Y

//                    8'hE0: begin rhs_imm();    retire_cmp(cpu_X); end // CPX #oper
//                    8'hE4: begin rhs_zp();     retire_cmp(cpu_X); end // CPX $zp
//                    8'hEC: begin rhs_abs16();  retire_cmp(cpu_X); end // CPX $oper

//                    8'hC0: begin rhs_imm();    retire_cmp(cpu_Y); end // CPY #oper
//                    8'hC4: begin rhs_zp();     retire_cmp(cpu_Y); end // CPY $zp
//                    8'hCC: begin rhs_abs16();  retire_cmp(cpu_Y); end // CPY $oper

        // DEC/INCs
            8'h3A: begin // DEC A
                incdec_tmp <= cpu_A - 1'b1;
                if (bus_cycle == 1) begin
                    ncpu_A  <= incdec_tmp;
                    retire_incdec();
                end
            end
            8'hCA: begin // DEX
                incdec_tmp <= cpu_X - 1'b1;
                if (bus_cycle == 1) begin
                    ncpu_X  <= incdec_tmp;
                    retire_incdec();
                end
            end
            8'h88: begin // DEY
                incdec_tmp <= cpu_Y - 1'b1;
                if (bus_cycle == 1) begin
                    ncpu_Y  <= incdec_tmp;
                    retire_incdec();
                end
            end
            8'h1A: begin // INC A
                incdec_tmp <= cpu_A + 1'b1;
                if (bus_cycle == 1) begin
                    ncpu_A  <= incdec_tmp;
                    retire_incdec();
                end
            end
            8'hE8: begin // INX
                incdec_tmp <= cpu_X + 1'b1;
                if (bus_cycle == 1) begin
                    ncpu_X  <= incdec_tmp;
                    retire_incdec();
                end
            end
            8'hC8: begin // INY
                incdec_tmp <= cpu_Y + 1'b1;
                if (bus_cycle == 1) begin
                    ncpu_Y  <= incdec_tmp;
                    retire_incdec();
                end
            end
//                    8'hC6: begin rhs_zp();    retire_incdec_rmw(0, 8'hFF); end // DEC $zp
//                    8'hD6: begin rhs_zpx();   retire_incdec_rmw(0, 8'hFF); end // DEC $zp,X
//                    8'hCE: begin rhs_abs16(); retire_incdec_rmw(0, 8'hFF); end // DEC $oper
//                    8'hDE: begin rhs_absx(1); retire_incdec_rmw(1, 8'hFF); end // DEC $oper,X
//                    8'hE6: begin rhs_zp();    retire_incdec_rmw(0, 8'h01); end // INC $zp
//                    8'hF6: begin rhs_zpx();   retire_incdec_rmw(0, 8'h01); end // INC $zp,X
//                    8'hEE: begin rhs_abs16(); retire_incdec_rmw(0, 8'h01); end // INC $oper
//                    8'hFE: begin rhs_absx(1); retire_incdec_rmw(1, 8'h01); end // INC $oper,X

        // *** EOR ***
//                    8'h52: begin rhs_zp_ind(); retire_eor(); end // EOR ($zp)
//                    8'h49: begin rhs_imm();    retire_eor(); end // EOR #oper
//                    8'h45: begin rhs_zp();     retire_eor(); end // EOR $zp
//                    8'h55: begin rhs_zpx();    retire_eor(); end // EOR $zp,X
//                    8'h4D: begin rhs_abs16();  retire_eor(); end // EOR $oper
//                    8'h5D: begin rhs_absx(1);  retire_eor(); end // EOR $oper,X
//                    8'h59: begin rhs_absy(1);  retire_eor(); end // EOR $oper,Y
//                    8'h41: begin rhs_indx();   retire_eor(); end // EOR ($oper,X)
//                    8'h51: begin rhs_indy();   retire_eor(); end // EOR ($oper),Y

        // *** JUMPS ***
            8'h7C: begin // JMP (abs,X)
//                        rhs_absx(1);
                retire_indirect_jmp();
            end
            8'h6C: begin // JMP ($oper)
                //rhs_abs16();
                retire_indirect_jmp();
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
                    ncpu_PC    <= {bus_dout, opcode_addr[7:0]}; // new PC
                end
            end
            8'h20: begin addr_abs16(); retire_jsr(); end // JSR $oper

        // *** LOADS ***
//                    8'hB2: begin rhs_zp_ind(); retire_load(0); end // LDA ($zp)
//                    8'hA9: begin rhs_imm();    retire_load(0); end // LDA #imm
//                    8'hA5: begin rhs_zp();     retire_load(0); end // LDA $zp
//                    8'hB5: begin rhs_zpx();    retire_load(0); end // LDA $zp,X
//                    8'hAD: begin rhs_abs16();  retire_load(0); end // LDA $oper
//                    8'hBD: begin rhs_absx(1);  retire_load(0); end // LDA $oper,X
//                    8'hB9: begin rhs_absy(1);  retire_load(0); end // LDA $oper,Y
//                    8'hA1: begin rhs_indx();   retire_load(0); end // LDA ($oper,X)
//                    8'hB1: begin rhs_indy();   retire_load(0); end // LDA ($oper),Y

//                    8'hA2: begin rhs_imm();    retire_load(1); end // LDX #imm
//                    8'hA6: begin rhs_zp();     retire_load(1); end // LDX $zp
//                    8'hB6: begin rhs_zpy();    retire_load(1); end // LDX $zp,Y
//                    8'hAE: begin rhs_abs16();  retire_load(1); end // LDX $oper
//                    8'hBE: begin rhs_absy(1);  retire_load(1); end // LDX $oper,Y

//                    8'hA0: begin rhs_imm();    retire_load(2); end // LDY #imm
//                    8'hA4: begin rhs_zp();     retire_load(2); end // LDY $zp
//                    8'hB4: begin rhs_zpx();    retire_load(2); end // LDY $zp,X
//                    8'hAC: begin rhs_abs16();  retire_load(2); end // LDY $oper
//                    8'hBC: begin rhs_absx(1);  retire_load(2); end // LDY $oper,X

        // *** OR ***
//                    8'h12: begin rhs_zp_ind(); retire_or(); end // ORA ($zp)
//                    8'h09: begin rhs_imm();    retire_or(); end // ORA #oper
//                    8'h05: begin rhs_zp();     retire_or(); end // ORA $zp
//                    8'h15: begin rhs_zpx();    retire_or(); end // ORA $zp,X
//                    8'h0D: begin rhs_abs16();  retire_or(); end // ORA $oper
//                    8'h1D: begin rhs_absx(1);  retire_or(); end // ORA $oper,X
//                    8'h19: begin rhs_absy(1);  retire_or(); end // ORA $oper,Y
//                    8'h01: begin rhs_indx();   retire_or(); end // ORA ($oper,X)
//                    8'h11: begin rhs_indy();   retire_or(); end // ORA ($oper),Y

        // *** LSR ***
            8'h4A: begin rhs_done <= 1'b1; retire_lsr(); end // LSR A
//                    8'h46: begin rhs_zp();     retire_lsr_rmw(0); end // LSR $zp
//                    8'h56: begin rhs_zpx();    retire_lsr_rmw(0); end // LSR zp,X
//                    8'h4E: begin rhs_abs16();  retire_lsr_rmw(0); end // LSR $oper
//                    8'h5E: begin rhs_absx(1);  retire_lsr_rmw(1); end // LSR $oper,X

        // *** NOP ***
            8'hEA: begin
                if (bus_cycle == 1) begin
                    fetch_next();
                end
            end

        // *** PUSH/PULL ***
//                    8'h48: begin retire_push(cpu_A); end                        // PHA
//                    8'h08: begin retire_push(cpu_SR | (1<<FLAGS_B) | 8'h20); end // PHP
//                    8'hDA: begin retire_push(cpu_X); end                        // PHX
//                    8'h5A: begin retire_push(cpu_Y); end                        // PHY
//                    8'h68: begin retire_pop(0); end                             // PLA
//                    8'h28: begin retire_pop(1); end                             // PLP
//                    8'hFA: begin retire_pop(2); end                             // PLX
//                    8'h7A: begin retire_pop(3); end                             // PLY

        // *** ROL/ROR ***
            8'h2A: begin rhs_done <= 1'b1; retire_asl(); end   // ROL A (uses ASL retire)
//                    8'h26: begin rhs_zp();    retire_rol_rmw(0); end   // ROL $zp
//                    8'h36: begin rhs_zpx();   retire_rol_rmw(0); end   // ROL zp,X
//                    8'h2E: begin rhs_abs16(); retire_rol_rmw(0); end   // ROL $oper
//                    8'h3E: begin rhs_absx(1); retire_rol_rmw(1); end   // ROL $oper,X

            8'h6A: begin rhs_done <= 1'b1; retire_lsr(); end   // ROR A
//                    8'h66: begin rhs_zp();    retire_ror_rmw(0); end   // ROR $zp
//                    8'h76: begin rhs_zpx();   retire_ror_rmw(0); end   // ROR zp,X
//                    8'h6E: begin rhs_abs16(); retire_ror_rmw(0); end   // ROR $oper
//                    8'h7E: begin rhs_absx(1); retire_ror_rmw(1); end   // ROR $oper,X

        // *** RTS/RTI ***
            8'h40: begin retire_rti(); end // RTI
            8'h60: begin retire_rts(); end // RTS

        // **** SBC opcodes ****
//                    8'hF2: begin rhs_zp_ind(); retire_sbc(); end // SBC ($zp)
//                    8'hE9: begin rhs_imm();    retire_sbc(); end // SBC #imm
//                    8'hE5: begin rhs_zp();     retire_sbc(); end // SBC $zp
//                    8'hF5: begin rhs_zpx();    retire_sbc(); end // SBC zp,X
//                    8'hED: begin rhs_abs16();  retire_sbc(); end // SBC $oper
//                    8'hFD: begin rhs_absx(1);  retire_sbc(); end // SBC $oper,X
//                    8'hF9: begin rhs_absy(1);  retire_sbc(); end // SBC $oper,Y
//                    8'hE1: begin rhs_indx();   retire_sbc(); end // SBC ($oper,X)
//                    8'hF1: begin rhs_indy();   retire_sbc(); end // SBC ($oper),Y

        // **** FLAGS SET ****
            8'h38: begin ncpu_SR[FLAGS_C] <= 1; if (bus_cycle == 1) begin fetch_next(); end; end
            8'hF8: begin ncpu_SR[FLAGS_D] <= 1; if (bus_cycle == 1) begin fetch_next(); end; end
            8'h78: begin ncpu_SR[FLAGS_I] <= 1; if (bus_cycle == 1) begin fetch_next(); end; end

        // **** STORES ****
//                    8'h92: begin addr_zp_ind(); retire_store(0, cpu_A); end // STA ($zp)
//                    8'h85: begin addr_zp();     retire_store(0, cpu_A); end // STA $zp
//                    8'h95: begin addr_zpx();    retire_store(0, cpu_A); end // STA zp,X
//                    8'h8D: begin addr_abs16();  retire_store(0, cpu_A); end // STA $oper
//                    8'h9D: begin addr_absx();   retire_store(1, cpu_A); end // STA $oper,X
//                    8'h99: begin addr_absy();   retire_store(1, cpu_A); end // STA $oper,Y
//                    8'h81: begin addr_indx();   retire_store(1, cpu_A); end // STA ($oper,X)
//                    8'h91: begin addr_indy();   retire_store(1, cpu_A); end // STA ($oper),Y

//                    8'h86: begin addr_zp();     retire_store(0, cpu_X); end // STX $zp
//                    8'h96: begin addr_zpy();    retire_store(0, cpu_X); end // STX zp,Y
//                    8'h8E: begin addr_abs16();  retire_store(0, cpu_X); end // STX $oper

//                    8'h84: begin addr_zp();     retire_store(0, cpu_Y); end // STY $zp
//                    8'h94: begin addr_zpx();    retire_store(0, cpu_Y); end // STY zp,X
//                    8'h8C: begin addr_abs16();  retire_store(0, cpu_Y); end // STY $oper

//                    8'h64: begin addr_zp();     retire_store(0, 0); end // STZ $zp
//                    8'h74: begin addr_zpx();    retire_store(0, 0); end // STZ zp,X
//                    8'h9C: begin addr_abs16();  retire_store(0, 0); end // STZ $oper
//                    8'h9E: begin addr_absx();   retire_store(1, 0); end // STZ $oper,X

        // *** TRANSFERS ***
            8'hAA: begin ncpu_X <= cpu_A;  retire_transfer(1, cpu_A); end // TAX
            8'hA8: begin ncpu_Y <= cpu_A;  retire_transfer(1, cpu_A); end // TAY
            8'hBA: begin ncpu_X <= cpu_SP; retire_transfer(1, cpu_SP); end // TSX
            8'h8A: begin ncpu_A <= cpu_X;  retire_transfer(1, cpu_X); end // TXA
            8'h9A: begin ncpu_SP <= cpu_X; retire_transfer(0, cpu_X); end // TXS
            8'h98: begin ncpu_A <= cpu_Y;  retire_transfer(1, cpu_Y); end // TYA

        // *** RMB/SMB ***
//                    8'h07, 8'h17, 8'h27, 8'h37, 8'h47, 8'h57, 8'h67, 8'h77,
//                    8'h87, 8'h97, 8'hA7, 8'hB7, 8'hC7, 8'hD7, 8'hE7, 8'hF7: begin retire_rmbsmb(); end

        // *** TRB/TSB ***
//                    8'h1C: begin rhs_abs16(); retire_trb(); end // TRB abs
//                    8'h14: begin rhs_zp();    retire_trb(); end // TRB zp
//                    8'h0C: begin rhs_abs16(); retire_tsb(); end // TSB abs
//                    8'h04: begin rhs_zp();    retire_tsb(); end // TSB zp

            default: begin
                if (decoder_vector == 32'h0000_0000) begin
                    fetch_next();                // default is just jump to the next byte
                end
            end
        endcase
    end
    endtask
